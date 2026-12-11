#include "compiled_prepared_payload_read.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <concepts>
#include <exception>
#include <limits>
#include <numeric>
#include <set>
#include <tuple>
#include <type_traits>
#include <utility>

namespace cuexis::gameplay_packed::detail {
namespace {

struct Rejection final {
    std::string_view reason;
    std::string_view message;
    std::string_view budgetId{};
    std::optional<std::uint64_t> limit{};
    std::optional<std::uint64_t> required{};
    std::string_view path{};
};

void require(bool condition, std::string_view reason, std::string_view message) {
    if (!condition) {
        throw Rejection{reason, message};
    }
}

void bounded(std::uint64_t required, std::uint64_t limit, std::string_view budgetId,
             std::string_view path = {}) {
    if (required > limit)
        throw Rejection{"limit_exceeded", "payload exceeds its effective limit",
                        budgetId,         limit,
                        required,         path};
}

// Both carriers use the same payload bytes. The input side checks lengths before growing an
// owning vector. The output side applies the same field limits and caps every append.
class Input final {
  public:
    static constexpr bool reading = true;
    explicit Input(std::span<const std::byte> bytes) : remaining_(bytes) {}

    auto take(std::size_t size) -> std::span<const std::byte> {
        require(size <= remaining_.size(), "length_invalid", "payload ends inside a field");
        const auto field = remaining_.first(size);
        remaining_ = remaining_.subspan(size);
        return field;
    }

    template <class T> void integer(T& value) {
        const auto bytes = take(sizeof(T));
        std::uint64_t bits = 0;
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            bits |= std::to_integer<std::uint64_t>(bytes[i]) << (8 * i);
        }
        value = std::bit_cast<T>(static_cast<std::make_unsigned_t<T>>(bits));
    }

    void string(std::string& value, std::size_t limit) {
        std::uint32_t count{};
        integer(count);
        bounded(count, limit, "payload.stringBytes");
        const auto bytes = take(count);
        value.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }

    template <class T, class Visitor>
    void sequence(std::vector<T>& values, std::size_t limit, std::size_t minBytes, Visitor visit,
                  std::string_view budgetId, std::string_view path) {
        std::uint32_t count{};
        integer(count);
        bounded(count, limit, budgetId, path);
        require(count <= remaining_.size() / minBytes, "length_invalid", "vector exceeds payload");
        // Reserve only space warranted by the serialized bytes and the field limit above.
        values.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            values.push_back(visit());
        }
    }

    void finish() const {
        require(remaining_.empty(), "length_invalid", "trailing payload bytes");
    }

  private:
    std::span<const std::byte> remaining_;
};

class Output final {
  public:
    static constexpr bool reading = false;
    explicit Output(std::size_t limit) : limit_(limit) {}

    void room(std::size_t size) const {
        bounded(size, limit_ - bytes.size(), "payload.remainingSectionBytes");
    }

    template <class T> void integer(T value) {
        room(sizeof(T));
        const auto bits = std::bit_cast<std::make_unsigned_t<T>>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            bytes.push_back(static_cast<std::byte>((bits >> (8 * i)) & 0xFFU));
        }
    }

    void string(std::string_view value, std::size_t limit) {
        count(value.size(), limit);
        room(value.size());
        const auto view = std::as_bytes(std::span{value.data(), value.size()});
        bytes.insert(bytes.end(), view.begin(), view.end());
    }

    template <class T, class Visitor>
    void sequence(const std::vector<T>& values, std::size_t limit, std::size_t, Visitor visit,
                  std::string_view budgetId, std::string_view path) {
        bounded(values.size(), std::min<std::uint64_t>(limit, UINT32_MAX), budgetId, path);
        integer(static_cast<std::uint32_t>(values.size()));
        for (const auto& value : values) {
            visit(value);
        }
    }

    std::vector<std::byte> bytes;

  private:
    void count(std::size_t size, std::size_t limit) {
        bounded(size, std::min<std::uint64_t>(limit, UINT32_MAX), "payload.stringBytes");
        integer(static_cast<std::uint32_t>(size));
    }

    std::size_t limit_;
};

template <class A, class T> void boolean(A& archive, T& value) {
    std::uint8_t bits = value ? 1 : 0;
    archive.integer(bits);
    require(bits <= 1, "scalar_invalid", "Bool must be 0 or 1");
    if constexpr (A::reading) {
        value = bits != 0;
    }
}

template <class A, class T> void real(A& archive, T& value) {
    using Float = std::remove_cv_t<T>;
    using Bits = std::conditional_t<std::is_same_v<Float, float>, std::uint32_t, std::uint64_t>;
    Float number = value;
    if constexpr (!A::reading) {
        if (number == Float{0}) {
            number = Float{0};
        }
    }
    auto bits = std::bit_cast<Bits>(number);
    archive.integer(bits);
    number = std::bit_cast<Float>(bits);
    require(std::isfinite(number) && (number != Float{0} || !std::signbit(number)),
            "scalar_invalid", "floating point value is non-finite or negative zero");
    if constexpr (A::reading) {
        value = number;
    }
}

template <class A, class T> void beat(A& archive, T& value) {
    auto numerator = value.numerator();
    auto denominator = value.denominator();
    archive.integer(numerator);
    archive.integer(denominator);
    if constexpr (A::reading) {
        auto result = timing::RationalBeat::create(numerator, denominator);
        require(result && result->numerator() == numerator && result->denominator() == denominator,
                "scalar_invalid", "Beat is not a canonical fraction");
        value = *result;
    }
}

