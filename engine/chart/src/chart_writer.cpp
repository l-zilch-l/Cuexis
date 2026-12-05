#include <cuexis/chart/chart_writer.hpp>

#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/core/math.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/json/value.hpp>

#include <cuexis_internal/prepare_trace.hpp>

#include "chart_writer_internal.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <new>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cuexis::chart {
namespace {

using Array = json::Value::Array;
using Object = json::Value::Object;

constexpr std::string_view lossDetailFieldNotInTarget = "field_not_in_target";
constexpr std::string_view lossDetailFieldOmitted = "field_omitted";
constexpr std::string_view lossDetailValueChanged = "value_changed";

[[nodiscard]] auto beatValue(const RationalBeat& beat) -> json::Value {
    Object result;
    result.emplace("denominator", json::Value{beat.denominator()});
    result.emplace("numerator", json::Value{beat.numerator()});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto vec3Value(const core::Vec3& value) -> json::Value {
    Array result;
    result.emplace_back(static_cast<double>(value.x));
    result.emplace_back(static_cast<double>(value.y));
    result.emplace_back(static_cast<double>(value.z));
    return json::Value{std::move(result)};
}

[[nodiscard]] auto quatValue(const core::Quat& value) -> json::Value {
    Array result;
    result.emplace_back(static_cast<double>(value.x));
    result.emplace_back(static_cast<double>(value.y));
    result.emplace_back(static_cast<double>(value.z));
    result.emplace_back(static_cast<double>(value.w));
    return json::Value{std::move(result)};
}

[[nodiscard]] auto referenceValue(std::string_view domain, std::string value) -> json::Value {
    Object result;
    result.emplace("domain", json::Value{std::string{domain}});
    result.emplace("id", json::Value{std::move(value)});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto opaqueValue(const OpaqueJson& value) -> core::Result<json::Value> {
    return json::parse(value.canonicalText, {.maxBytes = value.canonicalText.size() + 1,
                                             .maxDepth = 64,
                                             .maxStringBytes = value.canonicalText.size() + 1});
}

[[nodiscard]] auto transformValue(const TransformData& transform) -> json::Value {
    Object result;
    result.emplace("position", vec3Value(transform.position));
    result.emplace("rotation", quatValue(transform.rotation));
    result.emplace("scale", vec3Value(transform.scale));
    result.emplace("version", json::Value{std::uint64_t{1}});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto componentsValue(const ObjectComponents& components) -> json::Value {
    Object result;
    if (components.transform) {
        result.emplace("cuexis.transform", transformValue(*components.transform));
    }
    if (components.renderable) {
        Object renderable;
        renderable.emplace("material",
                           referenceValue("asset", components.renderable->material.value));
        renderable.emplace("mesh", referenceValue("asset", components.renderable->mesh.value));
        renderable.emplace("version", json::Value{std::uint64_t{1}});
        result.emplace("cuexis.renderable", json::Value{std::move(renderable)});
    }
    if (components.behavior) {
        Object behavior;
        behavior.emplace("behavior",
                         referenceValue("behavior", components.behavior->behavior.value));
        behavior.emplace("version", json::Value{std::uint64_t{1}});
        result.emplace("cuexis.behavior", json::Value{std::move(behavior)});
    }
    if (components.note) {
        Object note;
        if (components.note->beat) {
            note.emplace("beat", beatValue(*components.note->beat));
        }
        note.emplace("version", json::Value{std::uint64_t{1}});
        result.emplace("cuexis.note", json::Value{std::move(note)});
    }
    if (components.element) {
        Object element;
        element.emplace("version", json::Value{std::uint64_t{1}});
        result.emplace("cuexis.element", json::Value{std::move(element)});
    }
    if (components.camera) {
        Object camera;
        camera.emplace("far", json::Value{components.camera->farPlane});
        camera.emplace("fovY", json::Value{components.camera->fovY});
        camera.emplace("near", json::Value{components.camera->nearPlane});
        camera.emplace("type", json::Value{components.camera->type});
        camera.emplace("version", json::Value{std::uint64_t{1}});
        result.emplace("cuexis.camera", json::Value{std::move(camera)});
    }
    return json::Value{std::move(result)};
}

[[nodiscard]] auto behaviorPropertyName(BehaviorProperty property) -> std::string_view {
    switch (property) {
    case BehaviorProperty::TransformPositionX:
        return "transform.position.x";
    case BehaviorProperty::TransformPositionY:
        return "transform.position.y";
    case BehaviorProperty::TransformPositionZ:
        return "transform.position.z";
    case BehaviorProperty::TransformRotation:
        return "transform.rotation";
    case BehaviorProperty::TransformScale:
        return "transform.scale";
    case BehaviorProperty::CameraFovY:
        return "camera.fovY";
    case BehaviorProperty::MaterialOpacity:
        return "material.opacity";
    case BehaviorProperty::MaterialTint:
        return "material.tint";
    }
    return "";
}

[[nodiscard]] auto behaviorStepPropertyName(BehaviorStepProperty property) -> std::string_view {
    switch (property) {
    case BehaviorStepProperty::RenderVisible:
        return "render.visible";
    case BehaviorStepProperty::RenderMaterial:
        return "render.material";
    }
    return "";
}

[[nodiscard]] auto animationPropertyName(AnimationProperty property) -> std::string_view {
    switch (property) {
    case AnimationProperty::TransformPositionX:
        return "transform.position.x";
    case AnimationProperty::TransformPositionY:
        return "transform.position.y";
    case AnimationProperty::TransformPositionZ:
        return "transform.position.z";
    case AnimationProperty::TransformRotation:
        return "transform.rotation";
    case AnimationProperty::TransformScale:
        return "transform.scale";
    case AnimationProperty::MaterialOpacity:
        return "material.opacity";
    case AnimationProperty::MaterialTint:
        return "material.tint";
    }
    return "";
}

[[nodiscard]] auto animationStepPropertyName(AnimationStepProperty property) -> std::string_view {
    switch (property) {
    case AnimationStepProperty::RenderVisible:
        return "render.visible";
    case AnimationStepProperty::RenderMaterial:
        return "render.material";
    }
    return "";
}

template <typename Value> [[nodiscard]] auto continuousValue(const Value& value) -> json::Value {
    return std::visit(
        [](const auto& item) -> json::Value {
            using Item = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<Item, double>) {
                return json::Value{item};
            } else if constexpr (std::is_same_v<Item, core::Vec3>) {
                return vec3Value(item);
            } else {
                return quatValue(item);
            }
        },
        value);
}

template <typename Value> [[nodiscard]] auto stepValue(const Value& value) -> json::Value {
    return std::visit(
        [](const auto& item) -> json::Value {
            using Item = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<Item, bool>) {
                return json::Value{item};
            } else {
                return referenceValue("asset", item.value);
            }
        },
        value);
}

[[nodiscard]] auto behaviorEventValue(const BehaviorEvent& event) -> json::Value {
    Object result;
    result.emplace("durationBeats", beatValue(event.durationBeats));
    result.emplace("endSlope", json::Value{event.endSlope});
    result.emplace("endValue", continuousValue(event.endValue));
    if (event.groupId) {
        result.emplace("groupId", json::Value{*event.groupId});
    }
    result.emplace("property", json::Value{std::string{behaviorPropertyName(event.property)}});
    result.emplace("startBeat", beatValue(event.startBeat));
    result.emplace("startSlope", json::Value{event.startSlope});
    result.emplace("startValue", continuousValue(event.startValue));
    return json::Value{std::move(result)};
}

[[nodiscard]] auto behaviorStepEventValue(const BehaviorStepEvent& event) -> json::Value {
    Object result;
    result.emplace("beat", beatValue(event.beat));
    if (event.groupId) {
        result.emplace("groupId", json::Value{*event.groupId});
    }
    result.emplace("property", json::Value{std::string{behaviorStepPropertyName(event.property)}});
    result.emplace("value", stepValue(event.value));
    return json::Value{std::move(result)};
}

[[nodiscard]] auto animationClipValue(const AnimationClip& clip, bool includeId) -> json::Value {
    Object result;
    result.emplace("durationBeats", beatValue(clip.durationBeats));
    if (includeId) {
        result.emplace("id", json::Value{clip.id});
    }

    Array stepTracks;
    for (const auto& track : clip.stepTracks) {
        Object trackValue;
        trackValue.emplace("property",
                           json::Value{std::string{animationStepPropertyName(track.property)}});
        Array steps;
        for (const auto& step : track.steps) {
            Object stepObject;
            stepObject.emplace("beat", beatValue(step.beat));
            stepObject.emplace("value", stepValue(step.value));
            steps.emplace_back(json::Value{std::move(stepObject)});
        }
        trackValue.emplace("steps", json::Value{std::move(steps)});
        stepTracks.emplace_back(json::Value{std::move(trackValue)});
    }
    result.emplace("stepTracks", json::Value{std::move(stepTracks)});

    Array tracks;
    for (const auto& track : clip.tracks) {
        Object trackValue;
        trackValue.emplace("property",
                           json::Value{std::string{animationPropertyName(track.property)}});
        Array segments;
        for (const auto& segment : track.segments) {
            Object segmentValue;
            segmentValue.emplace("durationBeats", beatValue(segment.durationBeats));
            segmentValue.emplace("endSlope", json::Value{segment.endSlope});
            segmentValue.emplace("endValue", continuousValue(segment.endValue));
            segmentValue.emplace("startBeat", beatValue(segment.startBeat));
            segmentValue.emplace("startSlope", json::Value{segment.startSlope});
            segmentValue.emplace("startValue", continuousValue(segment.startValue));
            segments.emplace_back(json::Value{std::move(segmentValue)});
        }
        trackValue.emplace("segments", json::Value{std::move(segments)});
        tracks.emplace_back(json::Value{std::move(trackValue)});
    }
    result.emplace("tracks", json::Value{std::move(tracks)});
    result.emplace("version", json::Value{std::uint64_t{1}});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto requiredExtensionsValue(const std::vector<RequiredExtension>& extensions)
    -> json::Value {
    Array result;
    for (const auto& extension : extensions) {
        Object item;
        item.emplace("id", json::Value{extension.id});
        item.emplace("version", json::Value{std::uint64_t{extension.version}});
        result.emplace_back(json::Value{std::move(item)});
    }
    return json::Value{std::move(result)};
}

[[nodiscard]] auto integerValue(const json::Value& value) -> std::optional<std::int64_t> {
    if (const auto* signedValue = value.signedInteger()) {
        return *signedValue;
    }
    const auto* unsignedValue = value.unsignedInteger();
    if (unsignedValue == nullptr ||
        *unsignedValue > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(*unsignedValue);
}

[[nodiscard]] auto normalizeRational(json::Value& value) -> core::Result<void> {
    auto* object = value.object();
    if (object == nullptr || object->size() != 2 || !object->contains("numerator") ||
        !object->contains("denominator")) {
        return {};
    }
    const auto numerator = integerValue(object->at("numerator"));
    const auto denominator = integerValue(object->at("denominator"));
    if (!numerator || !denominator) {
        return core::unexpected(
            core::Error{"chart.writer.rational_invalid", "Rational value is not integral"});
    }
    auto rational = RationalBeat::create(*numerator, *denominator);
    if (!rational) {
        return core::unexpected(std::move(rational.error()));
    }
    object->insert_or_assign("denominator", json::Value{rational->denominator()});
    object->insert_or_assign("numerator", json::Value{rational->numerator()});
    return {};
}

[[nodiscard]] auto rationalSortKey(const json::Value& value) -> std::optional<RationalBeat> {
    const auto* object = value.object();
    if (object == nullptr) {
        return std::nullopt;
    }
    const auto numeratorValue = value.find("numerator");
    const auto denominatorValue = value.find("denominator");
    if (numeratorValue == nullptr || denominatorValue == nullptr) {
        return std::nullopt;
    }
    const auto numerator = integerValue(*numeratorValue);
    const auto denominator = integerValue(*denominatorValue);
    if (!numerator || !denominator) {
        return std::nullopt;
    }
    auto result = RationalBeat::create(*numerator, *denominator);
    return result ? std::optional<RationalBeat>{*result} : std::nullopt;
}

template <typename ComparePrimary>
[[nodiscard]] auto sortWithCanonicalTieBreak(json::Value& value, ComparePrimary comparePrimary)
    -> core::Result<void> {
    auto* array = value.array();
    if (array == nullptr) {
        return {};
    }

    std::ranges::sort(*array, [&](const json::Value& left, const json::Value& right) {
        return comparePrimary(left, right) < 0;
    });
    for (std::size_t begin = 0; begin < array->size();) {
        std::size_t end = begin + 1;
        while (end < array->size() && comparePrimary((*array)[begin], (*array)[end]) == 0) {
            ++end;
        }
        if (end - begin > 1) {
            std::vector<std::string> keys;
            keys.reserve(end - begin);
            for (std::size_t index = begin; index < end; ++index) {
                auto serialized = json::serialize((*array)[index]);
                if (!serialized) {
                    return core::unexpected(
                        core::Error{"chart.writer.tie_break_failed",
                                    "Canonical array tie-break serialization failed"}
                            .withCause(std::move(serialized.error())));
                }
                keys.push_back(std::move(*serialized));
            }

            std::vector<std::pair<std::string, json::Value>> decorated;
            decorated.reserve(end - begin);
            for (std::size_t index = begin; index < end; ++index) {
                decorated.emplace_back(std::move(keys[index - begin]), std::move((*array)[index]));
            }
            std::ranges::sort(decorated, {}, &std::pair<std::string, json::Value>::first);
            for (std::size_t index = begin; index < end; ++index) {
                (*array)[index] = std::move(decorated[index - begin].second);
            }
        }
        begin = end;
    }
    return {};
}

[[nodiscard]] auto sortByStringKey(json::Value& value, std::string_view key) -> core::Result<void> {
    return sortWithCanonicalTieBreak(
        value, [key](const json::Value& left, const json::Value& right) {
            const auto* leftValue = left.find(key);
            const auto* rightValue = right.find(key);
            const auto* leftString = leftValue != nullptr ? leftValue->string() : nullptr;
            const auto* rightString = rightValue != nullptr ? rightValue->string() : nullptr;
            if (leftString == nullptr || rightString == nullptr) {
                return leftString != nullptr ? -1 : (rightString != nullptr ? 1 : 0);
            }
            return *leftString < *rightString ? -1 : (*rightString < *leftString ? 1 : 0);
        });
}

[[nodiscard]] auto sortByRationalKey(json::Value& value, std::string_view key)
    -> core::Result<void> {
    return sortWithCanonicalTieBreak(value, [key](const json::Value& left,
                                                  const json::Value& right) {
        const auto* leftValue = left.find(key);
        const auto* rightValue = right.find(key);
        const auto leftBeat = leftValue != nullptr ? rationalSortKey(*leftValue) : std::nullopt;
        const auto rightBeat = rightValue != nullptr ? rationalSortKey(*rightValue) : std::nullopt;
        if (!leftBeat || !rightBeat) {
            return leftBeat ? -1 : (rightBeat ? 1 : 0);
        }
        return *leftBeat < *rightBeat ? -1 : (*rightBeat < *leftBeat ? 1 : 0);
    });
}

[[nodiscard]] auto sortByStringAndRationalKey(json::Value& value, std::string_view stringKey,
                                              std::string_view rationalKey) -> core::Result<void> {
    return sortWithCanonicalTieBreak(value, [stringKey, rationalKey](const json::Value& left,
                                                                     const json::Value& right) {
        const auto* leftStringValue = left.find(stringKey);
        const auto* rightStringValue = right.find(stringKey);
        const auto* leftString = leftStringValue != nullptr ? leftStringValue->string() : nullptr;
        const auto* rightString =
            rightStringValue != nullptr ? rightStringValue->string() : nullptr;
        if (leftString == nullptr || rightString == nullptr) {
            return leftString != nullptr ? -1 : (rightString != nullptr ? 1 : 0);
        }
        if (*leftString != *rightString) {
            return *leftString < *rightString ? -1 : 1;
        }
        const auto* leftRationalValue = left.find(rationalKey);
        const auto* rightRationalValue = right.find(rationalKey);
        const auto leftRational =
            leftRationalValue != nullptr ? rationalSortKey(*leftRationalValue) : std::nullopt;
        const auto rightRational =
            rightRationalValue != nullptr ? rationalSortKey(*rightRationalValue) : std::nullopt;
        if (!leftRational || !rightRational) {
            return leftRational ? -1 : (rightRational ? 1 : 0);
        }
        return *leftRational < *rightRational ? -1 : (*rightRational < *leftRational ? 1 : 0);
    });
}

[[nodiscard]] auto sortStrings(json::Value& value) -> core::Result<void> {
    return sortWithCanonicalTieBreak(value, [](const json::Value& left, const json::Value& right) {
        const auto* leftString = left.string();
        const auto* rightString = right.string();
        if (leftString == nullptr || rightString == nullptr) {
            return leftString != nullptr ? -1 : (rightString != nullptr ? 1 : 0);
        }
        return *leftString < *rightString ? -1 : (*rightString < *leftString ? 1 : 0);
    });
}

[[nodiscard]] auto canonicalize(json::Value& value, bool sortBehaviorArrays, bool opaque = false)
    -> core::Result<void> {
    if (const auto* number = value.number()) {
        if (!std::isfinite(*number)) {
            return core::unexpected(core::Error{"chart.writer.number_non_finite",
                                                "Canonical JSON requires finite numbers"});
        }
        if (*number == 0.0) {
            value = json::Value{0.0};
        }
        return {};
    }
    if (auto* array = value.array()) {
        for (auto& item : *array) {
            auto normalized = canonicalize(item, sortBehaviorArrays, opaque);
            if (!normalized) {
                return normalized;
            }
        }
        return {};
    }
    auto* object = value.object();
    if (object == nullptr) {
        return {};
    }
    if (!opaque) {
        auto normalized = normalizeRational(value);
        if (!normalized) {
            return normalized;
        }
        object = value.object();
    }
    for (auto& [key, child] : *object) {
        const bool childOpaque = opaque || key == "extensions" || key == "metadata";
        auto normalized = canonicalize(child, sortBehaviorArrays, childOpaque);
        if (!normalized) {
            return normalized;
        }
    }
    if (opaque) {
        return {};
    }

    const auto sortField = [&](std::string_view field, std::string_view key) -> core::Result<void> {
        if (auto* child = value.find(field)) {
            return sortByStringKey(*child, key);
        }
        return {};
    };
    constexpr std::array stringSortFields{
        std::pair{std::string_view{"parameters"}, std::string_view{"id"}},
        std::pair{std::string_view{"templates"}, std::string_view{"id"}},
        std::pair{std::string_view{"behaviors"}, std::string_view{"id"}},
        std::pair{std::string_view{"animationTemplateImports"}, std::string_view{"id"}},
        std::pair{std::string_view{"animationClips"}, std::string_view{"id"}},
        std::pair{std::string_view{"objects"}, std::string_view{"id"}},
        std::pair{std::string_view{"requiredExtensions"}, std::string_view{"id"}},
        std::pair{std::string_view{"tracks"}, std::string_view{"property"}},
        std::pair{std::string_view{"stepTracks"}, std::string_view{"property"}},
        std::pair{std::string_view{"templateBindings"}, std::string_view{"bindingId"}},
        std::pair{std::string_view{"layers"}, std::string_view{"layerId"}},
        std::pair{std::string_view{"blendGroups"}, std::string_view{"groupId"}},
        std::pair{std::string_view{"instances"}, std::string_view{"instanceId"}},
    };
    for (const auto& [field, key] : stringSortFields) {
        if (auto sorted = sortField(field, key); !sorted) {
            return sorted;
        }
    }
    if (auto* segments = value.find("segments")) {
        if (auto sorted = sortByRationalKey(*segments, "startBeat"); !sorted) {
            return sorted;
        }
    }
    if (auto* steps = value.find("steps")) {
        if (auto sorted = sortByRationalKey(*steps, "beat"); !sorted) {
            return sorted;
        }
    }
    if (auto* tempoEvents = value.find("tempoEvents")) {
        if (auto sorted = sortByRationalKey(*tempoEvents, "startBeat"); !sorted) {
            return sorted;
        }
    }
    if (auto* stops = value.find("stops")) {
        if (auto sorted = sortByRationalKey(*stops, "beat"); !sorted) {
            return sorted;
        }
    }
    if (sortBehaviorArrays) {
        if (auto* events = value.find("events")) {
            if (auto sorted = sortByStringAndRationalKey(*events, "property", "startBeat");
                !sorted) {
                return sorted;
            }
        }
        if (auto* stepEvents = value.find("stepEvents")) {
            if (auto sorted = sortByStringAndRationalKey(*stepEvents, "property", "beat");
                !sorted) {
                return sorted;
            }
        }
    }
    if (auto* properties = value.find("properties")) {
        if (auto sorted = sortStrings(*properties); !sorted) {
            return sorted;
        }
    }
    if (auto* prefixes = value.find("prefixes")) {
        if (auto sorted = sortStrings(*prefixes); !sorted) {
            return sorted;
        }
    }
    return {};
}

[[nodiscard]] auto serializeCanonical(json::Value value, bool sortBehaviorArrays = false)
    -> core::Result<std::string> {
    if (auto normalized =
            [&] {
                const internal::PrepareTraceScope trace{"chart_canonical_normalize"};
                return canonicalize(value, sortBehaviorArrays);
            }();
        !normalized) {
        return core::unexpected(std::move(normalized.error()));
    }
    auto serialized = [&] {
        const internal::PrepareTraceScope trace{"chart_canonical_dump"};
        return json::serialize(value, json::SerializeStyle::Pretty);
    }();
    if (!serialized) {
        return serialized;
    }
    while (!serialized->empty() && (serialized->back() == '\n' || serialized->back() == '\r')) {
        serialized->pop_back();
    }
    serialized->push_back('\n');
    return serialized;
}

// ---------------------------------------------------------------------------------------------
// Checked-write encoding: a full v3 value tree plus every known target-unrepresentable loss.
// ---------------------------------------------------------------------------------------------

struct EncodedChart final {
    json::Value value;
    std::vector<ChartWriteLoss> losses;
};

[[nodiscard]] auto escapeSegment(std::string_view segment) -> std::string {
    std::string escaped;
    escaped.reserve(segment.size());
    for (const char character : segment) {
        if (character == '~') {
            escaped += "~0";
        } else if (character == '/') {
            escaped += "~1";
        } else {
            escaped.push_back(character);
        }
    }
    return escaped;
}

[[nodiscard]] auto lossLocator(const ChartWriteLoss& loss) -> std::string {
    std::string locator = loss.objectOrPath;
    locator.push_back('/');
    locator += escapeSegment(loss.field);
    return locator;
}

void addLoss(std::vector<ChartWriteLoss>& losses, std::string objectOrPath, std::string field,
             ChartWriteLossKind kind, std::string detail) {
    losses.push_back(
        ChartWriteLoss{std::move(objectOrPath), std::move(field), kind, std::move(detail)});
}

[[nodiscard]] auto appendSegment(std::string_view parent, std::string_view segment) -> std::string {
    std::string result{parent};
    result.push_back('/');
    result += escapeSegment(segment);
    return result;
}

[[nodiscard]] auto selector(std::string_view id) -> std::string {
    std::string result{"@"};
    result += id;
    return result;
}

[[nodiscard]] auto tempoEventValue(const TempoEvent& event) -> json::Value {
    Object result;
    result.emplace("durationBeats", beatValue(event.durationBeats));
    result.emplace("endBpm", json::Value{event.endBpm});
    result.emplace("endSlope", json::Value{event.endSlope});
    result.emplace("startBeat", beatValue(event.startBeat));
    result.emplace("startBpm", json::Value{event.startBpm});
    result.emplace("startSlope", json::Value{event.startSlope});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto timingStopValue(const TimingStop& stop) -> json::Value {
    Object result;
    result.emplace("beat", beatValue(stop.beat));
    result.emplace("durationMs", json::Value{stop.durationMs});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto chartAudioValue(const ChartAudioData& audio) -> json::Value {
    Object result;
    result.emplace("mainMusic", referenceValue("asset", audio.mainMusic.value));
    result.emplace("version", json::Value{std::uint64_t{audio.version}});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto cameraValue(const CameraData& camera, std::vector<ChartWriteLoss>& losses)
    -> json::Value {
    Object result;
    if (camera.defaultTransform) {
        Object transform;
        transform.emplace("position", vec3Value(camera.defaultTransform->position));
        result.emplace("defaultTransform", json::Value{std::move(transform)});
        const core::Quat identity{0.0F, 0.0F, 0.0F, 1.0F};
        const core::Vec3 unitScale{1.0F, 1.0F, 1.0F};
        if (!(camera.defaultTransform->rotation == identity)) {
            addLoss(losses, "$/camera/defaultTransform", "rotation",
                    ChartWriteLossKind::TargetUnrepresentable,
                    std::string{lossDetailFieldNotInTarget});
        }
        if (!(camera.defaultTransform->scale == unitScale)) {
            addLoss(losses, "$/camera/defaultTransform", "scale",
                    ChartWriteLossKind::TargetUnrepresentable,
                    std::string{lossDetailFieldNotInTarget});
        }
    }
    result.emplace("far", json::Value{camera.farPlane});
    result.emplace("fovY", json::Value{camera.fovY});
    result.emplace("near", json::Value{camera.nearPlane});
    result.emplace("pitch", json::Value{camera.pitch});
    result.emplace("roll", json::Value{camera.roll});
    result.emplace("type", json::Value{camera.type});
    result.emplace("yaw", json::Value{camera.yaw});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto timingValue(const ChartTiming& timing) -> json::Value {
    Object result;
    result.emplace("defaultBpm", json::Value{timing.defaultBpm});
    result.emplace("offsetMs", json::Value{timing.offsetMs});
    Array stops;
    stops.reserve(timing.stops.size());
    for (const auto& stop : timing.stops) {
        stops.emplace_back(timingStopValue(stop));
    }
    result.emplace("stops", json::Value{std::move(stops)});
    Array tempoEvents;
    tempoEvents.reserve(timing.tempoEvents.size());
    for (const auto& event : timing.tempoEvents) {
        tempoEvents.emplace_back(tempoEventValue(event));
    }
    result.emplace("tempoEvents", json::Value{std::move(tempoEvents)});
    return json::Value{std::move(result)};
}

// Builds the patch array that turns `parent` components into `child` components. Every component
// is compared by name and replaced as a whole; the whole-component paths are the only patch paths
// the v3 Reader accepts.
[[nodiscard]] auto componentPatchArray(const ObjectComponents& parent,
                                       const ObjectComponents& child) -> Array {
    const auto parentValue = componentsValue(parent);
    const auto childValue = componentsValue(child);
    const auto* parentObject = parentValue.object();
    const auto* childObject = childValue.object();
    std::set<std::string> names;
    for (const auto& [name, ignored] : *parentObject) {
        static_cast<void>(ignored);
        names.insert(name);
    }
    for (const auto& [name, ignored] : *childObject) {
        static_cast<void>(ignored);
        names.insert(name);
    }

    Array patches;
    for (const auto& name : names) {
        const auto parentPosition = parentObject->find(name);
        const auto childPosition = childObject->find(name);
        Object patch;
        if (parentPosition == parentObject->end()) {
            patch.emplace("op", json::Value{"add"});
            patch.emplace("path", json::Value{"/components/" + name});
            patch.emplace("value", childPosition->second);
        } else if (childPosition == childObject->end()) {
            patch.emplace("op", json::Value{"remove"});
            patch.emplace("path", json::Value{"/components/" + name});
        } else if (!(parentPosition->second == childPosition->second)) {
            patch.emplace("op", json::Value{"replace"});
            patch.emplace("path", json::Value{"/components/" + name});
            patch.emplace("value", childPosition->second);
        } else {
            continue;
        }
        patches.emplace_back(json::Value{std::move(patch)});
    }
    return patches;
}

[[nodiscard]] auto encodeTemplates(const std::vector<ChartTemplate>& templates)
    -> core::Result<Array> {
    std::map<std::string, const ChartTemplate*> byId;
    for (const auto& item : templates) {
        byId.emplace(item.id.value, &item);
    }

    Array result;
    result.reserve(templates.size());
    for (const auto& item : templates) {
        Object value;
        auto extensions = opaqueValue(item.extensions);
        if (!extensions) {
            return core::unexpected(
                core::Error{"chart.writer.opaque_json_invalid",
                            "Chart template extensions could not be serialized"});
        }
        value.emplace("extensions", std::move(*extensions));
        value.emplace("id", json::Value{item.id.value});
        if (item.name) {
            value.emplace("name", json::Value{*item.name});
        }
        if (item.extends) {
            const auto parentPosition = byId.find(item.extends->value);
            if (parentPosition == byId.end()) {
                return core::unexpected(
                    core::Error{"chart.writer.fidelity_unknown",
                                "A derived template refers to a missing parent template"}
                        .withContext("path", appendSegment(appendSegment("$/templates",
                                                                         selector(item.id.value)),
                                                           "extends")));
            }
            Object extends;
            extends.emplace("domain", json::Value{"template"});
            extends.emplace("id", json::Value{item.extends->value});
            value.emplace("extends", json::Value{std::move(extends)});
            value.emplace("patch", json::Value{componentPatchArray(
                                       parentPosition->second->prototype, item.prototype)});
        } else {
            value.emplace("extends", json::Value{nullptr});
            Object prototype;
            prototype.emplace("components", componentsValue(item.prototype));
            value.emplace("prototype", json::Value{std::move(prototype)});
        }
        result.emplace_back(json::Value{std::move(value)});
    }
    return result;
}

[[nodiscard]] auto encodeObjects(const std::vector<ChartObject>& objects,
                                 const std::vector<ChartTemplate>& templates)
    -> core::Result<Array> {
    std::map<std::string, const ChartTemplate*> templatesById;
    for (const auto& item : templates) {
        templatesById.emplace(item.id.value, &item);
    }

    Array result;
    result.reserve(objects.size());
    for (const auto& item : objects) {
        Object value;
        auto extensions = opaqueValue(item.extensions);
        if (!extensions) {
            return core::unexpected(core::Error{"chart.writer.opaque_json_invalid",
                                                "Chart object extensions could not be serialized"});
        }
        value.emplace("extensions", std::move(*extensions));
        value.emplace("id", json::Value{item.id.value});
        if (item.name) {
            value.emplace("name", json::Value{*item.name});
        }
        value.emplace("parent", item.parent ? referenceValue("object", item.parent->value)
                                            : json::Value{nullptr});
        if (item.sourceTemplate) {
            const auto templatePosition = templatesById.find(item.sourceTemplate->value);
            if (templatePosition == templatesById.end()) {
                return core::unexpected(
                    core::Error{"chart.writer.fidelity_unknown",
                                "A template instance refers to a missing template"}
                        .withContext("path", appendSegment(appendSegment("$/objects",
                                                                         selector(item.id.value)),
                                                           "template")));
            }
            Object templateReference;
            templateReference.emplace("domain", json::Value{"template"});
            templateReference.emplace("id", json::Value{item.sourceTemplate->value});
            value.emplace("template", json::Value{std::move(templateReference)});
            value.emplace("overrides", json::Value{componentPatchArray(
                                           templatePosition->second->prototype, item.components)});
        } else {
            value.emplace("components", componentsValue(item.components));
        }
        result.emplace_back(json::Value{std::move(value)});
    }
    return result;
}

[[nodiscard]] auto behaviorRepresentable(const ChartBehavior& behavior) noexcept -> bool {
    return !behavior.events.empty() || !behavior.stepEvents.empty();
}

[[nodiscard]] auto encodeBehaviors(const std::vector<ChartBehavior>& behaviors,
                                   std::vector<ChartWriteLoss>& losses) -> Array {
    Array result;
    result.reserve(behaviors.size());
    for (const auto& behavior : behaviors) {
        const auto objectPath = appendSegment("$/behaviors", selector(behavior.id.value));
        if (!behaviorRepresentable(behavior)) {
            // The v3 wire has no representation for a keyframe-track behavior or an empty
            // behavior.event, and the target Reader rejects both. Drop the whole item and locate
            // the loss at the owning array.
            addLoss(losses, "$/behaviors", selector(behavior.id.value),
                    ChartWriteLossKind::TargetUnrepresentable,
                    std::string{lossDetailFieldNotInTarget});
            continue;
        }
        if (!behavior.tracks.items.empty()) {
            addLoss(losses, objectPath, "tracks", ChartWriteLossKind::TargetUnrepresentable,
                    std::string{lossDetailFieldNotInTarget});
        }
        Object value;
        Array events;
        events.reserve(behavior.events.size());
        for (const auto& event : behavior.events) {
            events.emplace_back(behaviorEventValue(event));
        }
        value.emplace("events", json::Value{std::move(events)});
        value.emplace("id", json::Value{behavior.id.value});
        Array stepEvents;
        stepEvents.reserve(behavior.stepEvents.size());
        for (const auto& event : behavior.stepEvents) {
            stepEvents.emplace_back(behaviorStepEventValue(event));
        }
        value.emplace("stepEvents", json::Value{std::move(stepEvents)});
        value.emplace("type", json::Value{behavior.type});
        value.emplace("version", json::Value{std::uint64_t{behavior.version}});
        result.emplace_back(json::Value{std::move(value)});
    }
    return result;
}

[[nodiscard]] auto chartDocumentValue(const ChartDocument& document) -> core::Result<EncodedChart> {
    EncodedChart result;
    Object root;

    if (document.audio) {
        root.emplace("audio", chartAudioValue(*document.audio));
    }

    root.emplace("behaviors", json::Value{encodeBehaviors(document.behaviors, result.losses)});

    root.emplace("camera", cameraValue(document.camera, result.losses));
    root.emplace("chartId", json::Value{document.chartId.value});

    auto extensions = opaqueValue(document.extensions);
    auto metadata = opaqueValue(document.metadata.data);
    if (!extensions || !metadata) {
        return core::unexpected(
            core::Error{"chart.writer.opaque_json_invalid",
                        "Chart metadata or extensions could not be serialized"});
    }
    root.emplace("extensions", std::move(*extensions));
    root.emplace("format", json::Value{"cuexis.chart"});
    root.emplace("metadata", std::move(*metadata));

    auto objects = encodeObjects(document.objects, document.templates);
    if (!objects) {
        return core::unexpected(std::move(objects.error()));
    }
    root.emplace("objects", json::Value{std::move(*objects)});
    root.emplace("requiredExtensions", json::Value{Array{}});
    auto templates = encodeTemplates(document.templates);
    if (!templates) {
        return core::unexpected(std::move(templates.error()));
    }
    root.emplace("templates", json::Value{std::move(*templates)});
    root.emplace("timing", timingValue(document.timing));
    root.emplace("version", json::Value{std::uint64_t{3}});

    result.value = json::Value{std::move(root)};
    return result;
}

// ---------------------------------------------------------------------------------------------
// Typed fidelity comparison after the target Reader re-reads the emitted bytes.
// ---------------------------------------------------------------------------------------------

void reportOmitted(std::vector<ChartWriteLoss>& losses, std::string objectOrPath,
                   const std::string& field) {
    addLoss(losses, std::move(objectOrPath), field, ChartWriteLossKind::WriterNotFaithful,
            std::string{lossDetailFieldOmitted});
}

void reportChanged(std::vector<ChartWriteLoss>& losses, std::string objectOrPath,
                   const std::string& field) {
    addLoss(losses, std::move(objectOrPath), field, ChartWriteLossKind::WriterNotFaithful,
            std::string{lossDetailValueChanged});
}

template <typename Value>
void compareScalar(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                   const std::string& field, const Value& source, const Value& output) {
    if (!(source == output)) {
        reportChanged(losses, objectOrPath, field);
    }
}

template <typename Value>
void compareOptional(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                     const std::string& field, const std::optional<Value>& source,
                     const std::optional<Value>& output) {
    if (source.has_value() != output.has_value()) {
        if (source.has_value()) {
            reportOmitted(losses, objectOrPath, field);
        } else {
            reportChanged(losses, objectOrPath, field);
        }
        return;
    }
    if (source.has_value() && !(*source == *output)) {
        reportChanged(losses, objectOrPath, field);
    }
}

void compareVec3(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                 const std::string& field, const core::Vec3& source, const core::Vec3& output) {
    compareScalar(losses, objectOrPath, field, source, output);
}

void compareQuat(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                 const std::string& field, const core::Quat& source, const core::Quat& output) {
    if (!(source == output)) {
        reportChanged(losses, objectOrPath, field);
    }
}

[[nodiscard]] auto sameJsonValue(const json::Value& left, const json::Value& right) -> bool {
    if (left.type() == right.type()) {
        return left == right;
    }
    const auto asNumber = [](const json::Value& value) -> std::optional<double> {
        if (const auto* signedValue = value.signedInteger()) {
            return static_cast<double>(*signedValue);
        }
        if (const auto* unsignedValue = value.unsignedInteger()) {
            return static_cast<double>(*unsignedValue);
        }
        if (const auto* number = value.number()) {
            return *number;
        }
        return std::nullopt;
    };
    const auto leftNumber = asNumber(left);
    const auto rightNumber = asNumber(right);
    if (leftNumber && rightNumber) {
        return *leftNumber == *rightNumber;
    }
    return false;
}

[[nodiscard]] auto sameJsonTree(const json::Value& left, const json::Value& right) -> bool {
    if (const auto* leftArray = left.array()) {
        const auto* rightArray = right.array();
        if (rightArray == nullptr || leftArray->size() != rightArray->size()) {
            return false;
        }
        for (std::size_t index = 0; index < leftArray->size(); ++index) {
            if (!sameJsonTree((*leftArray)[index], (*rightArray)[index])) {
                return false;
            }
        }
        return true;
    }
    if (const auto* leftObject = left.object()) {
        const auto* rightObject = right.object();
        if (rightObject == nullptr || leftObject->size() != rightObject->size()) {
            return false;
        }
        for (const auto& [key, child] : *leftObject) {
            const auto position = rightObject->find(key);
            if (position == rightObject->end() || !sameJsonTree(child, position->second)) {
                return false;
            }
        }
        return true;
    }
    return sameJsonValue(left, right);
}

void diffOpaque(std::vector<ChartWriteLoss>& losses, std::string_view parentPath,
                const std::string& field, const json::Value& source, const json::Value& output) {
    if (sameJsonTree(source, output)) {
        return;
    }
    const auto* sourceObject = source.object();
    const auto* outputObject = output.object();
    if (sourceObject != nullptr && outputObject != nullptr) {
        const auto childPath = appendSegment(parentPath, field);
        for (const auto& [key, child] : *sourceObject) {
            const auto position = outputObject->find(key);
            if (position == outputObject->end()) {
                reportOmitted(losses, childPath, key);
            } else {
                diffOpaque(losses, childPath, key, child, position->second);
            }
        }
        for (const auto& [key, ignored] : *outputObject) {
            static_cast<void>(ignored);
            if (!sourceObject->contains(key)) {
                reportChanged(losses, childPath, key);
            }
        }
        return;
    }
    reportChanged(losses, std::string{parentPath}, field);
}

void compareOpaqueField(std::vector<ChartWriteLoss>& losses, std::string_view parentPath,
                        const std::string& field, const OpaqueJson& source,
                        const OpaqueJson& output) {
    auto sourceValue = opaqueValue(source);
    auto outputValue = opaqueValue(output);
    if (!sourceValue || !outputValue) {
        reportChanged(losses, std::string{parentPath}, field);
        return;
    }
    diffOpaque(losses, parentPath, field, *sourceValue, *outputValue);
}

void compareComponents(std::vector<ChartWriteLoss>& losses, const std::string& componentsPath,
                       const ObjectComponents& source, const ObjectComponents& output) {
    const auto compareComponentPresence = [&](std::string_view component, bool inSource,
                                              bool inOutput) {
        const std::string name{component};
        if (inSource && !inOutput) {
            reportOmitted(losses, componentsPath, name);
        } else if (!inSource && inOutput) {
            reportChanged(losses, componentsPath, name);
        }
    };

    compareComponentPresence("cuexis.transform", source.transform.has_value(),
                             output.transform.has_value());
    if (source.transform && output.transform) {
        const auto path = appendSegment(componentsPath, "cuexis.transform");
        compareVec3(losses, path, "position", source.transform->position,
                    output.transform->position);
        compareQuat(losses, path, "rotation", source.transform->rotation,
                    output.transform->rotation);
        compareVec3(losses, path, "scale", source.transform->scale, output.transform->scale);
    }

    compareComponentPresence("cuexis.renderable", source.renderable.has_value(),
                             output.renderable.has_value());
    if (source.renderable && output.renderable) {
        const auto path = appendSegment(componentsPath, "cuexis.renderable");
        compareScalar(losses, path, "mesh", source.renderable->mesh, output.renderable->mesh);
        compareScalar(losses, path, "material", source.renderable->material,
                      output.renderable->material);
    }

    compareComponentPresence("cuexis.behavior", source.behavior.has_value(),
                             output.behavior.has_value());
    if (source.behavior && output.behavior) {
        const auto path = appendSegment(componentsPath, "cuexis.behavior");
        compareScalar(losses, path, "behavior", source.behavior->behavior,
                      output.behavior->behavior);
    }

    compareComponentPresence("cuexis.note", source.note.has_value(), output.note.has_value());
    if (source.note && output.note) {
        const auto path = appendSegment(componentsPath, "cuexis.note");
        compareOptional(losses, path, "beat", source.note->beat, output.note->beat);
    }

    compareComponentPresence("cuexis.element", source.element, output.element);

    compareComponentPresence("cuexis.camera", source.camera.has_value(), output.camera.has_value());
    if (source.camera && output.camera) {
        const auto path = appendSegment(componentsPath, "cuexis.camera");
        compareScalar(losses, path, "type", source.camera->type, output.camera->type);
        compareScalar(losses, path, "fovY", source.camera->fovY, output.camera->fovY);
        compareScalar(losses, path, "near", source.camera->nearPlane, output.camera->nearPlane);
        compareScalar(losses, path, "far", source.camera->farPlane, output.camera->farPlane);
    }
}

void compareCamera(std::vector<ChartWriteLoss>& losses, const CameraData& source,
                   const CameraData& output) {
    compareScalar(losses, "$/camera", "type", source.type, output.type);
    compareScalar(losses, "$/camera", "fovY", source.fovY, output.fovY);
    compareScalar(losses, "$/camera", "near", source.nearPlane, output.nearPlane);
    compareScalar(losses, "$/camera", "far", source.farPlane, output.farPlane);
    compareScalar(losses, "$/camera", "pitch", source.pitch, output.pitch);
    compareScalar(losses, "$/camera", "yaw", source.yaw, output.yaw);
    compareScalar(losses, "$/camera", "roll", source.roll, output.roll);

    if (source.defaultTransform.has_value() != output.defaultTransform.has_value()) {
        if (source.defaultTransform.has_value()) {
            reportOmitted(losses, "$/camera", "defaultTransform");
        } else {
            reportChanged(losses, "$/camera", "defaultTransform");
        }
        return;
    }
    if (!source.defaultTransform) {
        return;
    }
    compareVec3(losses, "$/camera/defaultTransform", "position", source.defaultTransform->position,
                output.defaultTransform->position);
    // A non-default rotation or scale is already reported as target-unrepresentable by the
    // encoder; the target wire has no place for it and the re-read value is the default.
    const core::Quat identity{0.0F, 0.0F, 0.0F, 1.0F};
    const core::Vec3 unitScale{1.0F, 1.0F, 1.0F};
    if (source.defaultTransform->rotation == identity) {
        compareQuat(losses, "$/camera/defaultTransform", "rotation",
                    source.defaultTransform->rotation, output.defaultTransform->rotation);
    }
    if (source.defaultTransform->scale == unitScale) {
        compareVec3(losses, "$/camera/defaultTransform", "scale", source.defaultTransform->scale,
                    output.defaultTransform->scale);
    }
}

void compareTempoEvents(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                        const std::vector<TempoEvent>& source,
                        const std::vector<TempoEvent>& output) {
    auto sortedSource = source;
    auto sortedOutput = output;
    const auto beatLess = [](const TempoEvent& left, const TempoEvent& right) {
        return left.startBeat < right.startBeat;
    };
    std::ranges::stable_sort(sortedSource, beatLess);
    std::ranges::stable_sort(sortedOutput, beatLess);
    if (sortedSource.size() != sortedOutput.size()) {
        if (sortedOutput.size() < sortedSource.size()) {
            reportOmitted(losses, objectOrPath, "tempoEvents");
        } else {
            reportChanged(losses, objectOrPath, "tempoEvents");
        }
    }
    const auto count = std::min(sortedSource.size(), sortedOutput.size());
    for (std::size_t index = 0; index < count; ++index) {
        const auto itemPath = objectOrPath + "/tempoEvents/" + std::to_string(index);
        const auto& left = sortedSource[index];
        const auto& right = sortedOutput[index];
        compareScalar(losses, itemPath, "startBeat", left.startBeat, right.startBeat);
        compareScalar(losses, itemPath, "durationBeats", left.durationBeats, right.durationBeats);
        compareScalar(losses, itemPath, "startBpm", left.startBpm, right.startBpm);
        compareScalar(losses, itemPath, "endBpm", left.endBpm, right.endBpm);
        compareScalar(losses, itemPath, "startSlope", left.startSlope, right.startSlope);
        compareScalar(losses, itemPath, "endSlope", left.endSlope, right.endSlope);
    }
}

void compareStops(std::vector<ChartWriteLoss>& losses, const std::string& objectOrPath,
                  const std::vector<TimingStop>& source, const std::vector<TimingStop>& output) {
    auto sortedSource = source;
    auto sortedOutput = output;
    const auto beatLess = [](const TimingStop& left, const TimingStop& right) {
        return left.beat < right.beat;
    };
    std::ranges::stable_sort(sortedSource, beatLess);
    std::ranges::stable_sort(sortedOutput, beatLess);
    if (sortedSource.size() != sortedOutput.size()) {
        if (sortedOutput.size() < sortedSource.size()) {
            reportOmitted(losses, objectOrPath, "stops");
        } else {
            reportChanged(losses, objectOrPath, "stops");
        }
    }
    const auto count = std::min(sortedSource.size(), sortedOutput.size());
    for (std::size_t index = 0; index < count; ++index) {
        const auto itemPath = objectOrPath + "/stops/" + std::to_string(index);
        compareScalar(losses, itemPath, "beat", sortedSource[index].beat, sortedOutput[index].beat);
        compareScalar(losses, itemPath, "durationMs", sortedSource[index].durationMs,
                      sortedOutput[index].durationMs);
    }
}

// Behavior arrays are emitted in the canonical (property, tie-break serialization) order; the typed
// input may keep a different authoring order. Sort both sides with the same canonical key before
// comparing so an internal normalization is not misreported as data loss.
[[nodiscard]] auto sortedEventOrder(std::size_t size, const std::vector<std::string>& keys)
    -> std::vector<std::size_t> {
    std::vector<std::size_t> order;
    order.reserve(size);
    for (std::size_t index = 0; index < size; ++index) {
        order.push_back(index);
    }
    std::ranges::sort(order, [&keys](std::size_t left, std::size_t right) {
        if (keys[left] != keys[right]) {
            return keys[left] < keys[right];
        }
        return left < right;
    });
    return order;
}

[[nodiscard]] auto behaviorEventCanonicalKey(const BehaviorEvent& event) -> std::string {
    std::string key{behaviorPropertyName(event.property)};
    auto serialized = json::serialize(behaviorEventValue(event));
    if (serialized) {
        key += *serialized;
    }
    return key;
}

[[nodiscard]] auto behaviorStepEventCanonicalKey(const BehaviorStepEvent& event) -> std::string {
    std::string key{behaviorStepPropertyName(event.property)};
    auto serialized = json::serialize(behaviorStepEventValue(event));
    if (serialized) {
        key += *serialized;
    }
    return key;
}

void compareBehaviorEvents(std::vector<ChartWriteLoss>& losses, const std::string& behaviorPath,
                           const std::vector<BehaviorEvent>& source,
                           const std::vector<BehaviorEvent>& output) {
    const auto eventsPath = behaviorPath + "/events";
    if (source.size() != output.size()) {
        if (output.size() < source.size()) {
            reportOmitted(losses, behaviorPath, "events");
        } else {
            reportChanged(losses, behaviorPath, "events");
        }
    }
    std::vector<std::string> sourceKeys;
    sourceKeys.reserve(source.size());
    for (const auto& event : source) {
        sourceKeys.push_back(behaviorEventCanonicalKey(event));
    }
    std::vector<std::string> outputKeys;
    outputKeys.reserve(output.size());
    for (const auto& event : output) {
        outputKeys.push_back(behaviorEventCanonicalKey(event));
    }
    const auto sourceOrder = sortedEventOrder(source.size(), sourceKeys);
    const auto outputOrder = sortedEventOrder(output.size(), outputKeys);
    const auto count = std::min(source.size(), output.size());
    for (std::size_t position = 0; position < count; ++position) {
        const auto sourceIndex = sourceOrder[position];
        const auto outputIndex = outputOrder[position];
        const auto itemPath = eventsPath + "/" + std::to_string(sourceIndex);
        const auto& left = source[sourceIndex];
        const auto& right = output[outputIndex];
        compareScalar(losses, itemPath, "property", static_cast<std::uint8_t>(left.property),
                      static_cast<std::uint8_t>(right.property));
        compareScalar(losses, itemPath, "startBeat", left.startBeat, right.startBeat);
        compareScalar(losses, itemPath, "durationBeats", left.durationBeats, right.durationBeats);
        compareScalar(losses, itemPath, "startValue", left.startValue, right.startValue);
        compareScalar(losses, itemPath, "endValue", left.endValue, right.endValue);
        compareScalar(losses, itemPath, "startSlope", left.startSlope, right.startSlope);
        compareScalar(losses, itemPath, "endSlope", left.endSlope, right.endSlope);
        compareOptional(losses, itemPath, "groupId", left.groupId, right.groupId);
    }
}

void compareBehaviorStepEvents(std::vector<ChartWriteLoss>& losses, const std::string& behaviorPath,
                               const std::vector<BehaviorStepEvent>& source,
                               const std::vector<BehaviorStepEvent>& output) {
    const auto eventsPath = behaviorPath + "/stepEvents";
    if (source.size() != output.size()) {
        if (output.size() < source.size()) {
            reportOmitted(losses, behaviorPath, "stepEvents");
        } else {
            reportChanged(losses, behaviorPath, "stepEvents");
        }
    }
    std::vector<std::string> sourceKeys;
    sourceKeys.reserve(source.size());
    for (const auto& event : source) {
        sourceKeys.push_back(behaviorStepEventCanonicalKey(event));
    }
    std::vector<std::string> outputKeys;
    outputKeys.reserve(output.size());
    for (const auto& event : output) {
        outputKeys.push_back(behaviorStepEventCanonicalKey(event));
    }
    const auto sourceOrder = sortedEventOrder(source.size(), sourceKeys);
    const auto outputOrder = sortedEventOrder(output.size(), outputKeys);
    const auto count = std::min(source.size(), output.size());
    for (std::size_t position = 0; position < count; ++position) {
        const auto sourceIndex = sourceOrder[position];
        const auto outputIndex = outputOrder[position];
        const auto itemPath = eventsPath + "/" + std::to_string(sourceIndex);
        const auto& left = source[sourceIndex];
        const auto& right = output[outputIndex];
        compareScalar(losses, itemPath, "property", static_cast<std::uint8_t>(left.property),
                      static_cast<std::uint8_t>(right.property));
        compareScalar(losses, itemPath, "beat", left.beat, right.beat);
        compareScalar(losses, itemPath, "value", left.value, right.value);
        compareOptional(losses, itemPath, "groupId", left.groupId, right.groupId);
    }
}

void compareTemplates(std::vector<ChartWriteLoss>& losses, const std::vector<ChartTemplate>& source,
                      const std::vector<ChartTemplate>& output) {
    std::map<std::string, const ChartTemplate*> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id.value, &item);
    }
    for (const auto& item : source) {
        const auto position = outputById.find(item.id.value);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/templates", selector(item.id.value));
            continue;
        }
        const auto path = appendSegment("$/templates", selector(item.id.value));
        compareOptional(losses, path, "name", item.name, position->second->name);
        compareOptional(losses, path, "extends", item.extends, position->second->extends);
        compareComponents(losses, path + "/prototype/components", item.prototype,
                          position->second->prototype);
        compareOpaqueField(losses, path, "extensions", item.extensions,
                           position->second->extensions);
    }
}

void compareObjects(std::vector<ChartWriteLoss>& losses, const std::vector<ChartObject>& source,
                    const std::vector<ChartObject>& output) {
    std::map<std::string, const ChartObject*> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id.value, &item);
    }
    for (const auto& item : source) {
        const auto position = outputById.find(item.id.value);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/objects", selector(item.id.value));
            continue;
        }
        const auto path = appendSegment("$/objects", selector(item.id.value));
        compareOptional(losses, path, "name", item.name, position->second->name);
        compareOptional(losses, path, "parent", item.parent, position->second->parent);
        compareOpaqueField(losses, path, "extensions", item.extensions,
                           position->second->extensions);
        const bool sourceIsInstance = item.sourceTemplate.has_value();
        const bool outputIsInstance = position->second->sourceTemplate.has_value();
        if (sourceIsInstance != outputIsInstance) {
            if (sourceIsInstance) {
                reportOmitted(losses, path, "template");
            } else {
                reportChanged(losses, path, "template");
            }
            continue;
        }
        if (sourceIsInstance) {
            compareScalar(losses, path, "template", *item.sourceTemplate,
                          *position->second->sourceTemplate);
            compareComponents(losses, path + "/overrides", item.components,
                              position->second->components);
        } else {
            compareComponents(losses, path + "/components", item.components,
                              position->second->components);
        }
    }
}

void compareBehaviors(std::vector<ChartWriteLoss>& losses, const std::vector<ChartBehavior>& source,
                      const std::vector<ChartBehavior>& output) {
    std::map<std::string, const ChartBehavior*> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id.value, &item);
    }
    for (const auto& item : source) {
        if (!behaviorRepresentable(item)) {
            // The encoder already reported the whole-item loss.
            continue;
        }
        const auto position = outputById.find(item.id.value);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/behaviors", selector(item.id.value));
            continue;
        }
        const auto path = appendSegment("$/behaviors", selector(item.id.value));
        compareScalar(losses, path, "type", item.type, position->second->type);
        compareScalar(losses, path, "version", item.version, position->second->version);
        if (!item.tracks.items.empty()) {
            // Already reported as target-unrepresentable by the encoder.
        }
        compareBehaviorEvents(losses, path, item.events, position->second->events);
        compareBehaviorStepEvents(losses, path, item.stepEvents, position->second->stepEvents);
    }
}

