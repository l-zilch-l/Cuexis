#include <cuexis/chart/animation_template_loader.hpp>
#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/core/diagnostic.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/json/parse.hpp>

#include "chart_writer_internal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <new>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

[[nodiscard]] auto readFile(const std::filesystem::path& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        throw std::runtime_error{"Could not open Writer fixture: " + path.string()};
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

[[nodiscard]] auto fixture(std::string_view relative) -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests" / "fixtures" / "chart_format_update" /
           relative;
}

[[nodiscard]] auto checkedV4Text(const cuexis::chart::ChartV4SourceDocument& document)
    -> std::string {
    const auto written = cuexis::chart::ChartWriter::write(document, 4);
    if (!written) {
        throw std::runtime_error{
            std::string{"v4 checked write failed: "}.append(written.error().message())};
    }
    if (!written->losses.empty()) {
        throw std::runtime_error{"v4 checked write reported a known loss"};
    }
    return written->text;
}

} // namespace

TEST_CASE("Chart v4 canonical Writer round-trips and emits one LF", "[chart][v4][writer][cfu-c2]") {
    const auto loaded = cuexis::chart::ChartV4Loader::load(
        readFile(fixture("valid/chart_v4_cxt_template_binding.json")));
    REQUIRE(loaded.hasValue());

    const auto first = checkedV4Text(*loaded.document);
    REQUIRE_FALSE(first.empty());
    CHECK(first.back() == '\n');
    const bool hasSingleLfEnding = first.size() < 2 || first[first.size() - 2] != '\r';
    CHECK(hasSingleLfEnding);

    const auto reloaded = cuexis::chart::ChartV4Loader::load(first);
    REQUIRE(reloaded.hasValue());
    const auto second = checkedV4Text(*reloaded.document);
    CHECK(second == first);
}

TEST_CASE("Chart v4 canonical Writer sorts arrays and reduces Rational values",
          "[chart][v4][writer][cfu-c2]") {
    constexpr std::string_view source = R"({
      "objects":[],"extensions":{},"requiredExtensions":[],"behaviors":[],
      "animationClips":[],"animationTemplateImports":[],"templates":[],
      "parameters":[
        {"constraints":{},"default":1,"type":"number","id":"z.value"},
        {"constraints":{},"default":{"denominator":2,"numerator":2},
         "type":"rational","id":"a.value"}],
      "timing":{"stops":[],"tempoEvents":[],"defaultBpm":120,"offsetMs":-0.0},
      "metadata":{},"chartId":"019f0000-0000-7abc-8def-0000000004f0",
      "version":4,"format":"cuexis.chart"})";
    const auto loaded = cuexis::chart::ChartV4Loader::load(source);
    REQUIRE(loaded.hasValue());
    const auto written = checkedV4Text(*loaded.document);
    CHECK(written.find("\"id\": \"a.value\"") < written.find("\"id\": \"z.value\""));
    CHECK(written.find("\"denominator\": 1") != std::string::npos);
    CHECK(written.find("-0.0") == std::string::npos);
}

TEST_CASE("CXT canonical Writer round-trips deterministically", "[chart][cxt][writer][cfu-c2]") {
    const auto loaded = cuexis::chart::AnimationTemplateLoader::load(
        readFile(fixture("valid/templates/move-y.cxt")));
    REQUIRE(loaded.hasValue());
    const auto first = cuexis::chart::ChartWriter::writeAnimationTemplate(*loaded.document);
    REQUIRE(first.has_value());
    CHECK(first->back() == '\n');

    const auto reloaded = cuexis::chart::AnimationTemplateLoader::load(*first);
    REQUIRE(reloaded.hasValue());
    const auto second = cuexis::chart::ChartWriter::writeAnimationTemplate(*reloaded.document);
    REQUIRE(second.has_value());
    CHECK(*second == *first);
}

TEST_CASE("Chart and CXT canonical Writers match committed byte goldens",
          "[chart][writer][golden][cfu-c2]") {
    const auto chart = cuexis::chart::ChartV4Loader::load(
        readFile(fixture("valid/chart_v4_static_migration.json")));
    REQUIRE(chart.hasValue());
    const auto chartBytes = checkedV4Text(*chart.document);
    CHECK(chartBytes == readFile(fixture("golden/chart_v4_static_migration.canonical.json")));

    const auto cxt = cuexis::chart::AnimationTemplateLoader::load(
        readFile(fixture("valid/templates/move-y.cxt")));
    REQUIRE(cxt.hasValue());
    const auto cxtBytes = cuexis::chart::ChartWriter::writeAnimationTemplate(*cxt.document);
    REQUIRE(cxtBytes.has_value());
    CHECK(*cxtBytes == readFile(fixture("golden/move-y.canonical.cxt")));
}

TEST_CASE("Canonical Writer does not reinterpret Rational-like opaque extension data",
          "[chart][v4][writer][extension][cfu-c2]") {
    constexpr std::string_view source = R"({
      "format":"cuexis.chart","version":4,
      "chartId":"019f0000-0000-7abc-8def-0000000004f8",
      "metadata":{},
      "timing":{"offsetMs":0,"defaultBpm":120,"tempoEvents":[],"stops":[]},
      "parameters":[{"id":"ratio","type":"rational",
        "default":{"numerator":2,"denominator":4},"constraints":{}}],
      "templates":[],"behaviors":[],"animationTemplateImports":[],
      "animationClips":[],"objects":[],"requiredExtensions":[],
      "extensions":{"org.example":{"rationalLike":{"numerator":2,"denominator":4}}}
    })";
    const auto loaded = cuexis::chart::ChartV4Loader::load(source);
    REQUIRE(loaded.hasValue());
    const auto written = checkedV4Text(*loaded.document);
    CHECK(written.find("\"denominator\": 4") != std::string::npos);
    CHECK(written.find("\"numerator\": 2") != std::string::npos);
    CHECK(written.find("\"denominator\": 2") != std::string::npos);
    CHECK(written.find("\"numerator\": 1") != std::string::npos);
}