template <class A, class T> void tick(A& archive, T& value) {
    auto raw = value.value;
    archive.integer(raw);
    if constexpr (A::reading) {
        value = std::remove_cv_t<T>{raw};
    }
}

template <class A, class T, class Visitor> void optional(A& archive, T& value, Visitor visit) {
    bool present = value.has_value();
    boolean(archive, present);
    if (present) {
        if constexpr (A::reading) {
            value = visit();
        } else {
            visit(*value);
        }
    }
}

// Most rows can be zero-initialized. The factory is used by rows with RationalBeat members.
template <class A, class T, class Visitor, class Factory>
    requires std::invocable<Factory>
void rows(A& archive, T& values, std::size_t limit, std::size_t minBytes, Visitor visit,
          Factory make, std::string_view budgetId = "payload.rows", std::string_view path = {}) {
    if constexpr (A::reading) {
        archive.sequence(
            values, limit, minBytes,
            [&] {
                auto row = make();
                visit(row);
                return row;
            },
            budgetId, path);
    } else {
        archive.sequence(values, limit, minBytes, visit, budgetId, path);
    }
}

template <class A, class T, class Visitor>
void rows(A& archive, T& values, std::size_t limit, std::size_t minBytes, Visitor visit,
          std::string_view budgetId = "payload.rows", std::string_view path = {}) {
    rows(
        archive, values, limit, minBytes, visit,
        [] { return typename std::remove_cv_t<T>::value_type{}; }, budgetId, path);
}

template <class A, class T, class Visitor, class Factory>
void opt(A& archive, T& value, Visitor visit, Factory make) {
    if constexpr (A::reading) {
        optional(archive, value, [&] {
            auto entry = make();
            visit(entry);
            return entry;
        });
    } else {
        optional(archive, value, visit);
    }
}

auto utf8(std::string_view text) -> bool {
    std::size_t i = 0;
    while (i < text.size()) {
        const auto first = static_cast<unsigned char>(text[i++]);
        if (first == 0)
            return false;
        if (first < 0x80U)
            continue;
        unsigned following;
        std::uint32_t value;
        std::uint32_t minimum;
        if (first >= 0xC2U && first <= 0xDFU) {
            following = 1;
            value = first & 0x1FU;
            minimum = 0x80U;
        } else if (first >= 0xE0U && first <= 0xEFU) {
            following = 2;
            value = first & 0xFU;
            minimum = 0x800U;
        } else if (first >= 0xF0U && first <= 0xF4U) {
            following = 3;
            value = first & 7U;
            minimum = 0x10000U;
        } else {
            return false;
        }
        if (following > text.size() - i)
            return false;
        while (following-- != 0) {
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xC0U) != 0x80U)
                return false;
            value = (value << 6U) | (next & 0x3FU);
        }
        if (value < minimum || value > 0x10FFFFU || (value >= 0xD800U && value <= 0xDFFFU)) {
            return false;
        }
    }
    return true;
}

template <class A, class T> void str(A& archive, T& value, std::size_t limit) {
    archive.string(value, limit);
    require(utf8(value), "scalar_invalid", "string is not UTF-8 without NUL");
}

template <class A, class T> void u8enum(A& archive, T& value, unsigned max) {
    auto raw = static_cast<unsigned>(value);
    require(raw <= max, "invalid_enum", "unknown enum");
    auto byte = static_cast<std::uint8_t>(raw);
    archive.integer(byte);
    require(byte <= max, "invalid_enum", "unknown enum");
    if constexpr (A::reading) {
        value = static_cast<std::remove_cv_t<T>>(byte);
    }
}

template <class A, class T> void vec3(A& archive, T& row) {
    real(archive, row.x);
    real(archive, row.y);
    real(archive, row.z);
}

template <class A, class T> void quaternion(A& archive, T& row) {
    vec3(archive, row);
    real(archive, row.w);
}

template <class A, class T> void scene(A& archive, T& value, const CompiledArtifactLimits& limit) {
    opt(
        archive, value.defaultTransform,
        [&](auto& transform) {
            quaternion(archive, transform.rotation);
            vec3(archive, transform.scale);
            require(transform.scale.x > 0 && transform.scale.y > 0 && transform.scale.z > 0,
                    "scalar_invalid", "nonpositive default scale");
        },
        [] { return SceneDefaultTransform{}; });
    std::set<std::pair<std::uint32_t, std::uint32_t>> aspects;
    rows(archive, value.framings, 16, 16, [&](auto& row) {
        archive.integer(row.width);
        archive.integer(row.height);
        real(archive, row.verticalScale);
        require(row.width != 0 && row.height != 0 && row.width <= INT32_MAX &&
                    row.height <= INT32_MAX && std::gcd(row.width, row.height) == 1 &&
                    row.verticalScale >= 0.125 && row.verticalScale <= 8.0 &&
                    aspects.emplace(row.width, row.height).second,
                "framing_invalid", "invalid, unreduced, or duplicate frame aspect");
    });
    rows(archive, value.entities, std::min(limit.chart.maxObjects, limit.packed.maxPackedEntities),
         2, [&](auto& row) {
             boolean(archive, row.element);
             opt(
                 archive, row.noteBeat, [&](auto& key) { beat(archive, key); },
                 timing::RationalBeat::zero);
         });
}