void compareChartDocuments(const ChartDocument& source, const ChartDocument& output,
                           std::vector<ChartWriteLoss>& losses) {
    compareScalar(losses, "$", "version", source.version, output.version);
    compareScalar(losses, "$", "chartId", source.chartId.value, output.chartId.value);
    compareOpaqueField(losses, "$", "metadata", source.metadata.data, output.metadata.data);
    compareOpaqueField(losses, "$", "extensions", source.extensions, output.extensions);
    compareTemplates(losses, source.templates, output.templates);
    compareBehaviors(losses, source.behaviors, output.behaviors);
    compareObjects(losses, source.objects, output.objects);
    compareCamera(losses, source.camera, output.camera);

    if (source.audio.has_value() != output.audio.has_value()) {
        if (source.audio.has_value()) {
            reportOmitted(losses, "$", "audio");
        } else {
            reportChanged(losses, "$", "audio");
        }
    } else if (source.audio) {
        compareScalar(losses, "$/audio", "version", source.audio->version, output.audio->version);
        compareScalar(losses, "$/audio", "mainMusic", source.audio->mainMusic,
                      output.audio->mainMusic);
    }

    compareScalar(losses, "$/timing", "offsetMs", source.timing.offsetMs, output.timing.offsetMs);
    compareScalar(losses, "$/timing", "defaultBpm", source.timing.defaultBpm,
                  output.timing.defaultBpm);
    compareTempoEvents(losses, "$/timing", source.timing.tempoEvents, output.timing.tempoEvents);
    compareStops(losses, "$/timing", source.timing.stops, output.timing.stops);
}