namespace {

using cuexis::chart::ChartWriteLossKind;
using cuexis::chart::detail::WriterCheckpoint;
using cuexis::chart::detail::WriterTestAccess;
using cuexis::chart::detail::WriterTestHooks;

using cuexis::chart::AnimatorComponent;
using cuexis::chart::AnimatorOwnerKind;
using cuexis::chart::AnimatorSource;
using cuexis::chart::ChartParameterInput;
using cuexis::chart::ChartParameterType;
using cuexis::chart::ChartTemplate;
using cuexis::chart::ChartTemplateId;
using cuexis::chart::ChartV4Loader;
using cuexis::chart::ChartV4Resolver;
using cuexis::chart::ChartV4SourceDocument;

[[nodiscard]] auto diagnosticsSummary(const cuexis::core::Diagnostics& diagnostics) -> std::string {
    std::string result;
    for (const auto& item : diagnostics.items()) {
        result += std::string{item.code()} + " @ " + std::string{item.fieldPath()} + "; ";
    }
    return result;
}

[[nodiscard]] auto loadV4Document(std::string_view text) -> ChartV4SourceDocument {
    const auto loaded = ChartV4Loader::load(text);
    if (!loaded.hasValue()) {
        throw std::runtime_error("v4 load failed: " + diagnosticsSummary(loaded.diagnostics));
    }
    return *loaded.document;
}

[[nodiscard]] auto loadV4Fixture(std::string_view relative) -> ChartV4SourceDocument {
    return loadV4Document(readFile(fixture(relative)));
}

[[nodiscard]] auto parseJson(const std::string& text) -> cuexis::json::Value {
    const auto parsed = cuexis::json::parse(
        text, cuexis::json::ParseLimits{text.size() + 1U, 128U, 8U * 1024U * 1024U});
    REQUIRE(parsed.has_value());
    return *parsed;
}

[[nodiscard]] auto domOwner(const cuexis::json::Value& root, std::string_view arrayName,
                            std::string_view id) -> const cuexis::json::Value* {
    const auto* ownersValue = root.find(arrayName);
    const auto* owners = ownersValue != nullptr ? ownersValue->array() : nullptr;
    if (owners == nullptr) {
        return nullptr;
    }
    for (const auto& item : *owners) {
        const auto* idValue = item.find("id");
        const auto* value = idValue != nullptr ? idValue->string() : nullptr;
        if (value != nullptr && *value == id) {
            return &item;
        }
    }
    return nullptr;
}

[[nodiscard]] auto stringField(const cuexis::json::Value& value, std::string_view key)
    -> std::string {
    const auto* field = value.find(key);
    const auto* text = field != nullptr ? field->string() : nullptr;
    return text != nullptr ? *text : std::string{};
}

[[nodiscard]] auto valueNumber(const cuexis::json::Value& value) -> double {
    if (const auto* number = value.number(); number != nullptr) {
        return *number;
    }
    if (const auto* integer = value.signedInteger(); integer != nullptr) {
        return static_cast<double>(*integer);
    }
    if (const auto* integer = value.unsignedInteger(); integer != nullptr) {
        return static_cast<double>(*integer);
    }
    throw std::runtime_error("JSON value is not numeric");
}

[[nodiscard]] auto arrayNumber(const cuexis::json::Value& array, std::size_t index) -> double {
    const auto* items = array.array();
    REQUIRE(items != nullptr);
    REQUIRE(index < items->size());
    return valueNumber((*items)[index]);
}

[[nodiscard]] auto firstLayerId(const cuexis::json::Value& animatorComponent) -> std::string {
    const auto* layers = animatorComponent.find("layers");
    const auto* array = layers != nullptr ? layers->array() : nullptr;
    if (array == nullptr || array->empty()) {
        return {};
    }
    return stringField((*array)[0], "layerId");
}

[[nodiscard]] auto hasDiagnosticCode(const cuexis::core::Diagnostics& diagnostics,
                                     std::string_view code) -> bool {
    for (const auto& item : diagnostics.items()) {
        if (item.code() == code) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] auto resolveLayerIds(const ChartV4SourceDocument& document, std::string_view objectId)
    -> std::vector<std::string> {
    const auto resolved = ChartV4Resolver::resolve(document);
    REQUIRE(resolved.hasValue());
    for (const auto& object : resolved.artifact->animationProgram.objects) {
        if (object.objectId.value != objectId) {
            continue;
        }
        std::vector<std::string> ids;
        for (const auto& layer : object.layers) {
            if (const auto* id = std::get_if<std::string>(&layer.identity); id != nullptr) {
                ids.push_back(*id);
            }
        }
        return ids;
    }
    return {};
}

[[nodiscard]] auto resolveLayerIdsText(const std::string& text, std::string_view objectId)
    -> std::vector<std::string> {
    return resolveLayerIds(loadV4Document(text), objectId);
}
[[nodiscard]] auto resolvedObjectPosition(const ChartV4SourceDocument& document,
                                          std::string_view objectId,
                                          std::span<const ChartParameterInput> parameters = {})
    -> cuexis::core::Vec3 {
    const auto resolved = ChartV4Resolver::resolve(document, parameters);
    REQUIRE(resolved.hasValue());
    for (const auto& object : resolved.artifact->document.chart.objects) {
        if (object.id.value == objectId) {
            REQUIRE(object.components.transform.has_value());
            return object.components.transform->position;
        }
    }
    throw std::runtime_error("Resolved chart does not contain the requested object");
}

[[nodiscard]] auto animatorWithLayer(const AnimatorComponent& component, std::string layerId)
    -> AnimatorComponent {
    auto copy = component;
    REQUIRE(!copy.layers.empty());
    copy.layers[0].layerId = std::move(layerId);
    return copy;
}

[[nodiscard]] auto resolvedObjectPositionText(const std::string& text, std::string_view objectId,
                                              std::span<const ChartParameterInput> parameters = {})
    -> cuexis::core::Vec3 {
    return resolvedObjectPosition(loadV4Document(text), objectId, parameters);
}
struct ParentChildAnimatorSetup final {
    ChartV4SourceDocument document;
    std::string parentId;
    std::string childId{"019f0000-0000-7abc-8def-000000000483"};
    std::string objectId;
    AnimatorComponent baseAnimator;
};

[[nodiscard]] auto makeParentChildAnimatorSetup() -> ParentChildAnimatorSetup {
    ParentChildAnimatorSetup setup;
    setup.document = loadV4Fixture("valid/chart_v4_template_animator.json");
    REQUIRE(setup.document.legacyProjection.templates.size() == 1);
    REQUIRE(setup.document.legacyProjection.objects.size() == 1);
    REQUIRE(setup.document.animators.size() == 1);
    setup.parentId = setup.document.legacyProjection.templates[0].id.value;
    setup.objectId = setup.document.legacyProjection.objects[0].id.value;
    setup.baseAnimator = setup.document.animators[0].component;
    setup.document.animators.clear();
    ChartTemplate child;
    child.id = ChartTemplateId{setup.childId};
    child.name = "child";
    child.extends = ChartTemplateId{setup.parentId};
    child.prototype = setup.document.legacyProjection.templates[0].prototype;
    setup.document.legacyProjection.templates.push_back(child);
    setup.document.legacyProjection.objects[0].sourceTemplate = ChartTemplateId{setup.childId};
    return setup;
}

constexpr std::string_view kP5AnimatorSequenceSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-000000000490",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-000000000491", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}},
    {"id": "019f0000-0000-7abc-8def-000000000492", "name": "child",
     "extends": {"domain": "template", "id": "019f0000-0000-7abc-8def-000000000491"},
     "patch": [
       {"op": "add", "path": "/components/cuexis.animator",
        "value": {"version": 1, "templateBindings": [], "layers": [
          {"layerId": "layer.child", "priority": 20, "weight": 1,
           "propertyMask": {"properties": ["transform.scale"], "prefixes": []},
           "blendGroups": [{"groupId": "group.template-pulse", "mode": "override",
             "weight": 1, "instances": [{"instanceId": "instance.template-pulse",
               "clip": {"domain": "animation", "id": "animation.template-pulse"},
               "startBeat": {"numerator": 0, "denominator": 1}, "iterations": "infinite",
               "fillMode": "none", "weight": 1,
               "propertyMask": {"properties": ["transform.scale"], "prefixes": []}}]}]}]}},
       {"op": "replace", "path": "/components/cuexis.animator",
        "value": {"version": 1, "templateBindings": [], "layers": [
          {"layerId": "layer.parent", "priority": 20, "weight": 1,
           "propertyMask": {"properties": ["transform.scale"], "prefixes": []},
           "blendGroups": [{"groupId": "group.template-pulse", "mode": "override",
             "weight": 1, "instances": [{"instanceId": "instance.template-pulse",
               "clip": {"domain": "animation", "id": "animation.template-pulse"},
               "startBeat": {"numerator": 0, "denominator": 1}, "iterations": "infinite",
               "fillMode": "none", "weight": 1,
               "propertyMask": {"properties": ["transform.scale"], "prefixes": []}}]}]}]}}
     ], "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [],
  "animationClips": [{"id": "animation.template-pulse", "version": 1,
    "durationBeats": {"numerator": 2, "denominator": 1},
    "tracks": [{"property": "transform.scale", "segments": [
      {"startBeat": {"numerator": 0, "denominator": 1},
       "durationBeats": {"numerator": 2, "denominator": 1},
       "startValue": [1, 1, 1], "endValue": [1.2, 1.2, 1.2],
       "startSlope": 0, "endSlope": 0}]}], "stepTracks": []}],
  "objects": [{"id": "019f0000-0000-7abc-8def-000000000493", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-000000000492"},
    "overrides": [], "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kP5AnimatorDanglingSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004d0",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-0000000004d1", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}},
    {"id": "019f0000-0000-7abc-8def-0000000004d2", "name": "child",
     "extends": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004d1"},
     "patch": [
       {"op": "replace", "path": "/components/cuexis.animator",
        "value": {"version": 1, "templateBindings": [], "layers": [
          {"layerId": "layer.parent", "priority": 20, "weight": 1,
           "propertyMask": {"properties": ["transform.scale"], "prefixes": []},
           "blendGroups": [{"groupId": "group.template-pulse", "mode": "override",
             "weight": 1, "instances": [{"instanceId": "instance.template-pulse",
               "clip": {"domain": "animation", "id": "animation.template-pulse"},
               "startBeat": {"numerator": 0, "denominator": 1}, "iterations": "infinite",
               "fillMode": "none", "weight": 1,
               "propertyMask": {"properties": ["transform.scale"], "prefixes": []}}]}]}]}}
     ], "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [],
  "animationClips": [{"id": "animation.template-pulse", "version": 1,
    "durationBeats": {"numerator": 2, "denominator": 1},
    "tracks": [{"property": "transform.scale", "segments": [
      {"startBeat": {"numerator": 0, "denominator": 1},
       "durationBeats": {"numerator": 2, "denominator": 1},
       "startValue": [1, 1, 1], "endValue": [1.2, 1.2, 1.2],
       "startSlope": 0, "endSlope": 0}]}], "stepTracks": []}],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004d3", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004d2"},
    "overrides": [], "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kOwnerAnimatorSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004c8",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [], "templates": [], "behaviors": [],
  "animationTemplateImports": [], "animationClips": [],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004c9", "name": "direct",
    "parent": null,
    "components": {"cuexis.transform": {"version": 1,
      "position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
      "cuexis.animator": {"version": 1, "templateBindings": [], "layers": []}},
    "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kParameterizedParentSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004b0",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [{"id": "y", "type": "number", "default": 0, "constraints": {}}],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-0000000004b2", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, {"parameter": {"domain": "chart-parameter", "id": "y"}}, 0],
       "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [], "animationClips": [],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004b3", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004b2"},
    "overrides": [], "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kParameterizedOverrideSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004b4",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [{"id": "y", "type": "number", "default": 0, "constraints": {}}],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-0000000004b6", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, {"parameter": {"domain": "chart-parameter", "id": "y"}}, 0],
       "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [], "animationClips": [],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004b7", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004b6"},
    "overrides": [{"op": "replace", "path": "/components/cuexis.transform/position",
      "value": [0, {"parameter": {"domain": "chart-parameter", "id": "y"}}, 3]}],
    "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kParameterizedInvalidPathSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004b8",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [{"id": "y", "type": "number", "default": 0, "constraints": {}}],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-0000000004ba", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, {"parameter": {"domain": "chart-parameter", "id": "y"}}, 0],
       "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [], "animationClips": [],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004bb", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004ba"},
    "overrides": [{"op": "replace", "path": "/components/cuexis.transform/position/0",
      "value": 5}],
    "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kParameterizedLiteralSource = R"json({
  "format": "cuexis.chart", "version": 4,
  "chartId": "019f0000-0000-7abc-8def-0000000004bc",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
  "parameters": [{"id": "y", "type": "number", "default": 0, "constraints": {}}],
  "templates": [
    {"id": "019f0000-0000-7abc-8def-0000000004be", "name": "parent", "extends": null,
     "prototype": {"components": {"cuexis.transform": {"version": 1,
       "position": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}}},
     "extensions": {}}
  ],
  "behaviors": [], "animationTemplateImports": [], "animationClips": [],
  "objects": [{"id": "019f0000-0000-7abc-8def-0000000004bf", "name": "instance",
    "parent": null,
    "template": {"domain": "template", "id": "019f0000-0000-7abc-8def-0000000004be"},
    "overrides": [], "extensions": {}}],
  "requiredExtensions": [], "extensions": {}
})json";

constexpr std::string_view kCheckedWriterSource = R"json({
  "format": "cuexis.chart",
  "version": 3,
  "chartId": "019b0000-0000-7abc-8def-000000000001",
  "metadata": {"name": "writer-fixture", "a~/b": "escaped-key"},
  "timing": {
    "offsetMs": 0,
    "defaultBpm": 120,
    "tempoEvents": [{
      "startBeat": {"numerator": 0, "denominator": 1},
      "durationBeats": {"numerator": 1, "denominator": 1},
      "startBpm": 120,
      "endBpm": 150,
      "startSlope": 0,
      "endSlope": 0
    }],
    "stops": [{"beat": {"numerator": 2, "denominator": 1}, "durationMs": 125}]
  },
  "camera": {
    "type": "perspective",
    "fovY": 60,
    "near": 0.1,
    "far": 1000,
    "pitch": -15,
    "yaw": 0,
    "roll": 0,
    "defaultTransform": {"position": [0, 5, -10]}
  },
  "templates": [
    {
      "id": "019b0000-0000-7abc-8def-000000000020",
      "name": "root",
      "extends": null,
      "prototype": {"components": {
        "cuexis.transform": {"version": 1, "position": [0, 0, 0],
                             "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
        "cuexis.element": {"version": 1}
      }},
      "extensions": {}
    },
    {
      "id": "019b0000-0000-7abc-8def-000000000022",
      "name": "child",
      "extends": {"domain": "template", "id": "019b0000-0000-7abc-8def-000000000020"},
      "patch": [{
        "op": "replace",
        "path": "/components/cuexis.transform",
        "value": {"version": 1, "position": [0, 0, 0],
                  "rotation": [0, 0, 0, 1], "scale": [1, 1, 2]}
      }],
      "extensions": {}
    }
  ],
  "behaviors": [{
    "id": "behavior.move",
    "type": "behavior.event",
    "version": 1,
    "events": [{
      "property": "transform.position.x",
      "startBeat": {"numerator": 0, "denominator": 1},
      "durationBeats": {"numerator": 1, "denominator": 1},
      "startValue": 0,
      "endValue": 10,
      "startSlope": 0,
      "endSlope": 0
    }],
    "stepEvents": [{
      "property": "render.visible",
      "beat": {"numerator": 2, "denominator": 1},
      "value": false
    }]
  }],
  "objects": [
    {
      "id": "019b0000-0000-7abc-8def-000000000010",
      "name": "note_instance",
      "parent": null,
      "template": {"domain": "template", "id": "019b0000-0000-7abc-8def-000000000022"},
      "overrides": [{
        "op": "replace",
        "path": "/components/cuexis.transform/position",
        "value": [1, 0, 0]
      }],
      "extensions": {}
    },
    {
      "id": "019b0000-0000-7abc-8def-000000000011",
      "name": "direct",
      "parent": null,
      "components": {
        "cuexis.transform": {"version": 1, "position": [0, 1, 0],
                             "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]},
        "cuexis.behavior": {"version": 1,
                            "behavior": {"domain": "behavior", "id": "behavior.move"}}
      },
      "extensions": {}
    }
  ],
  "requiredExtensions": [],
  "extensions": {}
})json";

constexpr std::string_view kInstanceId = "019b0000-0000-7abc-8def-000000000010";
constexpr std::string_view kDirectId = "019b0000-0000-7abc-8def-000000000011";

struct AfterEncodeState final {
    std::string objectId;
    std::string metadataKey;
    bool removeAllNames{};
};

void removeObjectName(void* context, cuexis::json::Value& root) {
    auto* state = static_cast<AfterEncodeState*>(context);
    auto* objects = root.find("objects");
    if (objects == nullptr || objects->array() == nullptr) {
        return;
    }
    for (auto& item : *objects->array()) {
        auto* object = item.object();
        if (object == nullptr) {
            continue;
        }
        const auto idPosition = object->find("id");
        if (idPosition == object->end() || idPosition->second.string() == nullptr) {
            continue;
        }
        if (state->removeAllNames || *idPosition->second.string() == state->objectId) {
            object->erase(std::string{"name"});
        }
    }
}

void removeMetadataKey(void* context, cuexis::json::Value& root) {
    auto* state = static_cast<AfterEncodeState*>(context);
    auto* metadata = root.find("metadata");
    if (metadata == nullptr || metadata->object() == nullptr) {
        return;
    }
    metadata->object()->erase(state->metadataKey);
}

struct CheckpointState final {
    WriterCheckpoint trigger{WriterCheckpoint::BeforeEncode};
    int mode{};
    bool fired{};
};

void throwAtCheckpoint(void* context, WriterCheckpoint checkpoint) {
    auto* state = static_cast<CheckpointState*>(context);
    if (checkpoint != state->trigger) {
        return;
    }
    state->fired = true;
    if (state->mode == 0) {
        throw std::bad_alloc{};
    }
    if (state->mode == 1) {
        throw std::length_error{"writer checkpoint"};
    }
    throw std::runtime_error{"writer checkpoint"};
}

[[nodiscard]] auto hasContextValue(const cuexis::core::Error& error, std::string_view key,
                                   std::string_view value) -> bool {
    return std::any_of(error.context().begin(), error.context().end(),
                       [&](const cuexis::core::ErrorContext& item) {
                           return item.key == key && item.value == value;
                       });
}

[[nodiscard]] auto findObject(const cuexis::chart::ChartDocument& document, std::string_view id)
    -> const cuexis::chart::ChartObject* {
    const auto position = std::find_if(
        document.objects.begin(), document.objects.end(),
        [id](const cuexis::chart::ChartObject& object) { return object.id.value == id; });
    return position == document.objects.end() ? nullptr : &*position;
}

[[nodiscard]] auto findTemplate(const cuexis::chart::ChartDocument& document, std::string_view id)
    -> const cuexis::chart::ChartTemplate* {
    const auto position = std::find_if(
        document.templates.begin(), document.templates.end(),
        [id](const cuexis::chart::ChartTemplate& item) { return item.id.value == id; });
    return position == document.templates.end() ? nullptr : &*position;
}

[[nodiscard]] auto findBehavior(const cuexis::chart::ChartDocument& document, std::string_view id)
    -> const cuexis::chart::ChartBehavior* {
    const auto position = std::find_if(
        document.behaviors.begin(), document.behaviors.end(),
        [id](const cuexis::chart::ChartBehavior& item) { return item.id.value == id; });
    return position == document.behaviors.end() ? nullptr : &*position;
}

} // namespace

TEST_CASE("rr_chart_write", "[chart][writer][rr]") {
    using cuexis::chart::ChartLoader;
    using cuexis::chart::ChartWriter;

    SECTION("P5-01 checked v3 write round-trips typed content without loss") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());

        const auto written = ChartWriter::write(*loaded.document, 3);
        REQUIRE(written.has_value());
        CHECK(written->targetVersion == 3);
        CHECK(written->losses.empty());
        REQUIRE_FALSE(written->text.empty());
        CHECK(written->text.back() == '\n');

        const auto reloaded = ChartLoader::load(written->text);
        REQUIRE(reloaded.hasValue());
        const auto& document = *reloaded.document;
        CHECK(document.version == 3);
        CHECK(document.chartId == loaded.document->chartId);
        REQUIRE(document.timing.tempoEvents.size() == 1);
        CHECK(document.timing.tempoEvents[0].startBpm == 120.0);
        CHECK(document.timing.tempoEvents[0].endBpm == 150.0);
        REQUIRE(document.timing.stops.size() == 1);
        CHECK(document.timing.stops[0].durationMs == 125.0);

        REQUIRE(document.templates.size() == 2);
        const auto* child = findTemplate(document, "019b0000-0000-7abc-8def-000000000022");
        REQUIRE(child != nullptr);
        REQUIRE(child->extends.has_value());
        CHECK(child->extends->value == "019b0000-0000-7abc-8def-000000000020");
        REQUIRE(child->prototype.transform.has_value());
        CHECK(child->prototype.transform->scale.z == 2.0F);

        REQUIRE(document.objects.size() == 2);
        const auto* instance = findObject(document, kInstanceId);
        REQUIRE(instance != nullptr);
        REQUIRE(instance->sourceTemplate.has_value());
        CHECK(instance->sourceTemplate->value == "019b0000-0000-7abc-8def-000000000022");
        REQUIRE(instance->components.transform.has_value());
        CHECK(instance->components.transform->position.x == 1.0F);
        CHECK(instance->components.transform->scale.z == 2.0F);
        const auto* direct = findObject(document, kDirectId);
        REQUIRE(direct != nullptr);
        CHECK(direct->components.behavior.has_value());
        CHECK_FALSE(direct->sourceTemplate.has_value());

        const auto* behavior = findBehavior(document, "behavior.move");
        REQUIRE(behavior != nullptr);
        REQUIRE(behavior->events.size() == 1);
        CHECK(behavior->events[0].endValue == cuexis::chart::BehaviorValue{10.0});
        REQUIRE(behavior->stepEvents.size() == 1);

        CHECK(document.metadata.data.canonicalText.find("\"a~/b\"") != std::string::npos);
        REQUIRE(document.camera.defaultTransform.has_value());
        CHECK(document.camera.defaultTransform->position.y == 5.0F);
    }

    SECTION("P5-01 v3 document cannot target another version") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        const auto rejected = ChartWriter::write(*loaded.document, 4);
        REQUIRE_FALSE(rejected.has_value());
        CHECK(rejected.error().code() == "chart.writer.target_unsupported");
        CHECK(hasContextValue(rejected.error(), "source_version", "3"));
        CHECK(hasContextValue(rejected.error(), "target_version", "4"));
    }

    SECTION("P5-03 afterEncode name loss is reported while the text stays readable") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        AfterEncodeState state{.objectId = std::string{kDirectId}};
        const WriterTestHooks hooks{&state, &removeObjectName, nullptr};
        const auto written = WriterTestAccess::write(*loaded.document, 3, {}, hooks);
        REQUIRE(written.has_value());
        REQUIRE(written->losses.size() == 1);
        CHECK(written->losses[0].objectOrPath == "$/objects/@019b0000-0000-7abc-8def-000000000011");
        CHECK(written->losses[0].field == "name");
        CHECK(written->losses[0].kind == ChartWriteLossKind::WriterNotFaithful);
        CHECK(written->losses[0].detail == "field_omitted");
        CHECK(ChartLoader::load(written->text).hasValue());
    }

    SECTION("P5-03 loss retains the unescaped source key for later ~0/~1 composition") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        AfterEncodeState state{.metadataKey = "a~/b"};
        const WriterTestHooks hooks{&state, &removeMetadataKey, nullptr};
        const auto written = WriterTestAccess::write(*loaded.document, 3, {}, hooks);
        REQUIRE(written.has_value());
        REQUIRE(written->losses.size() == 1);
        CHECK(written->losses[0].objectOrPath == "$/metadata");
        CHECK(written->losses[0].field == "a~/b");
        CHECK(written->losses[0].kind == ChartWriteLossKind::WriterNotFaithful);
        CHECK(written->losses[0].detail == "field_omitted");
    }

    SECTION("P5-04 checkpoint exceptions map to stable Writer codes") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        const std::array checkpoints{WriterCheckpoint::BeforeEncode,
                                     WriterCheckpoint::BeforeSerialize,
                                     WriterCheckpoint::BeforeCompare};
        for (const auto checkpoint : checkpoints) {
            for (int mode = 0; mode < 3; ++mode) {
                CAPTURE(static_cast<int>(checkpoint), mode);
                CheckpointState state{.trigger = checkpoint, .mode = mode};
                const WriterTestHooks hooks{&state, nullptr, &throwAtCheckpoint};
                const auto failed = WriterTestAccess::write(*loaded.document, 3, {}, hooks);
                CHECK(state.fired);
                REQUIRE_FALSE(failed.has_value());
                if (mode == 0) {
                    CHECK(failed.error().code() == "chart.writer.allocation_failed");
                } else if (mode == 1) {
                    CHECK(failed.error().code() == "chart.writer.limit_exceeded");
                } else {
                    CHECK(failed.error().code() == "chart.writer.unexpected_failure");
                }
                const auto recovered = ChartWriter::write(*loaded.document, 3);
                REQUIRE(recovered.has_value());
                CHECK(recovered->losses.empty());
            }
        }
    }

    SECTION("P5-04 output byte budget uses maxInputBytes") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        cuexis::chart::ChartLimits limits;
        limits.maxInputBytes = 1;
        const auto failed = ChartWriter::write(*loaded.document, 3, limits);
        REQUIRE_FALSE(failed.has_value());
        CHECK(failed.error().code() == "chart.writer.limit_exceeded");
        CHECK(hasContextValue(failed.error(), "limit", "maxInputBytes"));

        const auto recovered = ChartWriter::write(*loaded.document, 3);
        REQUIRE(recovered.has_value());
        CHECK(recovered->losses.empty());
    }

    SECTION("P5-04 loss budget fails instead of returning a truncated list") {
        const auto loaded = ChartLoader::load(kCheckedWriterSource);
        REQUIRE(loaded.hasValue());
        AfterEncodeState state{.removeAllNames = true};
        const WriterTestHooks hooks{&state, &removeObjectName, nullptr};
        cuexis::chart::ChartLimits limits;
        limits.maxDiagnostics = 1;
        const auto failed = WriterTestAccess::write(*loaded.document, 3, limits, hooks);
        REQUIRE_FALSE(failed.has_value());
        CHECK(failed.error().code() == "chart.writer.limit_exceeded");
        CHECK(hasContextValue(failed.error(), "limit", "maxDiagnostics"));

        const auto reported = WriterTestAccess::write(*loaded.document, 3, {}, hooks);
        REQUIRE(reported.has_value());
        CHECK(reported->losses.size() == 2);
        CHECK(ChartLoader::load(reported->text).hasValue());
    }

    SECTION("P5-02 v4 typed edits preserve authoring data and match unedited canonical bytes") {
        const auto sourceText = readFile(fixture("valid/chart_v4_cxt_template_binding.json"));
        const auto unedited = loadV4Document(sourceText);
        const auto checkedIdentity = ChartWriter::write(unedited, 4);
        REQUIRE(checkedIdentity.has_value());
        CHECK(checkedIdentity->losses.empty());
        // The transitional public writeV4 entry is gone; its normal form is retained as the
        // private detail::writeV4Value helper that the v4 Resolver also consumes.
        const auto legacyNormalForm =
            cuexis::chart::detail::writeV4Value(parseJson(unedited.canonicalSource.canonicalText));
        REQUIRE(legacyNormalForm.has_value());
        CHECK(checkedIdentity->text == *legacyNormalForm);

        auto edited = loadV4Document(sourceText);
        edited.legacyProjection.timing.defaultBpm = 150.0;
        REQUIRE(edited.animationTemplateImports.size() == 1);
        edited.animationTemplateImports[0].source = "templates/alternate.cxt";
        const auto written = ChartWriter::write(edited, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto reloaded = ChartV4Loader::load(written->text);
        REQUIRE(reloaded.hasValue());
        CHECK(reloaded.document->legacyProjection.timing.defaultBpm == 150.0);
        REQUIRE(reloaded.document->animationTemplateImports.size() == 1);
        CHECK(reloaded.document->animationTemplateImports[0].source == "templates/alternate.cxt");
        const auto dom = parseJson(written->text);
        const auto* imports = dom.find("animationTemplateImports");
        REQUIRE((imports != nullptr && imports->array() != nullptr));
        REQUIRE(imports->array()->size() == 1);
        CHECK(stringField((*imports->array())[0], "source") == "templates/alternate.cxt");
    }

    SECTION("P5-02 opaque rationalLike extension bytes survive a v4 typed edit") {
        constexpr std::string_view opaqueSource = R"json({
          "format": "cuexis.chart", "version": 4,
          "chartId": "019f0000-0000-7abc-8def-0000000004c0",
          "metadata": {},
          "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
          "camera": {"type": "perspective", "fovY": 60, "near": 0.1, "far": 1000},
          "parameters": [], "templates": [], "behaviors": [],
          "animationTemplateImports": [], "animationClips": [], "objects": [],
          "requiredExtensions": [],
          "extensions": {"org.example": {"rationalLike": {"numerator": 2, "denominator": 4}}}
        })json";
        auto document = loadV4Document(opaqueSource);
        document.legacyProjection.timing.defaultBpm = 150.0;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto reloaded = ChartV4Loader::load(written->text);
        REQUIRE(reloaded.hasValue());
        CHECK(reloaded.document->extensions.canonicalText.find("\"numerator\":2") !=
              std::string::npos);
        CHECK(reloaded.document->extensions.canonicalText.find("\"denominator\":4") !=
              std::string::npos);
        CHECK(reloaded.document->extensions.canonicalText.find("\"denominator\":2") ==
              std::string::npos);
        const auto dom = parseJson(written->text);
        const auto* extensions = dom.find("extensions");
        REQUIRE(extensions != nullptr);
        const auto* example = extensions->find("org.example");
        REQUIRE(example != nullptr);
        const auto* rationalLike = example->find("rationalLike");
        REQUIRE(rationalLike != nullptr);
        const auto* numeratorValue = rationalLike->find("numerator");
        REQUIRE(numeratorValue != nullptr);
        CHECK(valueNumber(*numeratorValue) == 2.0);
    }

    SECTION("P5-05 child Animator add emits an add patch and resolves one child layer") {
        auto setup = makeParentChildAnimatorSetup();
        setup.document.animators.push_back(
            AnimatorSource{AnimatorOwnerKind::Template, setup.childId,
                           animatorWithLayer(setup.baseAnimator, "layer.child"), ""});
        const auto written = ChartWriter::write(setup.document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* child = domOwner(dom, "templates", setup.childId);
        REQUIRE(child != nullptr);
        const auto* patches = child->find("patch");
        REQUIRE((patches != nullptr && patches->array() != nullptr));
        REQUIRE(patches->array()->size() == 1);
        const auto& patch = (*patches->array())[0];
        CHECK(stringField(patch, "op") == "add");
        CHECK(stringField(patch, "path") == "/components/cuexis.animator");
        const auto* value = patch.find("value");
        REQUIRE(value != nullptr);
        CHECK(firstLayerId(*value) == "layer.child");
        CHECK(resolveLayerIdsText(written->text, setup.objectId) ==
              std::vector<std::string>{"layer.child"});
    }

    SECTION("P5-05 object Animator add emits an add override and resolves one instance layer") {
        auto setup = makeParentChildAnimatorSetup();
        setup.document.animators.push_back(
            AnimatorSource{AnimatorOwnerKind::Object, setup.objectId,
                           animatorWithLayer(setup.baseAnimator, "layer.instance"), ""});
        const auto written = ChartWriter::write(setup.document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* object = domOwner(dom, "objects", setup.objectId);
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 1);
        const auto& patch = (*overrides->array())[0];
        CHECK(stringField(patch, "op") == "add");
        const auto* value = patch.find("value");
        REQUIRE(value != nullptr);
        CHECK(firstLayerId(*value) == "layer.instance");
        CHECK(resolveLayerIdsText(written->text, setup.objectId) ==
              std::vector<std::string>{"layer.instance"});
    }

    SECTION("P5-05 parent plus child plus object adds become replace patches") {
        auto setup = makeParentChildAnimatorSetup();
        setup.document.animators.push_back(
            AnimatorSource{AnimatorOwnerKind::Template, setup.parentId,
                           animatorWithLayer(setup.baseAnimator, "layer.parent"), ""});
        setup.document.animators.push_back(
            AnimatorSource{AnimatorOwnerKind::Template, setup.childId,
                           animatorWithLayer(setup.baseAnimator, "layer.child"), ""});
        setup.document.animators.push_back(
            AnimatorSource{AnimatorOwnerKind::Object, setup.objectId,
                           animatorWithLayer(setup.baseAnimator, "layer.instance"), ""});
        const auto written = ChartWriter::write(setup.document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* parent = domOwner(dom, "templates", setup.parentId);
        REQUIRE(parent != nullptr);
        const auto* parentPrototype = parent->find("prototype");
        REQUIRE(parentPrototype != nullptr);
        const auto* parentComponents = parentPrototype->find("components");
        REQUIRE(parentComponents != nullptr);
        const auto* parentAnimator = parentComponents->find("cuexis.animator");
        REQUIRE(parentAnimator != nullptr);
        CHECK(firstLayerId(*parentAnimator) == "layer.parent");
        const auto* child = domOwner(dom, "templates", setup.childId);
        REQUIRE(child != nullptr);
        const auto* childPatches = child->find("patch");
        REQUIRE((childPatches != nullptr && childPatches->array() != nullptr));
        REQUIRE(childPatches->array()->size() == 1);
        CHECK(stringField((*childPatches->array())[0], "op") == "replace");
        const auto* object = domOwner(dom, "objects", setup.objectId);
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 1);
        CHECK(stringField((*overrides->array())[0], "op") == "replace");
        CHECK(resolveLayerIdsText(written->text, setup.objectId) ==
              std::vector<std::string>{"layer.instance"});
    }

    SECTION("P5-05 deleting an early Animator add rewrites the retained replace in place") {
        auto document = loadV4Document(kP5AnimatorSequenceSource);
        REQUIRE(document.animators.size() == 2);
        std::erase_if(document.animators, [](const AnimatorSource& record) {
            return !record.component.layers.empty() &&
                   record.component.layers[0].layerId == "layer.child";
        });
        REQUIRE(document.animators.size() == 1);
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* child = domOwner(dom, "templates", "019f0000-0000-7abc-8def-000000000492");
        REQUIRE(child != nullptr);
        const auto* patches = child->find("patch");
        REQUIRE((patches != nullptr && patches->array() != nullptr));
        REQUIRE(patches->array()->size() == 1);
        const auto& patch = (*patches->array())[0];
        CHECK(stringField(patch, "op") == "add");
        const auto* value = patch.find("value");
        REQUIRE(value != nullptr);
        CHECK(firstLayerId(*value) == "layer.parent");
        CHECK(resolveLayerIds(document, "019f0000-0000-7abc-8def-000000000493") ==
              std::vector<std::string>{"layer.parent"});
    }

    SECTION("P5-05 a baseline dangling Animator replace is a resource-defect Writer rejection") {
        const auto loaded = ChartV4Loader::load(kP5AnimatorDanglingSource);
        if (!loaded.hasValue()) {
            throw std::runtime_error("v4 load failed: " + diagnosticsSummary(loaded.diagnostics));
        }
        const auto resolved = ChartV4Resolver::resolve(*loaded.document);
        CHECK_FALSE(resolved.hasValue());
        CHECK(hasDiagnosticCode(resolved.diagnostics, "chart.patch.target_missing"));
        const auto written = ChartWriter::write(*loaded.document, 4);
        REQUIRE_FALSE(written.has_value());
        CHECK(written.error().code() == "chart.writer.source_invalid");
        REQUIRE(written.error().cause() != nullptr);
        CHECK(written.error().cause()->code() == "chart.patch.target_missing");
    }

    SECTION("P5-05 deleting an owner together with its baseline Animator record is lossless") {
        auto document = loadV4Document(kOwnerAnimatorSource);
        REQUIRE(document.animators.size() == 1);
        document.legacyProjection.objects.clear();
        document.animators.clear();
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* objects = dom.find("objects");
        REQUIRE((objects != nullptr && objects->array() != nullptr));
        CHECK(objects->array()->empty());
        const auto reloaded = ChartV4Loader::load(written->text);
        REQUIRE(reloaded.hasValue());
    }

    SECTION("P5-05 deleting an owner while keeping its Animator record is rejected") {
        auto document = loadV4Document(kOwnerAnimatorSource);
        REQUIRE(document.animators.size() == 1);
        document.legacyProjection.objects.clear();
        const auto written = ChartWriter::write(document, 4);
        REQUIRE_FALSE(written.has_value());
        CHECK(written.error().code() == "chart.writer.source_invalid");
    }

    SECTION("P5-07 instance X edit appends a parameter-preserving position replace") {
        auto document = loadV4Document(kParameterizedParentSource);
        REQUIRE(document.legacyProjection.objects.size() == 1);
        REQUIRE(document.legacyProjection.objects[0].components.transform.has_value());
        document.legacyProjection.objects[0].components.transform->position.x = 5.0F;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* object = domOwner(dom, "objects", "019f0000-0000-7abc-8def-0000000004b3");
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 1);
        const auto& patch = (*overrides->array())[0];
        CHECK(stringField(patch, "path") == "/components/cuexis.transform/position");
        const auto* value = patch.find("value");
        REQUIRE((value != nullptr && value->array() != nullptr));
        REQUIRE(value->array()->size() == 3);
        CHECK(arrayNumber(*value, 0U) == 5.0);
        CHECK(arrayNumber(*value, 2U) == 0.0);
        const auto* yReference = (*value->array())[1].find("parameter");
        REQUIRE(yReference != nullptr);
        CHECK(stringField(*yReference, "id") == "y");
        const auto* parent = domOwner(dom, "templates", "019f0000-0000-7abc-8def-0000000004b2");
        REQUIRE(parent != nullptr);
        const auto* prototype = parent->find("prototype");
        REQUIRE(prototype != nullptr);
        const auto* components = prototype->find("components");
        REQUIRE(components != nullptr);
        const auto* transform = components->find("cuexis.transform");
        REQUIRE(transform != nullptr);
        const auto* parentPosition = transform->find("position");
        REQUIRE((parentPosition != nullptr && parentPosition->array() != nullptr));
        REQUIRE((*parentPosition->array())[1].find("parameter") != nullptr);
        const std::array y2{ChartParameterInput{"y", ChartParameterType::Number, 2.0}};
        const std::array y9{ChartParameterInput{"y", ChartParameterType::Number, 9.0}};
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004b3",
                                          y2) == cuexis::core::Vec3{5.0F, 2.0F, 0.0F}));
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004b3",
                                          y9) == cuexis::core::Vec3{5.0F, 9.0F, 0.0F}));
    }

    SECTION("P5-07 a parent Z edit is inherited while the instance X patch keeps param(y)") {
        auto document = loadV4Document(kParameterizedParentSource);
        REQUIRE(document.legacyProjection.templates.size() == 1);
        REQUIRE(document.legacyProjection.templates[0].prototype.transform.has_value());
        document.legacyProjection.templates[0].prototype.transform->position.z = 4.0F;
        REQUIRE(document.legacyProjection.objects.size() == 1);
        REQUIRE(document.legacyProjection.objects[0].components.transform.has_value());
        document.legacyProjection.objects[0].components.transform->position.x = 5.0F;
        document.legacyProjection.objects[0].components.transform->position.z = 4.0F;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* parent = domOwner(dom, "templates", "019f0000-0000-7abc-8def-0000000004b2");
        REQUIRE(parent != nullptr);
        const auto* prototype = parent->find("prototype");
        REQUIRE(prototype != nullptr);
        const auto* components = prototype->find("components");
        REQUIRE(components != nullptr);
        const auto* transform = components->find("cuexis.transform");
        REQUIRE(transform != nullptr);
        const auto* position = transform->find("position");
        REQUIRE(position != nullptr);
        CHECK(arrayNumber(*position, 2U) == 4.0);
        const auto* object = domOwner(dom, "objects", "019f0000-0000-7abc-8def-0000000004b3");
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 1);
        const auto& patch = (*overrides->array())[0];
        const auto* value = patch.find("value");
        REQUIRE((value != nullptr && value->array() != nullptr));
        REQUIRE(value->array()->size() == 3);
        CHECK(arrayNumber(*value, 0U) == 5.0);
        CHECK(arrayNumber(*value, 2U) == 4.0);
        REQUIRE((*value->array())[1].find("parameter") != nullptr);
        const std::array y2{ChartParameterInput{"y", ChartParameterType::Number, 2.0}};
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004b3",
                                          y2) == cuexis::core::Vec3{5.0F, 2.0F, 4.0F}));
    }

    SECTION("P5-07 a retained Z override is preserved and the new X patch keeps param(y)") {
        auto document = loadV4Document(kParameterizedOverrideSource);
        REQUIRE(document.legacyProjection.objects.size() == 1);
        REQUIRE(document.legacyProjection.objects[0].components.transform.has_value());
        document.legacyProjection.objects[0].components.transform->position.x = 5.0F;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* object = domOwner(dom, "objects", "019f0000-0000-7abc-8def-0000000004b7");
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 2);
        const auto& patch = (*overrides->array()).back();
        const auto* value = patch.find("value");
        REQUIRE((value != nullptr && value->array() != nullptr));
        REQUIRE(value->array()->size() == 3);
        CHECK(arrayNumber(*value, 0U) == 5.0);
        CHECK(arrayNumber(*value, 2U) == 3.0);
        REQUIRE((*value->array())[1].find("parameter") != nullptr);
        const std::array y2{ChartParameterInput{"y", ChartParameterType::Number, 2.0}};
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004b7",
                                          y2) == cuexis::core::Vec3{5.0F, 2.0F, 3.0F}));
    }

    SECTION("P5-07 retained Z override wins over an edited parent Z") {
        auto document = loadV4Document(kParameterizedOverrideSource);
        REQUIRE(document.legacyProjection.templates.size() == 1);
        REQUIRE(document.legacyProjection.templates[0].prototype.transform.has_value());
        document.legacyProjection.templates[0].prototype.transform->position.z = 4.0F;
        REQUIRE(document.legacyProjection.objects.size() == 1);
        REQUIRE(document.legacyProjection.objects[0].components.transform.has_value());
        document.legacyProjection.objects[0].components.transform->position.x = 5.0F;
        document.legacyProjection.objects[0].components.transform->position.z = 3.0F;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const auto dom = parseJson(written->text);
        const auto* object = domOwner(dom, "objects", "019f0000-0000-7abc-8def-0000000004b7");
        REQUIRE(object != nullptr);
        const auto* overrides = object->find("overrides");
        REQUIRE((overrides != nullptr && overrides->array() != nullptr));
        REQUIRE(overrides->array()->size() == 2);
        const auto& patch = (*overrides->array()).back();
        const auto* value = patch.find("value");
        REQUIRE((value != nullptr && value->array() != nullptr));
        REQUIRE(value->array()->size() == 3);
        CHECK(arrayNumber(*value, 0U) == 5.0);
        CHECK(arrayNumber(*value, 2U) == 3.0);
        const std::array y2{ChartParameterInput{"y", ChartParameterType::Number, 2.0}};
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004b7",
                                          y2) == cuexis::core::Vec3{5.0F, 2.0F, 3.0F}));
    }

    SECTION("P5-07 array-index patch paths stay outside the original patch Reader whitelist") {
        const auto loaded = ChartV4Loader::load(kParameterizedInvalidPathSource);
        REQUIRE_FALSE(loaded.hasValue());
        CHECK(hasDiagnosticCode(loaded.diagnostics, "chart.patch.path_unsupported"));
    }

    SECTION("P5-07 a literal-Y control cannot demonstrate parameter preservation") {
        auto document = loadV4Document(kParameterizedLiteralSource);
        REQUIRE(document.legacyProjection.objects.size() == 1);
        REQUIRE(document.legacyProjection.objects[0].components.transform.has_value());
        document.legacyProjection.objects[0].components.transform->position.x = 5.0F;
        const auto written = ChartWriter::write(document, 4);
        REQUIRE(written.has_value());
        CHECK(written->losses.empty());
        const std::array y2{ChartParameterInput{"y", ChartParameterType::Number, 2.0}};
        const std::array y9{ChartParameterInput{"y", ChartParameterType::Number, 9.0}};
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004bf",
                                          y2) == cuexis::core::Vec3{5.0F, 0.0F, 0.0F}));
        CHECK((resolvedObjectPositionText(written->text, "019f0000-0000-7abc-8def-0000000004bf",
                                          y9) == cuexis::core::Vec3{5.0F, 0.0F, 0.0F}));
    }
}