template <class A, class T, class Value, class Visitor>
void variantValue(A&, T& variant, Value initial, Visitor visit) {
    if constexpr (A::reading) {
        visit(initial);
        variant = std::move(initial);
    } else {
        const auto* value = std::get_if<Value>(&variant);
        require(value != nullptr, "scalar_invalid", "value does not match property");
        visit(*value);
    }
}

template <class A, class T>
void continuousValue(A& archive, T& value, PresentationProperty property) {
    switch (property) {
    case PresentationProperty::transformRotation:
        variantValue(archive, value.value, core::Quat{}, [&](auto& v) { quaternion(archive, v); });
        break;
    case PresentationProperty::transformScale:
    case PresentationProperty::materialTint:
        variantValue(archive, value.value, core::Vec3{}, [&](auto& v) { vec3(archive, v); });
        break;
    default:
        require(static_cast<unsigned>(property) < 8, "invalid_enum", "discrete curve property");
        variantValue(archive, value.value, double{}, [&](auto& v) { real(archive, v); });
        break;
    }
}

template <class A, class T>
void stepValue(A& archive, T& value, PresentationProperty property, std::size_t maxId) {
    if (property == PresentationProperty::renderVisible) {
        variantValue(archive, value.value, false, [&](auto& v) { boolean(archive, v); });
    } else {
        require(property == PresentationProperty::renderMaterial, "invalid_enum",
                "continuous step property");
        variantValue(archive, value.value, chart::AssetId{},
                     [&](auto& v) { str(archive, v.value, maxId); });
    }
}

template <class A, class T> void segment(A& archive, T& row, PresentationProperty property) {
    beat(archive, row.start);
    beat(archive, row.end);
    continuousValue(archive, row.startValue, property);
    continuousValue(archive, row.endValue, property);
    real(archive, row.startSlope);
    real(archive, row.endSlope);
    require(row.start <= row.end && row.startSlope >= 0 && row.startSlope <= 3 &&
                row.endSlope >= 0 && row.endSlope <= 3 &&
                (row.start != row.end || (row.startValue.value == row.endValue.value &&
                                          row.startSlope == 0 && row.endSlope == 0)),
            "scalar_invalid", "invalid curve span or slopes");
}

template <class A, class T>
void behavior(A& archive, T& value, const CompiledArtifactLimits& limit) {
    const auto& chart = limit.chart;
    std::size_t remaining = chart.maxTotalBehaviorEvents;
    std::string previousId;
    rows(
        archive, value.definitions, chart.maxBehaviors, 17,
        [&](auto& row) {
            str(archive, row.id, chart.maxIdentifierBytes);
            require(!row.id.empty() && previousId < row.id, "row_order", "Behavior ID order");
            previousId = row.id;
            archive.integer(row.kind);
            require(row.kind == 2, "invalid_enum", "only event v2 is supported");
            rows(archive, row.keyTracks, 0, 5, [](auto&) {});
            std::size_t remainingForDefinition = chart.maxEventsPerBehavior;
            std::optional<PresentationProperty> previous;
            rows(archive, row.eventTracks, chart.maxTracksPerBehavior, 5, [&](auto& track) {
                u8enum(archive, track.property, 7);
                require(!previous || *previous < track.property, "row_order",
                        "curve property order");
                previous = track.property;
                std::optional<timing::RationalBeat> start, end;
                rows(
                    archive, track.events, std::min(remaining, remainingForDefinition), 56,
                    [&](auto& event) {
                        segment(archive, event, track.property);
                        require(!start || (*start < event.start && *end <= event.start),
                                "row_order", "overlapping or unsorted Behavior events");
                        start = event.start;
                        end = event.end;
                    },
                    [] {
                        return BehaviorEventRow{timing::RationalBeat::zero(),
                                                timing::RationalBeat::zero()};
                    });
                require(!track.events.empty(), "length_invalid", "empty Behavior event track");
                remaining -= track.events.size();
                remainingForDefinition -= track.events.size();
            });
            previous.reset();
            rows(archive, row.stepTracks, chart.maxTracksPerBehavior - row.eventTracks.size(), 5,
                 [&](auto& track) {
                     u8enum(archive, track.property, 9);
                     require(!previous || *previous < track.property, "row_order",
                             "step property order");
                     previous = track.property;
                     std::optional<timing::RationalBeat> previousBeat;
                     rows(
                         archive, track.steps, std::min(remaining, remainingForDefinition), 17,
                         [&](auto& step) {
                             beat(archive, step.beat);
                             stepValue(archive, step.value, track.property,
                                       chart.maxIdentifierBytes);
                             require(!previousBeat || *previousBeat < step.beat, "row_order",
                                     "Behavior step beat order");
                             previousBeat = step.beat;
                         },
                         [] { return BehaviorStepRow{timing::RationalBeat::zero(), {}}; });
                     require(!track.steps.empty(), "length_invalid", "empty Behavior step track");
                     remaining -= track.steps.size();
                     remainingForDefinition -= track.steps.size();
                 });
            require(!row.eventTracks.empty() || !row.stepTracks.empty(), "length_invalid",
                    "empty Behavior definition");
        },
        "chart.maxBehaviors", "/definitions");
    std::optional<std::uint32_t> previousOwner;
    rows(archive, value.bindings, chart.maxObjects, 8, [&](auto& row) {
        archive.integer(row.owner);
        archive.integer(row.definition);
        require(!previousOwner || *previousOwner < row.owner, "row_order", "Behavior owner order");
        previousOwner = row.owner;
        require(row.definition < value.definitions.size(), "reference_dangling",
                "Behavior definition ordinal is out of range");
    });
}