void sortAndDeduplicateLosses(std::vector<ChartWriteLoss>& losses) {
    std::ranges::stable_sort(losses, [](const ChartWriteLoss& left, const ChartWriteLoss& right) {
        const auto leftLocator = lossLocator(left);
        const auto rightLocator = lossLocator(right);
        if (leftLocator != rightLocator) {
            return leftLocator < rightLocator;
        }
        if (left.kind != right.kind) {
            return static_cast<std::uint8_t>(left.kind) < static_cast<std::uint8_t>(right.kind);
        }
        return left.detail < right.detail;
    });
    losses.erase(std::unique(losses.begin(), losses.end(),
                             [](const ChartWriteLoss& left, const ChartWriteLoss& right) {
                                 return left.kind == right.kind && left.detail == right.detail &&
                                        lossLocator(left) == lossLocator(right);
                             }),
                 losses.end());
}

[[nodiscard]] auto targetUnsupportedError(const ChartDocument& document,
                                          std::uint32_t targetVersion) -> core::Error {
    return core::Error{"chart.writer.target_unsupported",
                       "ChartWriter only writes a v3 document to target version 3"}
        .withContext("source_version", std::to_string(document.version))
        .withContext("target_version", std::to_string(targetVersion));
}

[[nodiscard]] auto limitExceededError(std::string limitName, std::size_t maxValue,
                                      std::size_t actualValue) -> core::Error {
    return core::Error{"chart.writer.limit_exceeded", "Writer budget was exceeded"}
        .withContext("limit", std::move(limitName))
        .withContext("max", std::to_string(maxValue))
        .withContext("actual", std::to_string(actualValue));
}

