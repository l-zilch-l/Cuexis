#include <cuexis/chart/chart_writer.hpp>

#include <cuexis/chart/chart_loader.hpp>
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
    const auto count = std::min(source.size(), output.size());
    for (std::size_t index = 0; index < count; ++index) {
        const auto itemPath = eventsPath + "/" + std::to_string(index);
        const auto& left = source[index];
        const auto& right = output[index];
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
    const auto count = std::min(source.size(), output.size());
    for (std::size_t index = 0; index < count; ++index) {
        const auto itemPath = eventsPath + "/" + std::to_string(index);
        const auto& left = source[index];
        const auto& right = output[index];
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
#endif

} // namespace cuexis::chart