template <class A, class T>
void animationIdentity(A& archive, T& value, chart::GeneratedRecordKind kind, std::size_t maxId) {
    auto tag = static_cast<std::uint8_t>(value.index());
    archive.integer(tag);
    require(tag < 2, "invalid_enum", "unknown animation identity kind");
    if (tag == 0) {
        variantValue(archive, value, std::string{}, [&](auto& id) {
            str(archive, id, maxId);
            require(!id.empty(), "scalar_invalid", "empty animation ID");
        });
    } else {
        variantValue(archive, value, GeneratedAnimationRowIdentity{}, [&](auto& id) {
            archive.integer(id.owner);
            str(archive, id.bindingId, maxId);
            str(archive, id.templateId, maxId);
            u8enum(archive, id.recordKind, 3);
            require(id.recordKind == kind, "invalid_enum", "animation identity in wrong row kind");
            require(!id.bindingId.empty() && !id.templateId.empty(), "scalar_invalid",
                    "empty generated animation ID component");
        });
    }
}

template <class A, class T>
void animation(A& archive, T& value, const CompiledArtifactLimits& limit) {
    constexpr std::uint16_t allowedMask = 0x3DF;
    const auto& chart = limit.chart;
    const auto zero = timing::RationalBeat::zero();
    auto maxTracks = chart.maxAnimationTracks;
    auto maxValues = chart.maxAnimationSegmentsAndSteps;
    rows(
        archive, value.clips, chart.maxAnimationClips, 29,
        [&](auto& clip) {
            animationIdentity(archive, clip.identity, chart::GeneratedRecordKind::Clip,
                              chart.maxIdentifierBytes);
            beat(archive, clip.duration);
            require(clip.duration > zero, "scalar_invalid", "nonpositive clip duration");
            std::optional<PresentationProperty> previous;
            rows(archive, clip.tracks, std::min(maxTracks, chart.maxAnimationTracksPerClip), 5,
                 [&](auto& track) {
                     u8enum(archive, track.property, 7);
                     require(track.property != PresentationProperty::cameraFovY, "invalid_enum",
                             "camera property in ANI1");
                     require(!previous || *previous < track.property, "row_order",
                             "clip curve order");
                     previous = track.property;
                     std::optional<timing::RationalBeat> end;
                     rows(
                         archive, track.segments,
                         std::min(maxValues, chart.maxAnimationSegmentsOrStepsPerTrack), 56,
                         [&](auto& row) {
                             segment(archive, row, track.property);
                             require(row.start >= zero && row.start < row.end &&
                                         row.end <= clip.duration,
                                     "scalar_invalid", "clip segment outside duration");
                             require(!end || *end <= row.start, "row_order",
                                     "overlapping clip segments");
                             end = row.end;
                         },
                         [&] { return AnimationCurveSegmentRow{zero, zero}; });
                     require(!track.segments.empty(), "length_invalid", "empty clip curve track");
                     maxValues -= track.segments.size();
                 });
            maxTracks -= clip.tracks.size();
            previous.reset();
            rows(archive, clip.stepTracks,
                 std::min(maxTracks, chart.maxAnimationTracksPerClip - clip.tracks.size()), 5,
                 [&](auto& track) {
                     u8enum(archive, track.property, 9);
                     require(!previous || *previous < track.property, "row_order",
                             "clip step order");
                     previous = track.property;
                     std::optional<timing::RationalBeat> priorBeat;
                     rows(
                         archive, track.steps,
                         std::min(maxValues, chart.maxAnimationSegmentsOrStepsPerTrack), 17,
                         [&](auto& row) {
                             beat(archive, row.beat);
                             stepValue(archive, row.value, track.property,
                                       chart.maxIdentifierBytes);
                             require(row.beat >= zero && row.beat <= clip.duration,
                                     "scalar_invalid", "clip step outside duration");
                             require(!priorBeat || *priorBeat < row.beat, "row_order",
                                     "clip step order");
                             priorBeat = row.beat;
                         },
                         [&] { return AnimationStepRow{zero, {}}; });
                     require(!track.steps.empty(), "length_invalid", "empty clip step track");
                     maxValues -= track.steps.size();
                 });
            maxTracks -= clip.stepTracks.size();
        },
        [&] { return AnimationClipRow{{}, zero, {}, {}}; });
    const auto weight = [&](auto& item) {
        real(archive, item);
        require(item >= 0 && item <= 1, "scalar_invalid", "animation weight outside [0,1]");
    };
    const auto mask = [&](auto& item) {
        archive.integer(item);
        require((item & ~allowedMask) == 0, "invalid_enum", "unknown animation mask bit");
    };
    rows(
        archive, value.objects, std::min(chart.maxObjects, limit.maxPropertyWritesPerFrame / 10), 8,
        [&](auto& object) {
            archive.integer(object.owner);
            rows(archive, object.layers, chart.maxAnimationLayersPerAnimator, 27, [&](auto& layer) {
                animationIdentity(archive, layer.identity, chart::GeneratedRecordKind::Layer,
                                  chart.maxIdentifierBytes);
                archive.integer(layer.priority);
                weight(layer.weight);
                mask(layer.mask);
                rows(archive, layer.groups, chart.maxBlendGroupsPerLayer, 18, [&](auto& group) {
                    animationIdentity(archive, group.identity,
                                      chart::GeneratedRecordKind::BlendGroup,
                                      chart.maxIdentifierBytes);
                    u8enum(archive, group.mode, 1);
                    weight(group.weight);
                    rows(
                        archive, group.instances, chart.maxClipInstancesPerBlendGroup, 54,
                        [&](auto& instance) {
                            animationIdentity(archive, instance.identity,
                                              chart::GeneratedRecordKind::ClipInstance,
                                              chart.maxIdentifierBytes);
                            archive.integer(instance.clip);
                            require(instance.clip < value.clips.size(), "reference_dangling",
                                    "clip ordinal is out of range");
                            beat(archive, instance.start);
                            beat(archive, instance.scale);
                            require(instance.scale > zero, "scalar_invalid", "nonpositive scale");
                            archive.integer(instance.iterations);
                            u8enum(archive, instance.fill, 1);
                            weight(instance.weight);
                            mask(instance.mask);
                        },
                        [&] { return AnimationInstanceRow{{}, 0, zero}; });
                });
            });
        });
}