void runCheckpoint(const detail::WriterTestHooks* hooks, detail::WriterCheckpoint checkpoint) {
    if (hooks != nullptr && hooks->checkpoint != nullptr) {
        hooks->checkpoint(hooks->context, checkpoint);
    }
}

[[nodiscard]] auto writeCheckedV3(const ChartDocument& document, std::uint32_t targetVersion,
                                  const ChartLimits& limits, const detail::WriterTestHooks* hooks)
    -> core::Result<ChartWriteResult> {
    if (document.version != 3 || targetVersion != 3) {
        return core::unexpected(targetUnsupportedError(document, targetVersion));
    }
    try {
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeEncode);
        auto encoded = chartDocumentValue(document);
        if (!encoded) {
            return core::unexpected(std::move(encoded.error()));
        }
        if (hooks != nullptr && hooks->afterEncode != nullptr) {
            hooks->afterEncode(hooks->context, encoded->value);
        }
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeSerialize);
        auto text = serializeCanonical(std::move(encoded->value));
        if (!text) {
            return core::unexpected(std::move(text.error()));
        }
        if (text->size() > limits.maxInputBytes) {
            return core::unexpected(
                limitExceededError("maxInputBytes", limits.maxInputBytes, text->size()));
        }
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeCompare);
        auto loaded = ChartLoader::load(*text, limits);
        if (!loaded.hasValue()) {
            core::Error error{"chart.writer.output_invalid",
                              "Writer output is not readable by the target Chart Reader"};
            const auto& items = loaded.diagnostics.items();
            const auto firstError =
                std::ranges::find_if(items, [](const core::Diagnostic& diagnostic) {
                    return diagnostic.severity() == core::DiagnosticSeverity::Error;
                });
            if (firstError != items.end()) {
                error.withContext("reader_code", std::string{firstError->code()});
                error.withContext("path", std::string{firstError->fieldPath()});
            }
            return core::unexpected(std::move(error));
        }

        auto losses = std::move(encoded->losses);
        compareChartDocuments(document, *loaded.document, losses);
        if (losses.size() > limits.maxDiagnostics) {
            return core::unexpected(
                limitExceededError("maxDiagnostics", limits.maxDiagnostics, losses.size()));
        }
        sortAndDeduplicateLosses(losses);
        return ChartWriteResult{targetVersion, std::move(*text), std::move(losses)};
    } catch (const std::bad_alloc&) {
        return core::unexpected(
            core::Error{"chart.writer.allocation_failed", "Writer could not allocate its output"});
    } catch (const std::length_error&) {
        return core::unexpected(limitExceededError("length_error", 0, 0));
    } catch (const std::exception& exception) {
        return core::unexpected(core::Error{"chart.writer.unexpected_failure",
                                            "Writer failed with an unexpected exception"}
                                    .withContext("exception", exception.what()));
    } catch (...) {
        return core::unexpected(core::Error{"chart.writer.unexpected_failure",
                                            "Writer failed with an unexpected exception"});
    }
}

// ---------------------------------------------------------------------------------------------
// Checked v4 write: edits the retained v4 source DOM from typed values, then re-reads it.
// ---------------------------------------------------------------------------------------------

struct EncodedV4Chart final {
    json::Value value;
    std::vector<ChartWriteLoss> losses;
};

[[nodiscard]] auto v4SourceInvalidError(std::string message) -> core::Error {
    return core::Error{"chart.writer.source_invalid", std::move(message)};
}

[[nodiscard]] auto v4FidelityUnknownError(std::string message, std::string path) -> core::Error {
    return core::Error{"chart.writer.fidelity_unknown", std::move(message)}.withContext(
        "path", std::move(path));
}

[[nodiscard]] auto v4TargetUnsupportedError(const ChartV4SourceDocument& document,
                                            std::uint32_t targetVersion) -> core::Error {
    return core::Error{"chart.writer.target_unsupported",
                       "Chart v4 Writer only accepts a v4 source and a v4 target"}
        .withContext("source_version", std::to_string(document.legacyProjection.version))
        .withContext("target_version", std::to_string(targetVersion));
}

[[nodiscard]] auto splitDomPath(std::string_view path) -> std::vector<std::string> {
    std::vector<std::string> segments;
    if (path.size() < 2 || path.front() != '$' || path[1] != '/') {
        return segments;
    }
    std::string current;
    for (std::size_t index = 2; index <= path.size(); ++index) {
        if (index == path.size() || path[index] == '/') {
            segments.push_back(std::move(current));
            current.clear();
            continue;
        }
        if (path[index] == '~' && index + 1 < path.size()) {
            const char next = path[index + 1];
            if (next == '0') {
                current.push_back('~');
                ++index;
                continue;
            }
            if (next == '1') {
                current.push_back('/');
                ++index;
                continue;
            }
        }
        current.push_back(path[index]);
    }
    return segments;
}

[[nodiscard]] auto domArrayIndex(std::string_view segment) -> std::optional<std::size_t> {
    if (segment.empty()) {
        return std::nullopt;
    }
    std::size_t value = 0;
    for (const char character : segment) {
        if (character < '0' || character > '9') {
            return std::nullopt;
        }
        value = (value * 10U) + static_cast<std::size_t>(character - '0');
    }
    return value;
}

[[nodiscard]] auto domLookup(json::Value& root, const std::vector<std::string>& segments)
    -> json::Value* {
    json::Value* current = &root;
    for (const auto& segment : segments) {
        if (auto* object = current->object(); object != nullptr) {
            const auto position = object->find(segment);
            if (position == object->end()) {
                return nullptr;
            }
            current = &position->second;
            continue;
        }
        auto* array = current->array();
        if (array == nullptr) {
            return nullptr;
        }
        const auto index = domArrayIndex(segment);
        if (!index || *index >= array->size()) {
            return nullptr;
        }
        current = &(*array)[*index];
    }
    return current;
}

[[nodiscard]] auto domLookup(json::Value& root, std::string_view path) -> json::Value* {
    return domLookup(root, splitDomPath(path));
}

[[nodiscard]] auto domParent(json::Value& root, const std::vector<std::string>& segments)
    -> json::Value* {
    if (segments.empty()) {
        return nullptr;
    }
    const std::vector<std::string> parent{segments.begin(), segments.end() - 1};
    return domLookup(root, parent);
}

[[nodiscard]] auto domErase(json::Value& root, std::string_view path) -> bool {
    const auto segments = splitDomPath(path);
    auto* parent = domParent(root, segments);
    if (parent == nullptr) {
        return false;
    }
    const auto& last = segments.back();
    if (auto* object = parent->object(); object != nullptr) {
        const auto position = object->find(last);
        if (position == object->end()) {
            return false;
        }
        object->erase(position);
        return true;
    }
    auto* array = parent->array();
    if (array == nullptr) {
        return false;
    }
    const auto index = domArrayIndex(last);
    if (!index || *index >= array->size()) {
        return false;
    }
    array->erase(array->begin() + static_cast<std::ptrdiff_t>(*index));
    return true;
}

[[nodiscard]] auto findOwnerIndex(json::Value& root, std::string_view arrayName,
                                  std::string_view id) -> std::optional<std::size_t> {
    auto* ownersValue = root.find(arrayName);
    auto* owners = ownersValue != nullptr ? ownersValue->array() : nullptr;
    if (owners == nullptr) {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < owners->size(); ++index) {
        const auto* idValue = (*owners)[index].find("id");
        const auto* value = idValue != nullptr ? idValue->string() : nullptr;
        if (value != nullptr && *value == id) {
            return index;
        }
    }
    return std::nullopt;
}

[[nodiscard]] auto ownerArrayName(AnimatorOwnerKind ownerKind) -> std::string_view {
    return ownerKind == AnimatorOwnerKind::Template ? "templates" : "objects";
}

[[nodiscard]] auto ownerPatchField(AnimatorOwnerKind ownerKind) -> std::string_view {
    return ownerKind == AnimatorOwnerKind::Template ? "patch" : "overrides";
}

[[nodiscard]] auto ownerLocator(AnimatorOwnerKind ownerKind, std::string_view ownerId)
    -> std::string {
    return appendSegment("$/" + std::string{ownerArrayName(ownerKind)}, selector(ownerId));
}

[[nodiscard]] auto parameterReferenceValue(std::string id) -> json::Value {
    Object reference;
    reference.emplace("domain", json::Value{"chart-parameter"});
    reference.emplace("id", json::Value{std::move(id)});
    Object wrapper;
    wrapper.emplace("parameter", json::Value{std::move(reference)});
    return json::Value{std::move(wrapper)};
}

[[nodiscard]] auto v4WeightValue(const WeightSource& weight) -> json::Value {
    if (const auto* number = std::get_if<double>(&weight); number != nullptr) {
        return json::Value{*number};
    }
    return parameterReferenceValue(std::get<ParameterReference>(weight).id);
}

[[nodiscard]] auto v4RationalSourceValue(const RationalSource& source) -> json::Value {
    if (const auto* beat = std::get_if<RationalBeat>(&source); beat != nullptr) {
        return beatValue(*beat);
    }
    return parameterReferenceValue(std::get<ParameterReference>(source).id);
}

[[nodiscard]] auto v4ParameterDataValue(const ChartParameterValue& value) -> json::Value {
    if (const auto* number = std::get_if<double>(&value); number != nullptr) {
        return json::Value{*number};
    }
    return beatValue(std::get<RationalBeat>(value));
}

