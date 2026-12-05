#include <cuexis/chart/animation_template_loader.hpp>
#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/core/error.hpp>

#include "chart_writer_internal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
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

} // namespace

TEST_CASE("Chart v4 canonical Writer round-trips and emits one LF", "[chart][v4][writer][cfu-c2]") {
    const auto loaded = cuexis::chart::ChartV4Loader::load(
        readFile(fixture("valid/chart_v4_cxt_template_binding.json")));
    REQUIRE(loaded.hasValue());

    const auto first = cuexis::chart::ChartWriter::writeV4(*loaded.document);
    REQUIRE(first.has_value());
    REQUIRE_FALSE(first->empty());
    CHECK(first->back() == '\n');
    const bool hasSingleLfEnding = first->size() < 2 || (*first)[first->size() - 2] != '\r';
    CHECK(hasSingleLfEnding);

    const auto reloaded = cuexis::chart::ChartV4Loader::load(*first);
    REQUIRE(reloaded.hasValue());
    const auto second = cuexis::chart::ChartWriter::writeV4(*reloaded.document);
    REQUIRE(second.has_value());
    CHECK(*second == *first);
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
    const auto written = cuexis::chart::ChartWriter::writeV4(*loaded.document);
    REQUIRE(written.has_value());
    CHECK(written->find("\"id\": \"a.value\"") < written->find("\"id\": \"z.value\""));
    CHECK(written->find("\"denominator\": 1") != std::string::npos);
    CHECK(written->find("-0.0") == std::string::npos);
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
    const auto chartBytes = cuexis::chart::ChartWriter::writeV4(*chart.document);
    REQUIRE(chartBytes.has_value());
    CHECK(*chartBytes == readFile(fixture("golden/chart_v4_static_migration.canonical.json")));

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
    const auto written = cuexis::chart::ChartWriter::writeV4(*loaded.document);
    REQUIRE(written.has_value());
    CHECK(written->find("\"denominator\": 4") != std::string::npos);
    CHECK(written->find("\"numerator\": 2") != std::string::npos);
    CHECK(written->find("\"denominator\": 2") != std::string::npos);
    CHECK(written->find("\"numerator\": 1") != std::string::npos);
}

namespace {

using cuexis::chart::ChartWriteLossKind;
using cuexis::chart::detail::WriterCheckpoint;
using cuexis::chart::detail::WriterTestAccess;
using cuexis::chart::detail::WriterTestHooks;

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
}