template <class A, class T>
void timingData(A& archive, T& value, const CompiledArtifactLimits& limit) {
    archive.integer(value.offsetUs);
    const auto at = [&](auto& row) {
        beat(archive, row.beat);
        tick(archive, row.at);
    };
    const auto doubledTempos = std::min(limit.chart.maxTempoEvents, SIZE_MAX / 2) * 2;
    rows(archive, value.tempos, doubledTempos, 24, at);
    rows(archive, value.stops, limit.chart.maxStops, 32, [&](auto& row) {
        beat(archive, row.beat);
        tick(archive, row.start);
        tick(archive, row.end);
    });
    rows(archive, value.anchors, limit.packed.maxPackedSectionBytes / 24, 24, at);
}

template <class A, class T>
void resource(A& archive, T& value, const CompiledArtifactLimits& limit) {
    const auto& caps = limit.resources;
    const auto assetId = [&](auto& id) { str(archive, id, caps.maxAssetIdBytes); };
    rows(archive, value.uses, limit.packed.maxPackedSectionBytes / 5, 5, [&](auto& row) {
        assetId(row.assetId);
        u8enum(archive, row.use, 4);
    });
    std::uint64_t remaining = caps.maxListedBytes;
    rows(archive, value.assets, caps.maxAssets, 57, [&](auto& row) {
        assetId(row.id);
        u8enum(archive, row.type, 4);
        str(archive, row.rootId, limit.chart.maxIdentifierBytes);
        str(archive, row.logicalSource, caps.maxPortablePathBytes);
        rows(archive, row.dependencies, caps.maxDependenciesPerAsset, 4, assetId);
        archive.integer(row.byteCount);
        bounded(row.byteCount, caps.maxEntryBytes, "resources.maxEntryBytes", "/assets/byteCount");
        bounded(row.byteCount, remaining, "resources.remainingListedBytes", "/assets/byteCount");
        remaining -= row.byteCount;
        for (auto& byte : row.sha256) {
            archive.integer(byte);
        }
    });
    const auto bindingId = [&](auto& id) { str(archive, id, limit.chart.maxIdentifierBytes); };
    rows(archive, value.bindings, limit.packed.maxPackedSectionBytes / 30, 30, [&](auto& row) {
        bindingId(row.id);
        archive.integer(row.requirement);
        u8enum(archive, row.phase, 3);
        u8enum(archive, row.outcome, 1);
        u8enum(archive, row.timing, 3);
        archive.integer(row.target);
        boolean(archive, row.visible);
        archive.integer(row.start);
        opt(
            archive, row.end, [&](auto& end) { archive.integer(end); },
            [] { return std::int64_t{}; });
        u8enum(archive, row.aggregation, 2);
        rows(archive, row.groupMembers, limit.packed.maxPackedSectionBytes / 4, 4, bindingId);
    });
}

auto sectionCap(const CompiledArtifactLimits&) -> std::size_t;

void checkScorePhaseOrdinal(std::uint32_t index, std::size_t phaseCount) {
    require(index < phaseCount, "reference_dangling", "score phase ordinal is out of range");
}

void checkNormalizedScore(const judgement::PreparedNormalizedScore& score) {
    auto valid = judgement::validatePreparedNormalizedScore(score);
    if (!valid) {
        throw valid.error();
    }
}