[[nodiscard]] auto v4PropertyMaskValue(const PropertyMask& mask) -> json::Value {
    Object result;
    Array prefixes;
    prefixes.reserve(mask.prefixes.size());
    for (const auto& prefix : mask.prefixes) {
        prefixes.emplace_back(json::Value{prefix});
    }
    result.emplace("prefixes", json::Value{std::move(prefixes)});
    Array properties;
    properties.reserve(mask.properties.size());
    for (const auto& property : mask.properties) {
        properties.emplace_back(json::Value{property});
    }
    result.emplace("properties", json::Value{std::move(properties)});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto v4IterationsValue(const AnimationIterations& iterations) -> json::Value {
    if (iterations.infinite) {
        return json::Value{"infinite"};
    }
    return json::Value{std::uint64_t{iterations.count}};
}

[[nodiscard]] auto v4AnimatorComponentValue(const AnimatorComponent& component) -> json::Value {
    Object result;
    Array bindings;
    bindings.reserve(component.templateBindings.size());
    for (const auto& binding : component.templateBindings) {
        Object value;
        value.emplace("bindingId", json::Value{binding.bindingId});
        value.emplace("durationScale", v4RationalSourceValue(binding.durationScale));
        value.emplace("priority", json::Value{binding.priority});
        value.emplace("startBeat", beatValue(binding.startBeat));
        value.emplace("template", referenceValue("animation-template", binding.templateId));
        value.emplace("weight", v4WeightValue(binding.weight));
        bindings.emplace_back(json::Value{std::move(value)});
    }
    result.emplace("templateBindings", json::Value{std::move(bindings)});

    Array layers;
    layers.reserve(component.layers.size());
    for (const auto& layer : component.layers) {
        Object layerValue;
        Array groups;
        groups.reserve(layer.blendGroups.size());
        for (const auto& group : layer.blendGroups) {
            Object groupValue;
            Array instances;
            instances.reserve(group.instances.size());
            for (const auto& instance : group.instances) {
                Object instanceValue;
                instanceValue.emplace("clip", referenceValue("animation", instance.clipId));
                instanceValue.emplace(
                    "fillMode",
                    json::Value{instance.fillMode == AnimationFillMode::Hold ? "hold" : "none"});
                instanceValue.emplace("instanceId", json::Value{instance.instanceId});
                instanceValue.emplace("iterations", v4IterationsValue(instance.iterations));
                instanceValue.emplace("propertyMask", v4PropertyMaskValue(instance.propertyMask));
                instanceValue.emplace("startBeat", beatValue(instance.startBeat));
                instanceValue.emplace("weight", v4WeightValue(instance.weight));
                instances.emplace_back(json::Value{std::move(instanceValue)});
            }
            groupValue.emplace("groupId", json::Value{group.groupId});
            groupValue.emplace("instances", json::Value{std::move(instances)});
            groupValue.emplace(
                "mode",
                json::Value{group.mode == AnimationBlendMode::Additive ? "additive" : "override"});
            groupValue.emplace("weight", v4WeightValue(group.weight));
            groups.emplace_back(json::Value{std::move(groupValue)});
        }
        layerValue.emplace("blendGroups", json::Value{std::move(groups)});
        layerValue.emplace("layerId", json::Value{layer.layerId});
        layerValue.emplace("priority", json::Value{layer.priority});
        layerValue.emplace("propertyMask", v4PropertyMaskValue(layer.propertyMask));
        layerValue.emplace("weight", v4WeightValue(layer.weight));
        layers.emplace_back(json::Value{std::move(layerValue)});
    }
    result.emplace("layers", json::Value{std::move(layers)});
    result.emplace("version", json::Value{std::uint64_t{1}});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto v4ParameterDeclarationValue(const ChartParameterDeclaration& declaration)
    -> json::Value {
    Object constraints;
    const auto addConstraint = [&](std::string_view name,
                                   const std::optional<ChartParameterValue>& value) {
        if (value) {
            constraints.emplace(std::string{name}, v4ParameterDataValue(*value));
        }
    };
    addConstraint("exclusiveMaximum", declaration.constraints.exclusiveMaximum);
    addConstraint("exclusiveMinimum", declaration.constraints.exclusiveMinimum);
    addConstraint("maximum", declaration.constraints.maximum);
    addConstraint("minimum", declaration.constraints.minimum);

    Object result;
    result.emplace("constraints", json::Value{std::move(constraints)});
    if (declaration.defaultValue) {
        result.emplace("default", v4ParameterDataValue(*declaration.defaultValue));
    }
    result.emplace("id", json::Value{declaration.id});
    const auto* typeName = "number";
    if (declaration.type == ChartParameterType::Rational) {
        typeName = "rational";
    } else if (declaration.type == ChartParameterType::Weight) {
        typeName = "weight";
    }
    result.emplace("type", json::Value{typeName});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto v4ImportValue(const AnimationTemplateImport& import) -> json::Value {
    Object result;
    result.emplace("id", json::Value{import.id});
    result.emplace("source", json::Value{import.source});
    return json::Value{std::move(result)};
}

[[nodiscard]] auto v4RequiredExtensionValue(const RequiredExtension& extension) -> json::Value {
    Object result;
    result.emplace("id", json::Value{extension.id});
    result.emplace("version", json::Value{std::uint64_t{extension.version}});
    return json::Value{std::move(result)};
}

enum class TransformVectorField { Position, Rotation, Scale };

[[nodiscard]] auto transformVectorName(TransformVectorField field) -> std::string_view {
    switch (field) {
    case TransformVectorField::Position:
        return "position";
    case TransformVectorField::Rotation:
        return "rotation";
    case TransformVectorField::Scale:
        return "scale";
    }
    return "position";
}

[[nodiscard]] auto transformVectorSize(TransformVectorField field) -> std::size_t {
    return field == TransformVectorField::Rotation ? 4U : 3U;
}

[[nodiscard]] auto transformVectorAxis(const TransformData& transform, TransformVectorField field,
                                       std::size_t index) -> double {
    switch (field) {
    case TransformVectorField::Position:
        return static_cast<double>(
            index == 0 ? transform.position.x
                       : (index == 1 ? transform.position.y : transform.position.z));
    case TransformVectorField::Rotation:
        return static_cast<double>(
            index == 0 ? transform.rotation.x
                       : (index == 1 ? transform.rotation.y
                                     : (index == 2 ? transform.rotation.z : transform.rotation.w)));
    case TransformVectorField::Scale:
        return static_cast<double>(
            index == 0 ? transform.scale.x : (index == 1 ? transform.scale.y : transform.scale.z));
    }
    return 0.0;
}

[[nodiscard]] auto transformVectorChanged(const TransformData& baseline,
                                          const TransformData& edited, TransformVectorField field)
    -> bool {
    const auto size = transformVectorSize(field);
    for (std::size_t index = 0; index < size; ++index) {
        if (transformVectorAxis(baseline, field, index) !=
            transformVectorAxis(edited, field, index)) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] auto transformVectorValue(const TransformData& transform, TransformVectorField field)
    -> json::Value {
    Array values;
    const auto size = transformVectorSize(field);
    values.reserve(size);
    for (std::size_t index = 0; index < size; ++index) {
        values.emplace_back(json::Value{transformVectorAxis(transform, field, index)});
    }
    return json::Value{std::move(values)};
}

void mergeTransformVectorEdits(json::Value& container, const TransformData& baseline,
                               const TransformData& edited, TransformVectorField field) {
    auto* array = container.array();
    if (array == nullptr) {
        return;
    }
    const auto size = transformVectorSize(field);
    for (std::size_t index = 0; index < size && index < array->size(); ++index) {
        const auto baselineAxis = transformVectorAxis(baseline, field, index);
        const auto editedAxis = transformVectorAxis(edited, field, index);
        if (baselineAxis != editedAxis) {
            (*array)[index] = json::Value{editedAxis};
        }
    }
}

[[nodiscard]] auto componentPatchSegments(std::string_view path)
    -> std::optional<std::vector<std::string>> {
    constexpr std::string_view prefix{"/components/"};
    if (!path.starts_with(prefix)) {
        return std::nullopt;
    }
    std::vector<std::string> segments;
    std::string current;
    for (std::size_t index = prefix.size(); index <= path.size(); ++index) {
        if (index == path.size() || path[index] == '/') {
            if (!current.empty()) {
                segments.push_back(std::move(current));
                current.clear();
            }
            continue;
        }
        current.push_back(path[index]);
    }
    if (segments.empty()) {
        return std::nullopt;
    }
    return segments;
}

void setComponentPatchValue(json::Value& components, const std::vector<std::string>& segments,
                            const json::Value& value) {
    auto* componentsObject = components.object();
    if (componentsObject == nullptr) {
        return;
    }
    if (segments.size() == 1) {
        componentsObject->insert_or_assign(segments[0], value);
        return;
    }
    auto position = componentsObject->find(segments[0]);
    if (position == componentsObject->end()) {
        componentsObject->insert_or_assign(segments[0], json::Value{Object{}});
        position = componentsObject->find(segments[0]);
    }
    auto* componentObject = position->second.object();
    if (componentObject == nullptr) {
        return;
    }
    componentObject->insert_or_assign(segments[1], value);
}

void eraseComponentPatchValue(json::Value& components, const std::vector<std::string>& segments) {
    auto* componentsObject = components.object();
    if (componentsObject == nullptr) {
        return;
    }
    if (segments.size() == 1) {
        componentsObject->erase(segments[0]);
        return;
    }
    const auto position = componentsObject->find(segments[0]);
    if (position == componentsObject->end()) {
        return;
    }
    if (auto* componentObject = position->second.object(); componentObject != nullptr) {
        componentObject->erase(segments[1]);
    }
}

// Edits the v4 source DOM from typed values while retaining every byte of authoring data that the
// caller did not explicitly change. Cross-component references and opaque data stay untouched.
class V4SourceEditor final {
  public:
    V4SourceEditor(const ChartV4SourceDocument& source, const ChartV4SourceDocument& baseline,
                   json::Value root)
        : source_(source), baseline_(baseline), root_(std::move(root)) {}

    [[nodiscard]] auto encode() -> core::Result<EncodedV4Chart> {
        if (auto valid = validateBaselineAnimatorStatements(); !valid) {
            return core::unexpected(std::move(valid.error()));
        }
        if (auto applied = applyCoreEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        if (auto applied = applyTypedArrayEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        if (auto applied = applyOwnerStructureEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        if (auto applied = applyOwnerComponentEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        if (auto applied = applyBehaviorEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        if (auto applied = applyAnimatorEdits(); !applied) {
            return core::unexpected(std::move(applied.error()));
        }
        return EncodedV4Chart{std::move(root_), std::move(losses_)};
    }

  private:
    [[nodiscard]] auto templateById(const ChartDocument& document, std::string_view id) const
        -> const ChartTemplate* {
        for (const auto& item : document.templates) {
            if (item.id.value == id) {
                return &item;
            }
        }
        return nullptr;
    }

    [[nodiscard]] auto objectById(const ChartDocument& document, std::string_view id) const
        -> const ChartObject* {
        for (const auto& item : document.objects) {
            if (item.id.value == id) {
                return &item;
            }
        }
        return nullptr;
    }

    [[nodiscard]] auto ownerDomItem(AnimatorOwnerKind ownerKind, std::string_view ownerId)
        -> json::Value* {
        const auto index = findOwnerIndex(root_, ownerArrayName(ownerKind), ownerId);
        if (!index) {
            return nullptr;
        }
        auto* ownersValue = root_.find(ownerArrayName(ownerKind));
        if (ownersValue == nullptr || ownersValue->array() == nullptr) {
            return nullptr;
        }
        return &(*ownersValue->array())[*index];
    }

    void insertRootArrayItem(std::string_view arrayName, json::Value value) {
        auto* arrayValue = root_.find(arrayName);
        if (arrayValue == nullptr || arrayValue->array() == nullptr) {
            root_.object()->insert_or_assign(std::string{arrayName},
                                             json::Value{Array{std::move(value)}});
            return;
        }
        arrayValue->array()->emplace_back(std::move(value));
    }

    void eraseOwnerItem(AnimatorOwnerKind ownerKind, std::string_view ownerId) {
        auto* ownersValue = root_.find(ownerArrayName(ownerKind));
        auto* owners = ownersValue != nullptr ? ownersValue->array() : nullptr;
        if (owners == nullptr) {
            return;
        }
        for (std::size_t index = 0; index < owners->size(); ++index) {
            const auto* idValue = (*owners)[index].find("id");
            const auto* id = idValue != nullptr ? idValue->string() : nullptr;
            if (id != nullptr && *id == ownerId) {
                owners->erase(owners->begin() + static_cast<std::ptrdiff_t>(index));
                return;
            }
        }
    }

    void assignRootArray(std::string_view arrayName, Array values) {
        if (auto* target = root_.find(arrayName); target != nullptr) {
            *target = json::Value{std::move(values)};
        } else {
            root_.object()->insert_or_assign(std::string{arrayName},
                                             json::Value{std::move(values)});
        }
    }

    void applyNameEdit(json::Value& item, const std::optional<std::string>& name,
                       const std::optional<std::string>& baselineName) {
        if (name == baselineName) {
            return;
        }
        if (name) {
            item.object()->insert_or_assign("name", json::Value{*name});
        } else {
            item.object()->erase("name");
        }
    }

    [[nodiscard]] auto applyOpaqueEdit(json::Value& item, std::string_view field,
                                       const OpaqueJson& value, const OpaqueJson& baselineValue)
        -> core::Result<void> {
        if (value.canonicalText == baselineValue.canonicalText) {
            return {};
        }
        auto encoded = opaqueValue(value);
        if (!encoded) {
            return core::unexpected(std::move(encoded.error()));
        }
        auto* object = item.object();
        if (object == nullptr) {
            return core::unexpected(v4SourceInvalidError("Owner item is not a JSON object"));
        }
        object->insert_or_assign(std::string{field}, std::move(*encoded));
        return {};
    }

    [[nodiscard]] auto applyCoreEdits() -> core::Result<void> {
        const auto& source = source_.legacyProjection;
        const auto& baseline = baseline_.legacyProjection;
        const bool topChartIdChanged = source_.chartId != baseline_.chartId;
        const bool mirrorChartIdChanged = source.chartId != baseline.chartId;
        if (topChartIdChanged && mirrorChartIdChanged && source_.chartId != source.chartId) {
            return core::unexpected(v4SourceInvalidError(
                "Top-level chartId and its legacy projection mirror disagree"));
        }
        if (topChartIdChanged) {
            if (auto* target = root_.find("chartId"); target != nullptr) {
                *target = json::Value{source_.chartId.value};
            }
        }
        if (source_.extensions.canonicalText != baseline_.extensions.canonicalText) {
            auto encoded = opaqueValue(source_.extensions);
            if (!encoded) {
                return core::unexpected(std::move(encoded.error()));
            }
            if (auto* target = root_.find("extensions"); target != nullptr) {
                *target = std::move(*encoded);
            }
        }
        if (source.metadata.data.canonicalText != baseline.metadata.data.canonicalText) {
            auto encoded = opaqueValue(source.metadata.data);
            if (!encoded) {
                return core::unexpected(std::move(encoded.error()));
            }
            if (auto* target = root_.find("metadata"); target != nullptr) {
                *target = std::move(*encoded);
            }
        }
        if (!(timingValue(source.timing) == timingValue(baseline.timing))) {
            if (auto* target = root_.find("timing"); target != nullptr) {
                *target = timingValue(source.timing);
            }
        }
        std::vector<ChartWriteLoss> cameraLosses;
        const auto sourceCamera = cameraValue(source.camera, cameraLosses);
        std::vector<ChartWriteLoss> ignoredCameraLosses;
        const auto baselineCamera = cameraValue(baseline.camera, ignoredCameraLosses);
        if (!(sourceCamera == baselineCamera)) {
            if (auto* target = root_.find("camera"); target != nullptr) {
                *target = sourceCamera;
            }
            for (auto& loss : cameraLosses) {
                losses_.push_back(std::move(loss));
            }
        }
        json::Value sourceAudio;
        if (source.audio) {
            sourceAudio = chartAudioValue(*source.audio);
        }
        json::Value baselineAudio;
        if (baseline.audio) {
            baselineAudio = chartAudioValue(*baseline.audio);
        }
        if (source.audio.has_value() != baseline.audio.has_value() ||
            !(sourceAudio == baselineAudio)) {
            if (source.audio) {
                root_.object()->insert_or_assign("audio", std::move(sourceAudio));
            } else {
                root_.object()->erase("audio");
            }
        }
        return {};
    }

    [[nodiscard]] auto applyTypedArrayEdits() -> core::Result<void> {
        if (source_.parameterUses.size() != baseline_.parameterUses.size()) {
            return core::unexpected(v4SourceInvalidError(
                "parameterUses are derived by the Reader and cannot be edited"));
        }
        for (std::size_t index = 0; index < source_.parameterUses.size(); ++index) {
            const auto& left = source_.parameterUses[index];
            const auto& right = baseline_.parameterUses[index];
            if (left.id != right.id || left.expectedType != right.expectedType ||
                left.fieldPath != right.fieldPath) {
                return core::unexpected(v4SourceInvalidError(
                    "parameterUses are derived by the Reader and cannot be edited"));
            }
        }

        Array sourceParameters;
        for (const auto& declaration : source_.parameters) {
            sourceParameters.emplace_back(v4ParameterDeclarationValue(declaration));
        }
        Array baselineParameters;
        for (const auto& declaration : baseline_.parameters) {
            baselineParameters.emplace_back(v4ParameterDeclarationValue(declaration));
        }
        if (!sameJsonTree(json::Value{sourceParameters}, json::Value{baselineParameters})) {
            assignRootArray("parameters", std::move(sourceParameters));
        }

        Array sourceImports;
        for (const auto& import : source_.animationTemplateImports) {
            sourceImports.emplace_back(v4ImportValue(import));
        }
        Array baselineImports;
        for (const auto& import : baseline_.animationTemplateImports) {
            baselineImports.emplace_back(v4ImportValue(import));
        }
        if (!sameJsonTree(json::Value{sourceImports}, json::Value{baselineImports})) {
            assignRootArray("animationTemplateImports", std::move(sourceImports));
        }

        Array sourceClips;
        for (const auto& clip : source_.animationClips) {
            sourceClips.emplace_back(animationClipValue(clip, true));
        }
        Array baselineClips;
        for (const auto& clip : baseline_.animationClips) {
            baselineClips.emplace_back(animationClipValue(clip, true));
        }
        if (!sameJsonTree(json::Value{sourceClips}, json::Value{baselineClips})) {
            assignRootArray("animationClips", std::move(sourceClips));
        }

        Array sourceExtensions;
        for (const auto& extension : source_.requiredExtensions) {
            sourceExtensions.emplace_back(v4RequiredExtensionValue(extension));
        }
        Array baselineExtensions;
        for (const auto& extension : baseline_.requiredExtensions) {
            baselineExtensions.emplace_back(v4RequiredExtensionValue(extension));
        }
        if (!sameJsonTree(json::Value{sourceExtensions}, json::Value{baselineExtensions})) {
            assignRootArray("requiredExtensions", std::move(sourceExtensions));
        }
        return {};
    }

    [[nodiscard]] auto encodeAddedTemplate(const ChartTemplate& item) -> core::Result<json::Value> {
        auto extensions = opaqueValue(item.extensions);
        if (!extensions) {
            return core::unexpected(std::move(extensions.error()));
        }
        Object value;
        value.emplace("extensions", std::move(*extensions));
        value.emplace("id", json::Value{item.id.value});
        if (item.name) {
            value.emplace("name", json::Value{*item.name});
        }
        if (item.extends) {
            const auto* parent = templateById(source_.legacyProjection, item.extends->value);
            if (parent == nullptr) {
                return core::unexpected(v4SourceInvalidError(
                    "A new derived template refers to an unknown parent template"));
            }
            value.emplace("extends", referenceValue("template", item.extends->value));
            value.emplace("patch",
                          json::Value{componentPatchArray(parent->prototype, item.prototype)});
        } else {
            value.emplace("extends", json::Value{nullptr});
            Object prototype;
            prototype.emplace("components", componentsValue(item.prototype));
            value.emplace("prototype", json::Value{std::move(prototype)});
        }
        return json::Value{std::move(value)};
    }

    [[nodiscard]] auto encodeAddedObject(const ChartObject& item) -> core::Result<json::Value> {
        auto extensions = opaqueValue(item.extensions);
        if (!extensions) {
            return core::unexpected(std::move(extensions.error()));
        }
        Object value;
        value.emplace("extensions", std::move(*extensions));
        value.emplace("id", json::Value{item.id.value});
        if (item.name) {
            value.emplace("name", json::Value{*item.name});
        }
        value.emplace("parent", item.parent ? referenceValue("object", item.parent->value)
                                            : json::Value{nullptr});
        if (item.sourceTemplate) {
            const auto* parent = templateById(source_.legacyProjection, item.sourceTemplate->value);
            if (parent == nullptr) {
                return core::unexpected(
                    v4SourceInvalidError("A new template instance refers to an unknown template"));
            }
            value.emplace("template", referenceValue("template", item.sourceTemplate->value));
            value.emplace("overrides",
                          json::Value{componentPatchArray(parent->prototype, item.components)});
        } else {
            value.emplace("components", componentsValue(item.components));
        }
        return json::Value{std::move(value)};
    }

    [[nodiscard]] auto applyOwnerStructureEdits() -> core::Result<void> {
        for (const auto& item : baseline_.legacyProjection.templates) {
            if (templateById(source_.legacyProjection, item.id.value) == nullptr) {
                eraseOwnerItem(AnimatorOwnerKind::Template, item.id.value);
            }
        }
        for (const auto& item : source_.legacyProjection.templates) {
            if (templateById(baseline_.legacyProjection, item.id.value) == nullptr) {
                auto encoded = encodeAddedTemplate(item);
                if (!encoded) {
                    return core::unexpected(std::move(encoded.error()));
                }
                insertRootArrayItem("templates", std::move(*encoded));
            }
        }
        for (const auto& item : baseline_.legacyProjection.objects) {
            if (objectById(source_.legacyProjection, item.id.value) == nullptr) {
                eraseOwnerItem(AnimatorOwnerKind::Object, item.id.value);
            }
        }
        for (const auto& item : source_.legacyProjection.objects) {
            if (objectById(baseline_.legacyProjection, item.id.value) == nullptr) {
                auto encoded = encodeAddedObject(item);
                if (!encoded) {
                    return core::unexpected(std::move(encoded.error()));
                }
                insertRootArrayItem("objects", std::move(*encoded));
            }
        }
        return {};
    }

    [[nodiscard]] auto applyDirectComponentEdits(json::Value& components,
                                                 const ObjectComponents& baseline,
                                                 const ObjectComponents& edited)
        -> core::Result<void> {
        auto* componentsObject = components.object();
        if (componentsObject == nullptr) {
            return core::unexpected(v4SourceInvalidError("Owner components are not a JSON object"));
        }
        const auto baselineValue = componentsValue(baseline);
        const auto editedValue = componentsValue(edited);
        const auto* baselineMap = baselineValue.object();
        const auto* editedMap = editedValue.object();
        auto transformPosition = componentsObject->find("cuexis.transform");
        if (edited.transform) {
            if (transformPosition == componentsObject->end()) {
                componentsObject->insert_or_assign("cuexis.transform",
                                                   transformValue(*edited.transform));
            } else if (baseline.transform) {
                auto* transformObject = transformPosition->second.object();
                if (transformObject == nullptr) {
                    transformPosition->second = transformValue(*edited.transform);
                } else {
                    for (const auto field :
                         {TransformVectorField::Position, TransformVectorField::Rotation,
                          TransformVectorField::Scale}) {
                        if (!transformVectorChanged(*baseline.transform, *edited.transform,
                                                    field)) {
                            continue;
                        }
                        const auto name = std::string{transformVectorName(field)};
                        auto vectorPosition = transformObject->find(name);
                        if (vectorPosition == transformObject->end() ||
                            vectorPosition->second.array() == nullptr) {
                            transformObject->insert_or_assign(
                                name, transformVectorValue(*edited.transform, field));
                            continue;
                        }
                        mergeTransformVectorEdits(vectorPosition->second, *baseline.transform,
                                                  *edited.transform, field);
                    }
                }
            } else {
                transformPosition->second = transformValue(*edited.transform);
            }
        } else if (baseline.transform) {
            componentsObject->erase("cuexis.transform");
        }

        std::set<std::string> names;
        for (const auto& [name, unused] : *baselineMap) {
            static_cast<void>(unused);
            if (name != "cuexis.transform") {
                names.insert(name);
            }
        }
        for (const auto& [name, unused] : *editedMap) {
            static_cast<void>(unused);
            if (name != "cuexis.transform") {
                names.insert(name);
            }
        }
        for (const auto& name : names) {
            const auto baselinePosition = baselineMap->find(name);
            const auto editedPosition = editedMap->find(name);
            if (editedPosition == editedMap->end()) {
                componentsObject->erase(name);
                continue;
            }
            if (baselinePosition == baselineMap->end() ||
                !(baselinePosition->second == editedPosition->second)) {
                componentsObject->insert_or_assign(name, editedPosition->second);
            }
        }
        return {};
    }

    [[nodiscard]] auto ownerComponentsDom(AnimatorOwnerKind ownerKind, std::string_view ownerId)
        -> json::Value* {
        auto* item = ownerDomItem(ownerKind, ownerId);
        if (item == nullptr) {
            return nullptr;
        }
        if (ownerKind == AnimatorOwnerKind::Template) {
            auto* prototype = item->find("prototype");
            return prototype != nullptr ? prototype->find("components") : nullptr;
        }
        return item->find("components");
    }

    auto applyComponentPatchList(json::Value& components, const json::Value& patches) -> void {
        const auto* array = patches.array();
        if (array == nullptr) {
            return;
        }
        for (const auto& patch : *array) {
            const auto* object = patch.object();
            if (object == nullptr) {
                continue;
            }
            const auto* pathValue = patch.find("path");
            const auto* path = pathValue != nullptr ? pathValue->string() : nullptr;
            if (path == nullptr) {
                continue;
            }
            const auto segments = componentPatchSegments(*path);
            if (!segments) {
                continue;
            }
            const auto* opValue = patch.find("op");
            const auto* operation = opValue != nullptr ? opValue->string() : nullptr;
            if (operation == nullptr) {
                continue;
            }
            if (*operation == "remove") {
                eraseComponentPatchValue(components, *segments);
                continue;
            }
            const auto* value = patch.find("value");
            if (value == nullptr) {
                continue;
            }
            setComponentPatchValue(components, *segments, *value);
        }
    }

    [[nodiscard]] auto effectiveComponents(AnimatorOwnerKind ownerKind, std::string_view ownerId,
                                           std::set<std::string>& visiting)
        -> core::Result<json::Value> {
        const std::string visitKey =
            std::string{ownerKind == AnimatorOwnerKind::Template ? "t:" : "o:"} +
            std::string{ownerId};
        if (visiting.contains(visitKey)) {
            return core::unexpected(v4SourceInvalidError("Owner inheritance is cyclic"));
        }
        visiting.insert(visitKey);
        auto fail = [&](core::Error error) -> core::Result<json::Value> {
            visiting.erase(visitKey);
            return core::unexpected(std::move(error));
        };
        const auto index = findOwnerIndex(root_, ownerArrayName(ownerKind), ownerId);
        if (!index) {
            return fail(v4FidelityUnknownError("Owner was not found in the retained source",
                                               ownerLocator(ownerKind, ownerId)));
        }
        auto* ownersValue = root_.find(ownerArrayName(ownerKind));
        if (ownersValue == nullptr || ownersValue->array() == nullptr) {
            return fail(v4SourceInvalidError("Owner array is missing"));
        }
        auto& item = (*ownersValue->array())[*index];
        json::Value components;
        if (ownerKind == AnimatorOwnerKind::Object) {
            const auto* templateRef = item.find("template");
            if (templateRef != nullptr) {
                const auto* idValue = templateRef->find("id");
                const auto* templateId = idValue != nullptr ? idValue->string() : nullptr;
                if (templateId == nullptr) {
                    return fail(v4SourceInvalidError("Template reference has no id"));
                }
                auto parent =
                    effectiveComponents(AnimatorOwnerKind::Template, *templateId, visiting);
                if (!parent) {
                    return fail(std::move(parent.error()));
                }
                components = std::move(*parent);
            } else {
                const auto* direct = item.find("components");
                if (direct == nullptr || direct->object() == nullptr) {
                    return fail(v4SourceInvalidError("Object has no direct components"));
                }
                components = *direct;
            }
            if (const auto* overrides = item.find("overrides"); overrides != nullptr) {
                applyComponentPatchList(components, *overrides);
            }
        } else {
            const auto* extendsRef = item.find("extends");
            const auto* extendsId = (extendsRef != nullptr && extendsRef->object() != nullptr)
                                        ? extendsRef->find("id")
                                        : nullptr;
            const auto* parentId = extendsId != nullptr ? extendsId->string() : nullptr;
            if (parentId != nullptr) {
                auto parent = effectiveComponents(AnimatorOwnerKind::Template, *parentId, visiting);
                if (!parent) {
                    return fail(std::move(parent.error()));
                }
                components = std::move(*parent);
                if (const auto* patches = item.find("patch"); patches != nullptr) {
                    applyComponentPatchList(components, *patches);
                }
            } else {
                const auto* prototype = item.find("prototype");
                const auto* prototypeComponents =
                    prototype != nullptr ? prototype->find("components") : nullptr;
                if (prototypeComponents == nullptr || prototypeComponents->object() == nullptr) {
                    return fail(v4SourceInvalidError("Template prototype has no components"));
                }
                components = *prototypeComponents;
            }
        }
        visiting.erase(visitKey);
        return components;
    }

    [[nodiscard]] auto appendOwnerPatches(AnimatorOwnerKind ownerKind, std::string_view ownerId,
                                          Array patches) -> core::Result<void> {
        if (patches.empty()) {
            return {};
        }
        auto* item = ownerDomItem(ownerKind, ownerId);
        if (item == nullptr || item->object() == nullptr) {
            return core::unexpected(
                v4FidelityUnknownError("Owner was not found while appending component patches",
                                       ownerLocator(ownerKind, ownerId)));
        }
        const auto patchField = std::string{ownerPatchField(ownerKind)};
        auto* patchValue = item->find(patchField);
        if (patchValue == nullptr || patchValue->array() == nullptr) {
            item->object()->insert_or_assign(patchField, json::Value{std::move(patches)});
            return {};
        }
        auto* array = patchValue->array();
        for (auto& patch : patches) {
            array->emplace_back(std::move(patch));
        }
        return {};
    }

    [[nodiscard]] auto
    applyInheritedComponentEdits(AnimatorOwnerKind ownerKind, std::string_view ownerId,
                                 const ObjectComponents& baseline, const ObjectComponents& edited)
        -> core::Result<void> {
        std::set<std::string> visiting;
        auto effective = effectiveComponents(ownerKind, ownerId, visiting);
        if (!effective) {
            return core::unexpected(std::move(effective.error()));
        }
        Array patches;
        const bool baselineHasTransform = baseline.transform.has_value();
        const bool editedHasTransform = edited.transform.has_value();
        if (baselineHasTransform || editedHasTransform) {
            const TransformData baselineTransform =
                baseline.transform ? *baseline.transform : TransformData{};
            const TransformData editedTransform =
                edited.transform ? *edited.transform : TransformData{};
            const json::Value* effectiveTransform = effective->find("cuexis.transform");
            if (!editedHasTransform) {
                Object patch;
                patch.emplace("op", json::Value{"remove"});
                patch.emplace("path", json::Value{"/components/cuexis.transform"});
                patches.emplace_back(json::Value{std::move(patch)});
            } else if (!baselineHasTransform || effectiveTransform == nullptr) {
                Object patch;
                patch.emplace("op", json::Value{effectiveTransform == nullptr ? "add" : "replace"});
                patch.emplace("path", json::Value{"/components/cuexis.transform"});
                patch.emplace("value", transformValue(editedTransform));
                patches.emplace_back(json::Value{std::move(patch)});
            } else {
                for (const auto field :
                     {TransformVectorField::Position, TransformVectorField::Rotation,
                      TransformVectorField::Scale}) {
                    if (!transformVectorChanged(baselineTransform, editedTransform, field)) {
                        continue;
                    }
                    const auto name = std::string{transformVectorName(field)};
                    const auto* existing = effectiveTransform->find(name);
                    json::Value container = existing != nullptr && existing->array() != nullptr
                                                ? *existing
                                                : transformVectorValue(baselineTransform, field);
                    mergeTransformVectorEdits(container, baselineTransform, editedTransform, field);
                    Object patch;
                    patch.emplace("op", json::Value{existing != nullptr ? "replace" : "add"});
                    patch.emplace("path", json::Value{"/components/cuexis.transform/" + name});
                    patch.emplace("value", std::move(container));
                    patches.emplace_back(json::Value{std::move(patch)});
                }
            }
        }
        const auto baselineValue = componentsValue(baseline);
        const auto editedValue = componentsValue(edited);
        const auto* baselineMap = baselineValue.object();
        const auto* editedMap = editedValue.object();
        std::set<std::string> names;
        for (const auto& [name, unused] : *baselineMap) {
            static_cast<void>(unused);
            if (name != "cuexis.transform") {
                names.insert(name);
            }
        }
        for (const auto& [name, unused] : *editedMap) {
            static_cast<void>(unused);
            if (name != "cuexis.transform") {
                names.insert(name);
            }
        }
        for (const auto& name : names) {
            const auto baselinePosition = baselineMap->find(name);
            const auto editedPosition = editedMap->find(name);
            const json::Value* effectiveComponent = effective->find(name);
            Object patch;
            if (editedPosition == editedMap->end()) {
                patch.emplace("op", json::Value{"remove"});
                patch.emplace("path", json::Value{"/components/" + name});
            } else if (baselinePosition != baselineMap->end() &&
                       baselinePosition->second == editedPosition->second) {
                continue;
            } else {
                patch.emplace("op", json::Value{effectiveComponent != nullptr ? "replace" : "add"});
                patch.emplace("path", json::Value{"/components/" + name});
                patch.emplace("value", editedPosition->second);
            }
            patches.emplace_back(json::Value{std::move(patch)});
        }
        return appendOwnerPatches(ownerKind, ownerId, std::move(patches));
    }

    [[nodiscard]] auto applyOwnerComponentEdits() -> core::Result<void> {
        for (const auto& item : source_.legacyProjection.templates) {
            const auto* baselineItem = templateById(baseline_.legacyProjection, item.id.value);
            if (baselineItem == nullptr) {
                continue;
            }
            auto* domItem = ownerDomItem(AnimatorOwnerKind::Template, item.id.value);
            if (domItem == nullptr || domItem->object() == nullptr) {
                return core::unexpected(v4FidelityUnknownError(
                    "Template was not found in the retained source",
                    ownerLocator(AnimatorOwnerKind::Template, item.id.value)));
            }
            applyNameEdit(*domItem, item.name, baselineItem->name);
            const std::string sourceExtends = item.extends ? item.extends->value : std::string{};
            const std::string baselineExtends =
                baselineItem->extends ? baselineItem->extends->value : std::string{};
            if (sourceExtends != baselineExtends) {
                return core::unexpected(v4FidelityUnknownError(
                    "Rebinding a template parent is not supported by the differential Writer",
                    ownerLocator(AnimatorOwnerKind::Template, item.id.value) + "/extends"));
            }
            if (auto applied = applyOpaqueEdit(*domItem, "extensions", item.extensions,
                                               baselineItem->extensions);
                !applied) {
                return core::unexpected(std::move(applied.error()));
            }
            if (item.extends) {
                if (auto applied =
                        applyInheritedComponentEdits(AnimatorOwnerKind::Template, item.id.value,
                                                     baselineItem->prototype, item.prototype);
                    !applied) {
                    return core::unexpected(std::move(applied.error()));
                }
            } else {
                auto* components = ownerComponentsDom(AnimatorOwnerKind::Template, item.id.value);
                if (components == nullptr) {
                    return core::unexpected(v4FidelityUnknownError(
                        "Template prototype components are missing",
                        ownerLocator(AnimatorOwnerKind::Template, item.id.value)));
                }
                if (auto applied = applyDirectComponentEdits(*components, baselineItem->prototype,
                                                             item.prototype);
                    !applied) {
                    return core::unexpected(std::move(applied.error()));
                }
            }
        }

        for (const auto& item : source_.legacyProjection.objects) {
            const auto* baselineItem = objectById(baseline_.legacyProjection, item.id.value);
            if (baselineItem == nullptr) {
                continue;
            }
            auto* domItem = ownerDomItem(AnimatorOwnerKind::Object, item.id.value);
            if (domItem == nullptr || domItem->object() == nullptr) {
                return core::unexpected(
                    v4FidelityUnknownError("Object was not found in the retained source",
                                           ownerLocator(AnimatorOwnerKind::Object, item.id.value)));
            }
            applyNameEdit(*domItem, item.name, baselineItem->name);
            const std::string sourceParent = item.parent ? item.parent->value : std::string{};
            const std::string baselineParent =
                baselineItem->parent ? baselineItem->parent->value : std::string{};
            if (sourceParent != baselineParent) {
                domItem->object()->insert_or_assign(
                    "parent", item.parent ? referenceValue("object", item.parent->value)
                                          : json::Value{nullptr});
            }
            const std::string sourceTemplate =
                item.sourceTemplate ? item.sourceTemplate->value : std::string{};
            const std::string baselineTemplate =
                baselineItem->sourceTemplate ? baselineItem->sourceTemplate->value : std::string{};
            if (auto applied = applyOpaqueEdit(*domItem, "extensions", item.extensions,
                                               baselineItem->extensions);
                !applied) {
                return core::unexpected(std::move(applied.error()));
            }
            if (sourceTemplate != baselineTemplate) {
                if (item.sourceTemplate) {
                    const auto* parentTemplate =
                        templateById(source_.legacyProjection, item.sourceTemplate->value);
                    if (parentTemplate == nullptr) {
                        return core::unexpected(v4SourceInvalidError(
                            "A template instance refers to an unknown template"));
                    }
                    domItem->object()->insert_or_assign(
                        "template", referenceValue("template", item.sourceTemplate->value));
                    domItem->object()->erase("components");
                    domItem->object()->insert_or_assign(
                        "overrides", json::Value{componentPatchArray(parentTemplate->prototype,
                                                                     item.components)});
                } else {
                    domItem->object()->erase("template");
                    domItem->object()->erase("overrides");
                    domItem->object()->insert_or_assign("components",
                                                        componentsValue(item.components));
                }
            }
            if (item.sourceTemplate) {
                if (auto applied =
                        applyInheritedComponentEdits(AnimatorOwnerKind::Object, item.id.value,
                                                     baselineItem->components, item.components);
                    !applied) {
                    return core::unexpected(std::move(applied.error()));
                }
            } else {
                auto* components = ownerComponentsDom(AnimatorOwnerKind::Object, item.id.value);
                if (components == nullptr) {
                    return core::unexpected(v4FidelityUnknownError(
                        "Direct object components are missing",
                        ownerLocator(AnimatorOwnerKind::Object, item.id.value)));
                }
                if (auto applied = applyDirectComponentEdits(*components, baselineItem->components,
                                                             item.components);
                    !applied) {
                    return core::unexpected(std::move(applied.error()));
                }
            }
        }
        return {};
    }

    [[nodiscard]] auto applyBehaviorEdits() -> core::Result<void> {
        std::vector<ChartWriteLoss> behaviorLosses;
        const auto sourceBehaviors =
            encodeBehaviors(source_.legacyProjection.behaviors, behaviorLosses);
        std::vector<ChartWriteLoss> ignoredBehaviorLosses;
        const auto baselineBehaviors =
            encodeBehaviors(baseline_.legacyProjection.behaviors, ignoredBehaviorLosses);
        if (!sameJsonTree(json::Value{sourceBehaviors}, json::Value{baselineBehaviors})) {
            assignRootArray("behaviors", sourceBehaviors);
            for (auto& loss : behaviorLosses) {
                losses_.push_back(std::move(loss));
            }
        }
        return {};
    }

    [[nodiscard]] auto hasAnimatorComponent(const json::Value* components) -> bool {
        return components != nullptr && components->object() != nullptr &&
               components->find("cuexis.animator") != nullptr;
    }

    // Simulates the resolver's whole-component Animator statement semantics. When fixup is false a
    // dangling statement is a source error; when true retained replace statements become add and
    // redundant remove statements are dropped in place.
    [[nodiscard]] auto simulateAnimatorStatements(AnimatorOwnerKind ownerKind,
                                                  std::string_view ownerId, bool initialPresence,
                                                  bool fixup) -> core::Result<bool> {
        bool presence = initialPresence;
        auto* item = ownerDomItem(ownerKind, ownerId);
        if (item == nullptr) {
            return presence;
        }
        const auto patchField = std::string{ownerPatchField(ownerKind)};
        auto* patchValue = item->find(patchField);
        auto* array = patchValue != nullptr ? patchValue->array() : nullptr;
        if (array == nullptr) {
            return presence;
        }
        std::vector<std::size_t> redundant;
        for (std::size_t index = 0; index < array->size(); ++index) {
            auto* patchObject = (*array)[index].object();
            if (patchObject == nullptr) {
                continue;
            }
            const auto* pathValue = (*array)[index].find("path");
            const auto* path = pathValue != nullptr ? pathValue->string() : nullptr;
            if (path == nullptr || *path != "/components/cuexis.animator") {
                continue;
            }
            const auto* opValue = (*array)[index].find("op");
            const auto* operation = opValue != nullptr ? opValue->string() : nullptr;
            if (operation == nullptr) {
                continue;
            }
            if (*operation == "add") {
                presence = true;
                continue;
            }
            if (*operation == "replace") {
                if (!presence) {
                    if (!fixup) {
                        core::Error error = v4SourceInvalidError(
                            "A retained Animator replace statement targets a missing component");
                        error.withCause(core::Error{"chart.patch.target_missing",
                                                    "Animator patch target is missing"}
                                            .withContext("path", ownerLocator(ownerKind, ownerId)));
                        return core::unexpected(std::move(error));
                    }
                    patchObject->insert_or_assign("op", json::Value{"add"});
                }
                presence = true;
                continue;
            }
            if (*operation == "remove") {
                if (!presence) {
                    if (!fixup) {
                        core::Error error = v4SourceInvalidError(
                            "A retained Animator remove statement targets a missing component");
                        error.withCause(core::Error{"chart.patch.target_missing",
                                                    "Animator patch target is missing"}
                                            .withContext("path", ownerLocator(ownerKind, ownerId)));
                        return core::unexpected(std::move(error));
                    }
                    redundant.push_back(index);
                } else {
                    presence = false;
                }
            }
        }
        for (auto position = redundant.rbegin(); position != redundant.rend(); ++position) {
            array->erase(array->begin() + static_cast<std::ptrdiff_t>(*position));
        }
        return presence;
    }

    [[nodiscard]] auto orderedTemplates(const ChartDocument& document) const
        -> core::Result<std::vector<const ChartTemplate*>> {
        std::vector<const ChartTemplate*> ordered;
        std::set<std::string> visited;
        const auto visit = [&](const auto& self, const ChartTemplate& item) -> bool {
            if (visited.contains(item.id.value)) {
                return true;
            }
            if (item.extends) {
                const auto* parent = templateById(document, item.extends->value);
                if (parent == nullptr || !self(self, *parent)) {
                    return false;
                }
            }
            visited.insert(item.id.value);
            ordered.push_back(&item);
            return true;
        };
        for (const auto& item : document.templates) {
            if (!visit(visit, item)) {
                return core::unexpected(
                    v4SourceInvalidError("Template inheritance is cyclic or incomplete"));
            }
        }
        return ordered;
    }

    [[nodiscard]] auto templateAnimatorPresence(const ChartDocument& document,
                                                std::string_view templateId,
                                                std::map<std::string, bool>& presence, bool fixup)
        -> core::Result<bool> {
        const auto cached = presence.find(std::string{templateId});
        if (cached != presence.end()) {
            return cached->second;
        }
        const auto* item = templateById(document, templateId);
        if (item == nullptr) {
            return core::unexpected(
                v4SourceInvalidError("Template inheritance refers to an unknown template"));
        }
        bool base = false;
        if (item->extends) {
            auto parent = templateAnimatorPresence(document, item->extends->value, presence, fixup);
            if (!parent) {
                return parent;
            }
            base = *parent;
        } else {
            auto* domItem = ownerDomItem(AnimatorOwnerKind::Template, templateId);
            auto* prototype = domItem != nullptr ? domItem->find("prototype") : nullptr;
            auto* components = prototype != nullptr ? prototype->find("components") : nullptr;
            base = hasAnimatorComponent(components);
        }
        auto simulated =
            simulateAnimatorStatements(AnimatorOwnerKind::Template, templateId, base, fixup);
        if (!simulated) {
            return simulated;
        }
        presence.insert_or_assign(std::string{templateId}, *simulated);
        return *simulated;
    }

    [[nodiscard]] auto validateBaselineAnimatorStatements() -> core::Result<void> {
        std::map<std::string, bool> presence;
        auto ordered = orderedTemplates(baseline_.legacyProjection);
        if (!ordered) {
            return core::unexpected(std::move(ordered.error()));
        }
        for (const auto* item : *ordered) {
            auto simulated = templateAnimatorPresence(baseline_.legacyProjection, item->id.value,
                                                      presence, false);
            if (!simulated) {
                return core::unexpected(std::move(simulated.error()));
            }
        }
        for (const auto& item : baseline_.legacyProjection.objects) {
            bool base = false;
            if (item.sourceTemplate) {
                const auto cached = presence.find(item.sourceTemplate->value);
                base = cached != presence.end() && cached->second;
            } else {
                auto* domItem = ownerDomItem(AnimatorOwnerKind::Object, item.id.value);
                base = hasAnimatorComponent(domItem != nullptr ? domItem->find("components")
                                                               : nullptr);
            }
            auto simulated =
                simulateAnimatorStatements(AnimatorOwnerKind::Object, item.id.value, base, false);
            if (!simulated) {
                return core::unexpected(std::move(simulated.error()));
            }
        }
        return {};
    }

    [[nodiscard]] auto eraseAnimatorLocation(std::string_view fieldPath) -> core::Result<void> {
        const auto segments = splitDomPath(fieldPath);
        if (segments.size() >= 3 && segments.back() == "value") {
            const auto patchArrayName = segments[segments.size() - 3];
            const auto patchIndex = domArrayIndex(segments[segments.size() - 2]);
            if (patchIndex && (patchArrayName == "patch" || patchArrayName == "overrides")) {
                std::string ownerPath = "$";
                for (std::size_t index = 0; index + 3 < segments.size(); ++index) {
                    ownerPath += "/" + segments[index];
                }
                ownerPath += "/" + patchArrayName;
                auto* patchArrayValue = domLookup(root_, ownerPath);
                auto* patchArray = patchArrayValue != nullptr ? patchArrayValue->array() : nullptr;
                if (patchArray != nullptr && *patchIndex < patchArray->size()) {
                    patchArray->erase(patchArray->begin() +
                                      static_cast<std::ptrdiff_t>(*patchIndex));
                    return {};
                }
            }
        }
        if (domErase(root_, fieldPath)) {
            return {};
        }
        return core::unexpected(v4FidelityUnknownError(
            "Animator source statement was not found in the retained DOM", std::string{fieldPath}));
    }

    [[nodiscard]] auto applyAnimatorEdits() -> core::Result<void> {
        std::map<std::string, std::vector<const AnimatorSource*>> baselineGroups;
        std::map<std::string, std::vector<const AnimatorSource*>> sourceGroups;
        const auto ownerKey = [](AnimatorOwnerKind kind, std::string_view id) {
            return std::string{kind == AnimatorOwnerKind::Template ? "t:" : "o:"} + std::string{id};
        };
        for (const auto& record : baseline_.animators) {
            baselineGroups[ownerKey(record.ownerKind, record.ownerId)].push_back(&record);
        }
        for (const auto& record : source_.animators) {
            sourceGroups[ownerKey(record.ownerKind, record.ownerId)].push_back(&record);
        }

        for (const auto& record : source_.animators) {
            if (record.ownerKind == AnimatorOwnerKind::Template) {
                if (templateById(source_.legacyProjection, record.ownerId) == nullptr) {
                    return core::unexpected(v4SourceInvalidError(
                        "Animator record refers to a removed template; remove the record with it"));
                }
            } else if (objectById(source_.legacyProjection, record.ownerId) == nullptr) {
                return core::unexpected(v4SourceInvalidError(
                    "Animator record refers to a removed object; remove the record with it"));
            }
        }

        struct AddedRecord final {
            AnimatorOwnerKind ownerKind{AnimatorOwnerKind::Object};
            std::string ownerId;
            const AnimatorSource* record{nullptr};
        };
        std::vector<AddedRecord> added;
        for (const auto& [key, records] : sourceGroups) {
            const auto baselinePosition = baselineGroups.find(key);
            std::map<std::string, const AnimatorSource*> incomingByPath;
            for (const auto* record : records) {
                if (record->fieldPath.empty()) {
                    continue;
                }
                if (!incomingByPath.emplace(record->fieldPath, record).second) {
                    return core::unexpected(
                        v4SourceInvalidError("Animator records duplicate a baseline field path"));
                }
                if (baselinePosition != baselineGroups.end()) {
                    const auto existing = std::find_if(
                        baselinePosition->second.begin(), baselinePosition->second.end(),
                        [&](const AnimatorSource* baselineRecord) {
                            return baselineRecord->fieldPath == record->fieldPath;
                        });
                    if (existing == baselinePosition->second.end()) {
                        return core::unexpected(v4SourceInvalidError(
                            "Animator records cannot rebind an existing source location; delete "
                            "the old record and add a new one"));
                    }
                }
            }
            std::size_t addedCount = 0;
            for (const auto* record : records) {
                if (record->fieldPath.empty()) {
                    ++addedCount;
                    added.push_back(AddedRecord{record->ownerKind, record->ownerId, record});
                }
            }
            if (addedCount > 1) {
                return core::unexpected(v4SourceInvalidError(
                    "At most one Animator record may be added to an owner in one write"));
            }
            if (baselinePosition != baselineGroups.end()) {
                for (const auto* baselineRecord : baselinePosition->second) {
                    const auto incoming = std::find_if(
                        records.begin(), records.end(), [&](const AnimatorSource* record) {
                            return record->fieldPath == baselineRecord->fieldPath;
                        });
                    if (incoming == records.end()) {
                        if (auto erased = eraseAnimatorLocation(baselineRecord->fieldPath);
                            !erased) {
                            return core::unexpected(std::move(erased.error()));
                        }
                        continue;
                    }
                    if (!(v4AnimatorComponentValue((*incoming)->component) ==
                          v4AnimatorComponentValue(baselineRecord->component))) {
                        auto* target = domLookup(root_, baselineRecord->fieldPath);
                        if (target == nullptr) {
                            return core::unexpected(v4FidelityUnknownError(
                                "Animator source statement was not found in the retained DOM",
                                baselineRecord->fieldPath));
                        }
                        *target = v4AnimatorComponentValue((*incoming)->component);
                    }
                }
            }
        }

        for (const auto& [key, records] : baselineGroups) {
            if (sourceGroups.contains(key)) {
                continue;
            }
            for (const auto* baselineRecord : records) {
                if (ownerDomItem(baselineRecord->ownerKind, baselineRecord->ownerId) == nullptr) {
                    continue;
                }
                if (auto erased = eraseAnimatorLocation(baselineRecord->fieldPath); !erased) {
                    return core::unexpected(std::move(erased.error()));
                }
            }
        }

        std::map<std::string, bool> presence;
        auto ordered = orderedTemplates(source_.legacyProjection);
        if (!ordered) {
            return core::unexpected(std::move(ordered.error()));
        }
        for (const auto* item : *ordered) {
            auto simulated =
                templateAnimatorPresence(source_.legacyProjection, item->id.value, presence, true);
            if (!simulated) {
                return core::unexpected(std::move(simulated.error()));
            }
        }
        for (const auto& item : source_.legacyProjection.objects) {
            bool base = false;
            if (item.sourceTemplate) {
                const auto cached = presence.find(item.sourceTemplate->value);
                base = cached != presence.end() && cached->second;
            } else {
                auto* domItem = ownerDomItem(AnimatorOwnerKind::Object, item.id.value);
                base = hasAnimatorComponent(domItem != nullptr ? domItem->find("components")
                                                               : nullptr);
            }
            auto simulated =
                simulateAnimatorStatements(AnimatorOwnerKind::Object, item.id.value, base, true);
            if (!simulated) {
                return core::unexpected(std::move(simulated.error()));
            }
        }

        std::vector<AddedRecord> orderedAdditions;
        for (const auto* templateItem : *ordered) {
            for (const auto& record : added) {
                if (record.ownerKind == AnimatorOwnerKind::Template &&
                    record.ownerId == templateItem->id.value) {
                    orderedAdditions.push_back(record);
                }
            }
        }
        for (const auto& objectItem : source_.legacyProjection.objects) {
            for (const auto& record : added) {
                if (record.ownerKind == AnimatorOwnerKind::Object &&
                    record.ownerId == objectItem.id.value) {
                    orderedAdditions.push_back(record);
                }
            }
        }

        for (const auto& record : orderedAdditions) {
            const auto componentValue = v4AnimatorComponentValue(record.record->component);
            if (record.ownerKind == AnimatorOwnerKind::Template) {
                const auto* templateItem = templateById(source_.legacyProjection, record.ownerId);
                if (templateItem == nullptr) {
                    return core::unexpected(v4SourceInvalidError(
                        "Animator record refers to an unknown template owner"));
                }
                auto* domItem = ownerDomItem(AnimatorOwnerKind::Template, record.ownerId);
                if (domItem == nullptr) {
                    return core::unexpected(v4SourceInvalidError(
                        "Animator record owner was not found in the retained source"));
                }
                if (templateItem->extends) {
                    const auto cached = presence.find(record.ownerId);
                    bool exists = cached != presence.end() && cached->second;
                    const auto parentCached = presence.find(templateItem->extends->value);
                    if (parentCached != presence.end() && parentCached->second) {
                        exists = true;
                    }
                    Object patch;
                    patch.emplace("op", json::Value{exists ? "replace" : "add"});
                    patch.emplace("path", json::Value{"/components/cuexis.animator"});
                    patch.emplace("value", componentValue);
                    Array patches;
                    patches.emplace_back(json::Value{std::move(patch)});
                    if (auto appended = appendOwnerPatches(AnimatorOwnerKind::Template,
                                                           record.ownerId, std::move(patches));
                        !appended) {
                        return core::unexpected(std::move(appended.error()));
                    }
                    presence.insert_or_assign(record.ownerId, true);
                } else {
                    auto* prototype = domItem->find("prototype");
                    if (prototype == nullptr) {
                        return core::unexpected(
                            v4SourceInvalidError("Root template has no prototype"));
                    }
                    if (prototype->find("components") == nullptr ||
                        prototype->find("components")->object() == nullptr) {
                        prototype->object()->insert_or_assign("components", json::Value{Object{}});
                    }
                    if (prototype->find("components")->find("cuexis.animator") != nullptr) {
                        return core::unexpected(v4SourceInvalidError(
                            "Cannot add a duplicate Animator component to a root template"));
                    }
                    prototype->find("components")
                        ->object()
                        ->insert_or_assign("cuexis.animator", componentValue);
                    presence.insert_or_assign(record.ownerId, true);
                }
                continue;
            }
            const auto* objectItem = objectById(source_.legacyProjection, record.ownerId);
            if (objectItem == nullptr) {
                return core::unexpected(
                    v4SourceInvalidError("Animator record refers to an unknown object owner"));
            }
            auto* domItem = ownerDomItem(AnimatorOwnerKind::Object, record.ownerId);
            if (domItem == nullptr) {
                return core::unexpected(v4SourceInvalidError(
                    "Animator record owner was not found in the retained source"));
            }
            if (objectItem->sourceTemplate) {
                const auto cached = presence.find(objectItem->sourceTemplate->value);
                bool exists = cached != presence.end() && cached->second;
                Object patch;
                patch.emplace("op", json::Value{exists ? "replace" : "add"});
                patch.emplace("path", json::Value{"/components/cuexis.animator"});
                patch.emplace("value", componentValue);
                Array patches;
                patches.emplace_back(json::Value{std::move(patch)});
                if (auto appended = appendOwnerPatches(AnimatorOwnerKind::Object, record.ownerId,
                                                       std::move(patches));
                    !appended) {
                    return core::unexpected(std::move(appended.error()));
                }
            } else {
                if (domItem->find("components") == nullptr ||
                    domItem->find("components")->object() == nullptr) {
                    domItem->object()->insert_or_assign("components", json::Value{Object{}});
                }
                if (domItem->find("components")->find("cuexis.animator") != nullptr) {
                    return core::unexpected(v4SourceInvalidError(
                        "Cannot add a duplicate Animator component to a direct object"));
                }
                domItem->find("components")
                    ->object()
                    ->insert_or_assign("cuexis.animator", componentValue);
            }
        }
        return {};
    }

    const ChartV4SourceDocument& source_;
    const ChartV4SourceDocument& baseline_;
    json::Value root_;
    std::vector<ChartWriteLoss> losses_;
};

void compareV4ParameterArrays(const std::vector<ChartParameterDeclaration>& source,
                              const std::vector<ChartParameterDeclaration>& output,
                              std::vector<ChartWriteLoss>& losses) {
    std::map<std::string, const ChartParameterDeclaration*, std::less<>> sourceById;
    for (const auto& item : source) {
        sourceById.emplace(item.id, &item);
    }
    std::map<std::string, const ChartParameterDeclaration*, std::less<>> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id, &item);
    }
    for (const auto& [id, item] : sourceById) {
        const auto position = outputById.find(id);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/parameters", selector(id));
            continue;
        }
        if (!sameJsonTree(v4ParameterDeclarationValue(*item),
                          v4ParameterDeclarationValue(*position->second))) {
            reportChanged(losses, "$/parameters", selector(id));
        }
    }
    for (const auto& [id, item] : outputById) {
        static_cast<void>(item);
        if (!sourceById.contains(id)) {
            reportOmitted(losses, "$/parameters", selector(id));
        }
    }
}

void compareV4ImportArrays(const std::vector<AnimationTemplateImport>& source,
                           const std::vector<AnimationTemplateImport>& output,
                           std::vector<ChartWriteLoss>& losses) {
    std::map<std::string, const AnimationTemplateImport*, std::less<>> sourceById;
    for (const auto& item : source) {
        sourceById.emplace(item.id, &item);
    }
    std::map<std::string, const AnimationTemplateImport*, std::less<>> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id, &item);
    }
    for (const auto& [id, item] : sourceById) {
        const auto position = outputById.find(id);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/animationTemplateImports", selector(id));
            continue;
        }
        if (item->source != position->second->source) {
            reportChanged(losses, "$/animationTemplateImports", selector(id));
        }
    }
    for (const auto& [id, item] : outputById) {
        static_cast<void>(item);
        if (!sourceById.contains(id)) {
            reportOmitted(losses, "$/animationTemplateImports", selector(id));
        }
    }
}

void compareV4ClipArrays(const std::vector<AnimationClip>& source,
                         const std::vector<AnimationClip>& output,
                         std::vector<ChartWriteLoss>& losses) {
    std::map<std::string, const AnimationClip*, std::less<>> sourceById;
    for (const auto& item : source) {
        sourceById.emplace(item.id, &item);
    }
    std::map<std::string, const AnimationClip*, std::less<>> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id, &item);
    }
    for (const auto& [id, item] : sourceById) {
        const auto position = outputById.find(id);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/animationClips", selector(id));
            continue;
        }
        if (!sameJsonTree(animationClipValue(*item, true),
                          animationClipValue(*position->second, true))) {
            reportChanged(losses, "$/animationClips", selector(id));
        }
    }
    for (const auto& [id, item] : outputById) {
        static_cast<void>(item);
        if (!sourceById.contains(id)) {
            reportOmitted(losses, "$/animationClips", selector(id));
        }
    }
}