TEST_CASE("Chart identity loss reports the first loss locator without producing identity bytes",
          "[chart][v4][writer][identity][loss]") {
    const cuexis::chart::ChartWriteLoss faithful{
        "$/templates/@019f0000-0000-7abc-8def-000000000220", "a~/b",
        cuexis::chart::ChartWriteLossKind::WriterNotFaithful, "field_omitted"};
    const auto error = cuexis::chart::detail::identityLossError(faithful);
    CHECK(std::string{error.code()} == "chart.writer.identity_loss");
    const auto contextValue = [&error](std::string_view key) -> std::string {
        for (const auto& context : error.context()) {
            if (context.key == key) {
                return context.value;
            }
        }
        return {};
    };
    CHECK(contextValue("path") == "$/templates/@019f0000-0000-7abc-8def-000000000220/a~0~1b");
    CHECK(contextValue("kind") == "writer_not_faithful");
    CHECK(contextValue("detail") == "field_omitted");
    CHECK(contextValue("identity").empty());

    const cuexis::chart::ChartWriteLoss unrepresentable{
        "$/objects", "name", cuexis::chart::ChartWriteLossKind::TargetUnrepresentable,
        "value_outside_target_domain"};
    const auto targetError = cuexis::chart::detail::identityLossError(unrepresentable);
    CHECK(std::string{targetError.code()} == "chart.writer.identity_loss");
    const auto targetContext = [&targetError](std::string_view key) -> std::string {
        for (const auto& context : targetError.context()) {
            if (context.key == key) {
                return context.value;
            }
        }
        return {};
    };
    CHECK(targetContext("path") == "$/objects/name");
    CHECK(targetContext("kind") == "target_unrepresentable");
}