template <class A, class T>
void scoreData(A& archive, T& score, const CompiledArtifactLimits& limit, std::size_t phaseCount,
               bool checkRelations = true) {
    const auto maxId = limit.chart.maxIdentifierBytes;
    const auto id = [&](auto& value) {
        str(archive, value, maxId);
        require(!value.empty(), "scalar_invalid", "empty scoring token");
    };
    auto& mode = score.mode;
    id(mode.id);
    archive.integer(mode.total);
    archive.integer(mode.mj);
    archive.integer(mode.mc);
    u8enum(archive, mode.onExhausted, 2);
    require(mode.onExhausted != judgement::ComboAction::increment, "invalid_enum",
            "onExhausted cannot increment");
    const auto bytes = sectionCap(limit);
    rows(archive, mode.comboRewards, bytes / 16, 16, [&](auto& reward) {
        archive.integer(reward.from);
        archive.integer(reward.rewardAtFrom);
        archive.integer(reward.slope);
    });
    rows(archive, mode.rules, bytes / 13, 13, [&](auto& rule) {
        u8enum(archive, rule.phase, 3);
        u8enum(archive, rule.outcome, 1);
        opt(archive, rule.grade, id, [] { return std::string{}; });
        boolean(archive, rule.qualifies);
        archive.integer(rule.judgePoints);
        u8enum(archive, rule.combo, 2);
    });
    rows(archive, score.gradeTables, bytes / 24, 24, [&](auto& table) {
        id(table.id);
        archive.integer(table.exactStart);
        archive.integer(table.exactEnd);
        rows(archive, table.intervals, bytes / 20, 20, [&](auto& interval) {
            archive.integer(interval.start);
            archive.integer(interval.end);
            id(interval.grade);
        });
    });
    auto remaining = phaseCount;
    rows(archive, score.units, std::min(bytes / 8, phaseCount), 8, [&](auto& unit) {
        rows(archive, unit.phaseIndices, remaining, 4, [&](auto& index) {
            archive.integer(index);
            if (checkRelations)
                checkScorePhaseOrdinal(index, phaseCount);
        });
        remaining -= unit.phaseIndices.size();
    });
    archive.integer(score.basis.jMax);
    archive.integer(score.basis.cMax);
    const auto ordered = [](const auto& values, auto key, std::string_view path) {
        for (std::size_t i = 1; i < values.size(); ++i)
            if (!(key(values[i - 1]) < key(values[i])))
                throw Rejection{
                    "row_order", "score rows are not in strict canonical order", {}, {}, {}, path};
    };
    ordered(mode.comboRewards, [](const auto& r) { return r.from; }, "/score/comboRewards");
    ordered(
        mode.rules, [](const auto& r) { return std::tie(r.phase, r.outcome, r.grade); },
        "/score/rules");
    ordered(
        score.gradeTables, [](const auto& t) -> const auto& { return t.id; }, "/score/gradeTables");
    for (const auto& table : score.gradeTables)
        ordered(
            table.intervals, [](const auto& i) { return i.start; }, "/score/gradeTables/intervals");
    for (const auto& unit : score.units)
        ordered(unit.phaseIndices, [](auto i) { return i; }, "/score/units/phaseIndices");
    ordered(score.units, [](const auto& u) { return u.phaseIndices; }, "/score/units");
    if (checkRelations)
        checkNormalizedScore(score);
}

// Check stored liveness without lowering the source Pattern. CSR uses O(states + transitions)
// bounded scratch, including for epsilon-free programs with zero alphabet columns.
void verifyProgram(const judgement::runtime::PatternExecutionProgram& program) {
    const auto count = program.accepting.size();
    const auto columns = program.atomRefs.size();
    std::vector<std::size_t> offsets(count + 1);
    for (const auto& dest : program.transitions) {
        if (dest)
            ++offsets[*dest + 1];
    }
    std::partial_sum(offsets.begin(), offsets.end(), offsets.begin());
    std::vector<std::uint32_t> sources(offsets.back());
    auto cursor = offsets;
    for (std::size_t i = 0; i < program.transitions.size(); ++i) {
        if (const auto dest = program.transitions[i]) {
            sources[cursor[*dest]++] = static_cast<std::uint32_t>(i / columns);
        }
    }
    auto reached = program.accepting;
    std::vector<std::uint32_t> queue;
    for (std::size_t state = 0; state < count; ++state) {
        if (reached[state] != 0)
            queue.push_back(static_cast<std::uint32_t>(state));
    }
    for (std::size_t next = 0; next < queue.size(); ++next) {
        const auto dest = queue[next];
        for (auto i = offsets[dest]; i < offsets[dest + 1]; ++i) {
            const auto from = sources[i];
            if (reached[from] == 0) {
                reached[from] = 1;
                queue.push_back(from);
            }
        }
    }
    require(reached == program.live, "program_invalid", "stored program liveness disagrees");
}