void compareV4RequiredExtensionArrays(const std::vector<RequiredExtension>& source,
                                      const std::vector<RequiredExtension>& output,
                                      std::vector<ChartWriteLoss>& losses) {
    std::map<std::string, const RequiredExtension*, std::less<>> sourceById;
    for (const auto& item : source) {
        sourceById.emplace(item.id, &item);
    }
    std::map<std::string, const RequiredExtension*, std::less<>> outputById;
    for (const auto& item : output) {
        outputById.emplace(item.id, &item);
    }
    for (const auto& [id, item] : sourceById) {
        const auto position = outputById.find(id);
        if (position == outputById.end()) {
            reportOmitted(losses, "$/requiredExtensions", selector(id));
            continue;
        }
        if (item->version != position->second->version) {
            reportChanged(losses, "$/requiredExtensions", selector(id));
        }
    }
    for (const auto& [id, item] : outputById) {
        static_cast<void>(item);
        if (!sourceById.contains(id)) {
            reportOmitted(losses, "$/requiredExtensions", selector(id));
        }
    }
}

void compareV4AnimatorSources(const std::vector<AnimatorSource>& source,
                              const std::vector<AnimatorSource>& output,
                              std::vector<ChartWriteLoss>& losses) {
    const auto ownerKey = [](AnimatorOwnerKind kind, std::string_view id) {
        return std::string{kind == AnimatorOwnerKind::Template ? "t:" : "o:"} + std::string{id};
    };
    std::map<std::string, std::vector<std::string>> sourceGroups;
    for (const auto& record : source) {
        sourceGroups[ownerKey(record.ownerKind, record.ownerId)].push_back(
            json::serialize(v4AnimatorComponentValue(record.component)).value_or(std::string{}));
    }
    std::map<std::string, std::vector<std::string>> outputGroups;
    for (const auto& record : output) {
        outputGroups[ownerKey(record.ownerKind, record.ownerId)].push_back(
            json::serialize(v4AnimatorComponentValue(record.component)).value_or(std::string{}));
    }
    for (auto& [key, values] : sourceGroups) {
        std::ranges::sort(values);
    }
    for (auto& [key, values] : outputGroups) {
        std::ranges::sort(values);
    }
    for (const auto& [key, values] : sourceGroups) {
        const auto position = outputGroups.find(key);
        if (position == outputGroups.end()) {
            const auto templateOwner = key.starts_with("t:");
            addLoss(losses, templateOwner ? "$/templates" : "$/objects", selector(key.substr(2)),
                    ChartWriteLossKind::WriterNotFaithful, std::string{lossDetailFieldOmitted});
            continue;
        }
        if (values != position->second) {
            const auto templateOwner = key.starts_with("t:");
            addLoss(losses, templateOwner ? "$/templates" : "$/objects", selector(key.substr(2)),
                    ChartWriteLossKind::WriterNotFaithful, std::string{lossDetailValueChanged});
        }
    }
    for (const auto& [key, values] : outputGroups) {
        static_cast<void>(values);
        if (!sourceGroups.contains(key)) {
            const auto templateOwner = key.starts_with("t:");
            addLoss(losses, templateOwner ? "$/templates" : "$/objects", selector(key.substr(2)),
                    ChartWriteLossKind::WriterNotFaithful, std::string{lossDetailFieldOmitted});
        }
    }
}