template <class A, class T>
void programData(A& archive, T& program, const CompiledArtifactLimits& limit,
                 std::uint64_t& remainingStates) {
    std::set<std::string> tokens;
    rows(archive, program.atomRefs, limit.packed.maxPackedReferences, 4, [&](auto& token) {
        str(archive, token, limit.chart.maxIdentifierBytes);
        require(!token.empty() && tokens.insert(token).second, "program_invalid",
                "duplicate or empty program atom");
    });
    require(program.start <= UINT32_MAX, "program_invalid", "program start is not a u32");
    auto start = static_cast<std::uint32_t>(program.start);
    archive.integer(start);
    if constexpr (A::reading)
        program.start = start;
    const auto flag = [&](auto& value) {
        archive.integer(value);
        require(value <= 1, "scalar_invalid", "program flag is not a Bool");
    };
    const auto cap = static_cast<std::size_t>(std::min<std::uint64_t>(remainingStates, SIZE_MAX));
    rows(archive, program.accepting, cap, 1, flag);
    const auto states = program.accepting.size();
    require(states != 0 && start < states, "program_invalid", "invalid start or empty program");
    remainingStates -= states;
    rows(archive, program.live, states, 1, flag);
    require(program.live.size() == states, "program_invalid", "unequal program flag lengths");
    require(program.atomRefs.size() <= UINT32_MAX / states, "program_invalid",
            "state and alphabet product exceeds the wire count");
    const auto expected = states * program.atomRefs.size();
    rows(archive, program.transitions, expected, 4, [&](auto& dest) {
        constexpr auto noEdge = std::numeric_limits<std::uint32_t>::max();
        require(!dest || *dest < states, "program_invalid", "transition index is out of range");
        auto raw = dest ? static_cast<std::uint32_t>(*dest) : noEdge;
        archive.integer(raw);
        require(raw == noEdge || raw < states, "program_invalid",
                "transition index is out of range");
        if constexpr (A::reading) {
            if (raw != noEdge)
                dest = raw;
        }
    });
    require(program.transitions.size() == expected, "program_invalid", "wrong transition count");
}

void checkGradeTableIndex(std::uint32_t index, std::size_t tableCount) {
    require(index < tableCount, "reference_dangling", "grade table index is out of range");
}

template <class A, class T>
void prepared(A& archive, T& value, const CompiledArtifactLimits& limit,
              PreparedPayloadBounds bounds, bool checkRelations = true) {
    const auto requirements = std::min(bounds.requirements, limit.packed.maxPackedRequirements);
    scoreData(archive, value.score, limit, bounds.phases, checkRelations);
    // end Beat + absent body + three counts + deadline + expansion + minimum program
    constexpr std::size_t minimumRowBytes = 16 + 1 + 4 + 8 + 4 + 8 + 22;
    rows(
        archive, value.requirements, requirements, minimumRowBytes,
        [&](auto& row) {
            beat(archive, row.beats.end);
            opt(
                archive, row.beats.body,
                [&](auto& body) {
                    beat(archive, body.first);
                    beat(archive, body.second);
                    require(body.first <= body.second, "scalar_invalid",
                            "body interval is reversed");
                },
                [] {
                    return std::pair{timing::RationalBeat::zero(), timing::RationalBeat::zero()};
                });
            std::optional<judgement::PhaseKind> prior;
            const auto phase = [&](auto& p) {
                u8enum(archive, p, 3);
                require(!prior || *prior < p, "row_order", "prepared phases are out of order");
                prior = p;
            };
            rows(
                archive, row.beats.phaseTargets, 4, 17,
                [&](auto& target) {
                    phase(target.first);
                    beat(archive, target.second);
                },
                [] { return std::pair{judgement::PhaseKind::tap, timing::RationalBeat::zero()}; });
            archive.integer(row.deadline);
            prior.reset();
            rows(archive, row.measureTables, 4, 2, [&](auto& measure) {
                phase(measure.phase);
                opt(
                    archive, measure.gradeTable,
                    [&](auto& index) {
                        archive.integer(index);
                        if (checkRelations)
                            checkGradeTableIndex(index, value.score.gradeTables.size());
                    },
                    [] { return std::uint32_t{}; });
            });
            archive.integer(row.expandedPatternNodes);
            bounded(row.expandedPatternNodes, bounds.expandedNodes,
                    "prepare.remainingExpandedPatternNodes", "/rows/expandedPatternNodes");
            bounds.expandedNodes -= row.expandedPatternNodes;
            programData(archive, row.program, limit, bounds.states);
            if (checkRelations)
                verifyProgram(row.program);
        },
        [] {
            return PreparedPayloadRow{
                {timing::RationalBeat::zero(), std::nullopt, {}}, 0, {}, 0, {}};
        });
    require(value.requirements.size() == bounds.requirements, "length_invalid",
            "JPR1 and GPR0 requirement counts differ");
}

auto wireError(Rejection error, std::string_view tag) -> core::Error {
    const auto budget = error.reason == "limit_exceeded" || error.reason == "allocation_failed";
    auto result =
        core::Error{budget ? "capability.budget_insufficient" : "packed.requirements.invalid",
                    std::string{error.message}}
            .withContext("reason", std::string{error.reason})
            .withContext("fieldPath", "/" + std::string{tag} + std::string{error.path});
    if (budget) {
        result.withContext("category", "budget_exceeded");
        result.withContext("budgetId", std::string{error.budgetId.empty() ? tag : error.budgetId});
        if (error.limit)
            result.withContext("limit", std::to_string(*error.limit));
        if (error.required)
            result.withContext("requiredAtLeast", std::to_string(*error.required));
    }
    return result;
}

auto sectionCap(const CompiledArtifactLimits& limits) -> std::size_t {
    return std::min({limits.packed.maxPackedSectionBytes, limits.packed.maxPackedDecodedBytes,
                     chart::PackedChartLimits{}.maxPackedSectionBytes});
}