void compareV4SourceDocuments(const ChartV4SourceDocument& source,
                              const ChartV4SourceDocument& output,
                              std::vector<ChartWriteLoss>& losses) {
    compareChartDocuments(source.legacyProjection, output.legacyProjection, losses);
    compareScalar(losses, "$", "chartId", source.chartId.value, output.chartId.value);
    compareOpaqueField(losses, "$", "extensions", source.extensions, output.extensions);
    compareV4ParameterArrays(source.parameters, output.parameters, losses);
    compareV4ImportArrays(source.animationTemplateImports, output.animationTemplateImports, losses);
    compareV4ClipArrays(source.animationClips, output.animationClips, losses);
    compareV4RequiredExtensionArrays(source.requiredExtensions, output.requiredExtensions, losses);
    compareV4AnimatorSources(source.animators, output.animators, losses);
}

[[nodiscard]] auto loadV4Error(const core::Diagnostics& diagnostics) -> core::Error {
    core::Error error{"chart.writer.source_invalid", "Chart v4 source does not load"};
    const auto& items = diagnostics.items();
    const auto firstError = std::ranges::find_if(items, [](const core::Diagnostic& diagnostic) {
        return diagnostic.severity() == core::DiagnosticSeverity::Error;
    });
    if (firstError != items.end()) {
        error.withContext("reader_code", std::string{firstError->code()});
        error.withContext("path", std::string{firstError->fieldPath()});
    }
    return error;
}