#define CUEXIS_PAYLOAD_CODEC(Name, Type, Visitor, Tag)                                             \
    auto encode##Name(const Type& value, const CompiledArtifactLimits& limits)                     \
        -> core::Result<std::vector<std::byte>> {                                                  \
        try {                                                                                      \
            Output output{sectionCap(limits)};                                                     \
            Visitor(output, value, limits);                                                        \
            return std::move(output.bytes);                                                        \
        } catch (Rejection error) {                                                                \
            return core::unexpected(wireError(error, Tag));                                        \
        }                                                                                          \
    }                                                                                              \
    auto decode##Name(std::span<const std::byte> bytes, const CompiledArtifactLimits& limits)      \
        -> core::Result<Type> {                                                                    \
        try {                                                                                      \
            bounded(bytes.size(), sectionCap(limits), "payload.sectionBytes");                     \
            Input input{bytes};                                                                    \
            Type value{};                                                                          \
            Visitor(input, value, limits);                                                         \
            input.finish();                                                                        \
            return value;                                                                          \
        } catch (Rejection error) {                                                                \
            return core::unexpected(wireError(error, Tag));                                        \
        }                                                                                          \
    }

} // namespace

CUEXIS_PAYLOAD_CODEC(ScenePayload, SceneRows, scene, "SCN1")
CUEXIS_PAYLOAD_CODEC(BehaviorPayload, BehaviorRows, behavior, "BHV1")
CUEXIS_PAYLOAD_CODEC(AnimationPayload, AnimationRows, animation, "ANI1")
CUEXIS_PAYLOAD_CODEC(TimingPayload, TimingPayloadRows, timingData, "TIM1")
CUEXIS_PAYLOAD_CODEC(ResourcePayload, ResourceRows, resource, "RES1")

#undef CUEXIS_PAYLOAD_CODEC

auto encodeScorePayload(const judgement::PreparedNormalizedScore& score,
                        const CompiledArtifactLimits& limits)
    -> core::Result<std::vector<std::byte>> {
    try {
        Output output{sectionCap(limits)};
        scoreData(output, score, limits,
                  std::min(limits.packed.maxPackedRequirements, SIZE_MAX / 4) * 4);
        return std::move(output.bytes);
    } catch (Rejection error) {
        return core::unexpected(wireError(error, "JPR1"));
    } catch (const core::Error& error) {
        return core::unexpected(error);
    } catch (const std::exception&) {
        return core::unexpected(wireError({"allocation_failed", "unable to encode score"}, "JPR1"));
    }
}

auto encodePreparedPayload(const PreparedPayloadRows& value, const CompiledArtifactLimits& limits,
                           PreparedPayloadBounds bounds) -> core::Result<std::vector<std::byte>> {
    try {
        Output output{sectionCap(limits)};
        prepared(output, value, limits, bounds);
        return std::move(output.bytes);
    } catch (Rejection error) {
        return core::unexpected(wireError(error, "JPR1"));
    } catch (const core::Error& error) {
        return core::unexpected(error);
    } catch (const std::exception&) {
        return core::unexpected(
            wireError({"allocation_failed", "unable to encode prepared rows"}, "JPR1"));
    }
}

namespace {
auto readPreparedPayload(std::span<const std::byte> bytes, const CompiledArtifactLimits& limits,
                         PreparedPayloadBounds bounds, bool checkRelations)
    -> core::Result<PreparedPayloadRows> {
    try {
        bounded(bytes.size(), sectionCap(limits), "payload.sectionBytes");
        Input input{bytes};
        PreparedPayloadRows value;
        prepared(input, value, limits, bounds, checkRelations);
        input.finish();
        return value;
    } catch (Rejection error) {
        return core::unexpected(wireError(error, "JPR1"));
    } catch (const core::Error& error) {
        return core::unexpected(error);
    } catch (const std::exception&) {
        return core::unexpected(
            wireError({"allocation_failed", "unable to decode prepared rows"}, "JPR1"));
    }
}

} // namespace

auto decodePreparedPayload(std::span<const std::byte> bytes, const CompiledArtifactLimits& limits,
                           PreparedPayloadBounds bounds) -> core::Result<PreparedPayloadRows> {
    return readPreparedPayload(bytes, limits, bounds, true);
}

auto decodePreparedPayloadStructure(std::span<const std::byte> bytes,
                                    const CompiledArtifactLimits& limits,
                                    PreparedPayloadBounds bounds)
    -> core::Result<PreparedPayloadRows> {
    return readPreparedPayload(bytes, limits, bounds, false);
}

auto validatePreparedPayloadRelations(const PreparedPayloadRows& value, std::size_t phaseCount)
    -> core::Result<void> {
    try {
        // Match the eager codec's relation order: unit ordinals, normalized score, then
        // each row's measure references before its program liveness.
        for (const auto& unit : value.score.units) {
            for (const auto index : unit.phaseIndices)
                checkScorePhaseOrdinal(index, phaseCount);
        }
        checkNormalizedScore(value.score);
        for (const auto& row : value.requirements) {
            for (const auto& measure : row.measureTables) {
                if (measure.gradeTable)
                    checkGradeTableIndex(*measure.gradeTable, value.score.gradeTables.size());
            }
            verifyProgram(row.program);
        }
        return {};
    } catch (Rejection error) {
        return core::unexpected(wireError(error, "JPR1"));
    } catch (const core::Error& error) {
        return core::unexpected(error);
    } catch (const std::exception&) {
        return core::unexpected(
            wireError({"allocation_failed", "unable to decode prepared rows"}, "JPR1"));
    }
}

} // namespace cuexis::gameplay_packed::detail