[[nodiscard]] auto writeV4Checked(const ChartV4SourceDocument& document,
                                  std::uint32_t targetVersion, const ChartLimits& limits,
                                  const detail::WriterTestHooks* hooks)
    -> core::Result<ChartWriteResult> {
    if (document.legacyProjection.version != 4 || targetVersion != 4) {
        return core::unexpected(v4TargetUnsupportedError(document, targetVersion));
    }
    auto parsed =
        json::parse(document.canonicalSource.canonicalText,
                    {limits.maxInputBytes, limits.maxNestingDepth, limits.maxStringBytes});
    if (!parsed) {
        return core::unexpected(
            core::Error{"chart.writer.source_invalid", "Chart v4 source JSON is invalid"}.withCause(
                std::move(parsed.error())));
    }
    try {
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeEncode);
        auto baseline = ChartV4Loader::load(document.canonicalSource.canonicalText, limits);
        if (!baseline.hasValue() || !baseline.document) {
            return core::unexpected(loadV4Error(baseline.diagnostics));
        }
        V4SourceEditor editor{document, *baseline.document, std::move(*parsed)};
        auto encoded = editor.encode();
        if (!encoded) {
            return core::unexpected(std::move(encoded.error()));
        }
        if (hooks != nullptr && hooks->afterEncode != nullptr) {
            hooks->afterEncode(hooks->context, encoded->value);
        }
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeSerialize);
        auto text = serializeCanonical(std::move(encoded->value), true);
        if (!text) {
            return core::unexpected(std::move(text.error()));
        }
        if (text->size() > limits.maxInputBytes) {
            return core::unexpected(
                limitExceededError("maxInputBytes", limits.maxInputBytes, text->size()));
        }
        runCheckpoint(hooks, detail::WriterCheckpoint::BeforeCompare);
        auto reread = ChartV4Loader::load(*text, limits);
        if (!reread.hasValue() || !reread.document) {
            core::Error error{"chart.writer.output_invalid",
                              "Writer output is not readable by the v4 Chart Reader"};
            const auto& items = reread.diagnostics.items();
            const auto firstError =
                std::ranges::find_if(items, [](const core::Diagnostic& diagnostic) {
                    return diagnostic.severity() == core::DiagnosticSeverity::Error;
                });
            if (firstError != items.end()) {
                error.withContext("reader_code", std::string{firstError->code()});
                error.withContext("path", std::string{firstError->fieldPath()});
            }
            return core::unexpected(std::move(error));
        }
        auto losses = std::move(encoded->losses);
        compareV4SourceDocuments(document, *reread.document, losses);
        if (losses.size() > limits.maxDiagnostics) {
            return core::unexpected(
                limitExceededError("maxDiagnostics", limits.maxDiagnostics, losses.size()));
        }
        sortAndDeduplicateLosses(losses);
        return ChartWriteResult{targetVersion, std::move(*text), std::move(losses)};
    } catch (const std::bad_alloc&) {
        return core::unexpected(
            core::Error{"chart.writer.allocation_failed", "Writer could not allocate its output"});
    } catch (const std::length_error&) {
        return core::unexpected(limitExceededError("length_error", 0, 0));
    } catch (const std::exception& exception) {
        return core::unexpected(core::Error{"chart.writer.unexpected_failure",
                                            "Writer failed with an unexpected exception"}
                                    .withContext("exception", exception.what()));
    } catch (...) {
        return core::unexpected(core::Error{"chart.writer.unexpected_failure",
                                            "Writer failed with an unexpected exception"});
    }
}

} // namespace

auto detail::writeV4Value(json::Value value, const ChartLimits& limits)
    -> core::Result<std::string> {
    static_cast<void>(limits);
    return serializeCanonical(std::move(value), true);
}

auto detail::writeCanonicalValue(json::Value value, const ChartLimits& limits)
    -> core::Result<std::string> {
    static_cast<void>(limits);
    return serializeCanonical(std::move(value));
}

auto ChartWriter::write(const ChartDocument& document) -> core::Result<std::string> {
    auto checked = writeCheckedV3(document, 3, {}, nullptr);
    if (!checked) {
        return core::unexpected(std::move(checked.error()));
    }
    if (!checked->losses.empty()) {
        return core::unexpected(
            core::Error{"chart.writer.fidelity_unknown",
                        "Chart document has a known loss and the unchecked entry cannot report it"}
                .withContext("path", lossLocator(checked->losses.front())));
    }
    return std::move(checked->text);
}

auto ChartWriter::write(const ChartDocument& document, std::uint32_t targetVersion,
                        const ChartLimits& limits) -> core::Result<ChartWriteResult> {
    return writeCheckedV3(document, targetVersion, limits, nullptr);
}

auto ChartWriter::write(const ChartV4SourceDocument& document, std::uint32_t targetVersion,
                        const ChartLimits& limits) -> core::Result<ChartWriteResult> {
    return writeV4Checked(document, targetVersion, limits, nullptr);
}

auto ChartWriter::writeCanonicalJson(std::string_view jsonText, const ChartLimits& limits)
    -> core::Result<std::string> {
    auto parsed = json::parse(
        jsonText, {limits.maxInputBytes, limits.maxNestingDepth, limits.maxStringBytes});
    if (!parsed) {
        return core::unexpected(
            core::Error{"chart.writer.source_invalid", "Chart source JSON is invalid"}.withCause(
                std::move(parsed.error())));
    }
    return detail::writeCanonicalValue(std::move(*parsed), limits);
}

auto ChartWriter::writeV4(const ChartV4SourceDocument& document, const ChartLimits& limits)
    -> core::Result<std::string> {
    auto parsed =
        json::parse(document.canonicalSource.canonicalText,
                    {limits.maxInputBytes, limits.maxNestingDepth, limits.maxStringBytes});
    if (!parsed) {
        return core::unexpected(
            core::Error{"chart.writer.source_invalid", "Chart v4 source JSON is invalid"}.withCause(
                std::move(parsed.error())));
    }
    return detail::writeV4Value(std::move(*parsed), limits);
}

auto ChartWriter::writeAnimationTemplate(const AnimationTemplateDocument& document,
                                         const ChartLimits& limits) -> core::Result<std::string> {
    Object root;
    Object application;
    application.emplace("blendMode",
                        json::Value{document.application.blendMode == AnimationBlendMode::Additive
                                        ? "additive"
                                        : "override"});
    application.emplace("coordinateSpace", json::Value{"local"});
    application.emplace(
        "fillMode",
        json::Value{document.application.fillMode == AnimationFillMode::Hold ? "hold" : "none"});
    if (document.application.iterations.infinite) {
        application.emplace("iterations", json::Value{"infinite"});
    } else {
        application.emplace("iterations",
                            json::Value{std::uint64_t{document.application.iterations.count}});
    }
    root.emplace("application", json::Value{std::move(application)});
    root.emplace("clip", animationClipValue(document.clip, false));

    auto extensions = opaqueValue(document.extensions);
    if (!extensions) {
        return core::unexpected(std::move(extensions.error()));
    }
    root.emplace("extensions", std::move(*extensions));
    root.emplace("format", json::Value{"cuexis.animation-template"});
    Object metadata;
    if (document.name) {
        metadata.emplace("name", json::Value{*document.name});
    }
    root.emplace("metadata", json::Value{std::move(metadata)});
    root.emplace("requiredExtensions", requiredExtensionsValue(document.requiredExtensions));
    root.emplace("templateId", json::Value{document.templateId});
    root.emplace("version", json::Value{std::uint64_t{1}});
    auto serialized = serializeCanonical(json::Value{std::move(root)});
    if (serialized && serialized->size() > limits.maxAnimationTemplateBytes) {
        return core::unexpected(core::Error{"cxt.budget.exceeded",
                                            "Canonical animation template exceeds the byte limit"});
    }
    return serialized;
}

#if defined(CUEXIS_CHART_WRITER_TEST_ACCESS)
auto detail::WriterTestAccess::write(const ChartDocument& document, std::uint32_t targetVersion,
                                     const ChartLimits& limits,
                                     const detail::WriterTestHooks& hooks)
    -> core::Result<ChartWriteResult> {
    return writeCheckedV3(document, targetVersion, limits, &hooks);
}

auto detail::WriterTestAccess::write(const ChartV4SourceDocument& document,
                                     std::uint32_t targetVersion, const ChartLimits& limits,
                                     const detail::WriterTestHooks& hooks)
    -> core::Result<ChartWriteResult> {
    return writeV4Checked(document, targetVersion, limits, &hooks);
}
#endif

} // namespace cuexis::chart
