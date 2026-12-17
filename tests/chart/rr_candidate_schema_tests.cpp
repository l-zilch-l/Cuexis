#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/cxt_v2_loader.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/json/schema.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

using cuexis::chart::BeatPhaseKind;
using cuexis::chart::ChartLimits;
using cuexis::chart::ChartV5Loader;
using cuexis::chart::ChartV5SourceDocument;
using cuexis::chart::ChartV5SourceResult;

[[nodiscard]] auto readFile(const std::filesystem::path& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        throw std::runtime_error{"Could not open artifact: " + path.string()};
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

[[nodiscard]] auto parseArtifact(const std::filesystem::path& path) -> cuexis::json::Value {
    auto parsed = cuexis::json::parse(
        readFile(path), cuexis::json::ParseLimits{16U * 1024U * 1024U, 96, 1024U * 1024U});
    REQUIRE(parsed.has_value());
    return std::move(*parsed);
}

[[nodiscard]] auto authorSchema() -> const cuexis::json::Value& {
    static const auto schema =
        parseArtifact(std::filesystem::path{CUEXIS_SOURCE_DIR} / "schemas" / "candidate" /
                      "cuexis.gameplay-author.beat-us.v3.schema.json");
    return schema;
}

[[nodiscard]] auto chartSchema() -> const cuexis::json::Value& {
    static const auto schema = parseArtifact(std::filesystem::path{CUEXIS_SOURCE_DIR} / "schemas" /
                                             "candidate" / "cuexis.chart.beat-us.v5.schema.json");
    return schema;
}

void expectSchemaValid(const cuexis::json::Value& schema, std::string_view instanceText) {
    auto instance = cuexis::json::parse(
        instanceText, cuexis::json::ParseLimits{16U * 1024U * 1024U, 96, 1024U * 1024U});
    REQUIRE(instance.has_value());
    cuexis::core::Diagnostics diagnostics;
    const auto result = cuexis::json::validateAgainstSchema(*instance, schema, diagnostics);
    REQUIRE(result.has_value());
    std::string report;
    for (const auto& diagnostic : diagnostics.items()) {
        report += std::string{diagnostic.code()} + " at " + std::string{diagnostic.fieldPath()} +
                  ": " + std::string{diagnostic.message()} + "\n";
    }
    INFO(instanceText);
    INFO(report);
    CHECK_FALSE(diagnostics.hasErrors());
}

void expectSchemaInvalid(const cuexis::json::Value& schema, std::string_view instanceText) {
    INFO(instanceText);
    auto instance = cuexis::json::parse(
        instanceText, cuexis::json::ParseLimits{16U * 1024U * 1024U, 96, 1024U * 1024U});
    REQUIRE(instance.has_value());
    cuexis::core::Diagnostics diagnostics;
    const auto result = cuexis::json::validateAgainstSchema(*instance, schema, diagnostics);
    REQUIRE(result.has_value());
    CHECK(diagnostics.hasErrors());
}

[[nodiscard]] auto replaceOnce(std::string_view input, std::string_view from, std::string_view to)
    -> std::string {
    std::string text{input};
    const auto position = text.find(from);
    REQUIRE(position != std::string::npos);
    text.replace(position, from.size(), to);
    return text;
}

[[nodiscard]] auto candidateSchema(std::string_view fileName) -> const cuexis::json::Value& {
    static const auto schemas = [] {
        std::map<std::string, cuexis::json::Value> loaded;
        for (const auto* name :
             {"cuexis.gameplay-entry.v2.schema.json", "cuexis.gameplay-graph.v2.schema.json",
              "cuexis.animation-template.beat-us.v2.schema.json"}) {
            loaded.emplace(name, parseArtifact(std::filesystem::path{CUEXIS_SOURCE_DIR} /
                                               "schemas" / "candidate" / name));
        }
        return loaded;
    }();
    const auto found = schemas.find(std::string{fileName});
    REQUIRE(found != schemas.end());
    return found->second;
}

[[nodiscard]] auto sourceText(std::string_view relativePath) -> std::string {
    return readFile(std::filesystem::path{CUEXIS_SOURCE_DIR} / relativePath);
}

[[nodiscard]] auto serializeValue(const cuexis::json::Value& value) -> std::string {
    auto serialized = cuexis::json::serialize(value);
    REQUIRE(serialized.has_value());
    return std::move(*serialized);
}

template <class Mutator>
[[nodiscard]] auto mutatedJson(std::string_view relativePath, Mutator mutate) -> std::string {
    auto value = parseArtifact(std::filesystem::path{CUEXIS_SOURCE_DIR} / relativePath);
    mutate(value);
    return serializeValue(value);
}

//  GP-01 author payload with one declared tap/1 phase. `windowOrdinal` changes only the
//  success window's author declaration ordinal; both values are shape-legal at this stage.
[[nodiscard]] auto gameplayPayload(int windowOrdinal = 1) -> std::string {
    std::string payload = R"({
  "version": 3,
  "authorProfile": "gameplay.author.beat-us.v1",
  "sourceDocumentId": "doc.chart",
  "common": {
    "chartEntryId": "chart.entry.one",
    "graphRevision": "3",
    "normalizationProfileToken": "gameplay.normalization.v1",
    "coordinatorPolicy": "coordinator.policy.greedy_v1",
    "executionProfile": "gameplay.execution.t4-k4.v1",
    "latePolicy": {
      "mode": "queue_next_tick",
      "finalizationWatermark": {"state": "measured", "value": "8"},
      "maxQueueHop": {"state": "measured", "value": "4"},
      "windowCloseThreshold": {"state": "measured", "value": "3"},
      "windowOpenThreshold": {"state": "measured", "value": "2"}
    },
    "gradeTables": [
      {"id": "main", "exact": {"startMs": -10, "endMs": 15},
       "intervals": [
         {"grade": "Good", "startMs": 10, "endMs": 50},
         {"grade": "Great", "startMs": -10, "endMs": 10},
         {"grade": "Good", "startMs": -50, "endMs": -10}
       ]}
    ],
    "noteTypes": [
      {"id": "tap", "gradeTables": [{"phase": "tap", "gradeTable": "main"}]}
    ],
    "scoreMode": {
      "id": "standard", "total": 100, "mj": 90, "mc": 10, "onExhausted": "reset",
      "comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}],
      "rules": [
        {"phase": "tap", "outcome": "hit", "grade": "Good", "qualifies": true,
         "judgePoints": 1, "combo": "increment"},
        {"phase": "tap", "outcome": "miss", "grade": null, "qualifies": false,
         "judgePoints": 0, "combo": "keep"},
        {"phase": "body", "outcome": "miss", "grade": "Great", "qualifies": true,
         "judgePoints": 1, "combo": "keep"},
        {"phase": "tail", "outcome": "miss", "grade": "Good", "qualifies": true,
         "judgePoints": 1, "combo": "keep"}
      ]
    },
    "graceInputs": [], "declarations": [], "resources": [], "relations": [],
    "solverProfiles": [], "factBindings": [], "judgementDomains": [], "declaredFeatures": [],
    "declaredCapabilities": [], "namedGraceDurations": [], "patternDefinitions": [],
    "measureDefinitions": []
  },
  "requirements": [
    {
      "stableId": {"sourceDocumentId": "doc.chart", "declarationOrdinal": 0},
      "identity": {
        "chartEntryId": "chart.entry.one", "invocationId": "invocation.one",
        "moduleId": "__chart__", "exportId": "__object__",
        "emissionPath": [{"nodeId": "__direct__", "repeatIndex": "0"}],
        "requirementLocalId": "req.one"
      },
      "requiredActions": [], "domainBinding": "domain.one",
      "judgementDomainId": "domain.one",
      "phases": [{"kind": "tap", "declarationOrdinal": 1}],
      "requiresReleaseTailSemantics": false,
      "pattern": {
        "patternId": "pattern.one", "matchPolicy": "leftmost-first",
        "root": {"primitive": "atom", "operands": [], "atomRef": "atom.one"},
        "requiredRefs": {"features": [], "capabilities": []}
      },
      "patternArmRefs": [],
      "maxArmElements": {"state": "measured", "value": "16"},
      "maxDeadlineElements": {"state": "measured", "value": "16"},
      "measure": {
        "components": [{"phase": "tap", "categoryToken": "tap", "gradeTokens": []}],
        "requiredRefs": {"features": [], "capabilities": []}
      },
      "resourceClaims": [],
      "grace": {"policy": "default", "allowChartGrace": false},
      "timing": {
        "endBeat": {"numerator": 21, "denominator": 10},
        "phaseTargets": [{"phase": "tap", "beat": {"numerator": 2, "denominator": 1}}],
        "successWindows": [
          {"phase": {"kind": "tap", "declarationOrdinal": @WINDOW_ORDINAL@},
           "startMs": -50, "endMs": 50}
        ]
      },
      "atomBindings": [], "solverProfileRef": "solver.one",
      "localClosePolicyToken": "close.one", "factBindingRefs": [],
      "requiredRefs": {"features": [], "capabilities": []},
      "noteType": "tap",
      "gradeTables": [{"phase": "tap", "gradeTable": "main"}],
      "scoring": []
    }
  ],
  "rankAssignment": {"mode": "explicit", "rows": []}
})";
    return replaceOnce(std::move(payload), "@WINDOW_ORDINAL@", std::to_string(windowOrdinal));
}

//  Shape-valid four-phase source shared by the G1 source-window and G3 full-reader matrices.
//  Window ordinals 6/7 deliberately differ from the declared phase ordinals 3/4: the source
//  shape keeps the author ordinal; the `(kind, ordinal)` relation is T-12's compile-time check.
[[nodiscard]] auto fourPhasePayload() -> std::string {
    auto payload = gameplayPayload();
    payload = replaceOnce(
        payload, R"("phases": [{"kind": "tap", "declarationOrdinal": 1}],)",
        R"("phases": [{"kind": "tap", "declarationOrdinal": 1}, {"kind": "head", "declarationOrdinal": 2}, {"kind": "body", "declarationOrdinal": 3}, {"kind": "tail", "declarationOrdinal": 4}],)");
    payload = replaceOnce(
        payload,
        R"("phaseTargets": [{"phase": "tap", "beat": {"numerator": 2, "denominator": 1}}],)",
        R"("phaseTargets": [{"phase": "tap", "beat": {"numerator": 2, "denominator": 1}}, {"phase": "head", "beat": {"numerator": 3, "denominator": 1}}, {"phase": "body", "beat": {"numerator": 4, "denominator": 1}}, {"phase": "tail", "beat": {"numerator": 5, "denominator": 1}}],)");
    payload = replaceOnce(
        payload,
        "          {\"phase\": {\"kind\": \"tap\", \"declarationOrdinal\": 1},\n"
        "           \"startMs\": -50, \"endMs\": 50}",
        "          {\"phase\": {\"kind\": \"tap\", \"declarationOrdinal\": 1}, \"startMs\": "
        "-50, "
        "\"endMs\": 50},\n"
        "          {\"phase\": {\"kind\": \"head\", \"declarationOrdinal\": 2}, \"startMs\": "
        "-40, \"endMs\": 40},\n"
        "          {\"phase\": {\"kind\": \"body\", \"declarationOrdinal\": 6}, \"startMs\": "
        "-30, \"endMs\": 30},\n"
        "          {\"phase\": {\"kind\": \"tail\", \"declarationOrdinal\": 7}, \"startMs\": "
        "-20, \"endMs\": 20}");
    payload = replaceOnce(
        payload, R"("components": [{"phase": "tap", "categoryToken": "tap", "gradeTokens": []}],)",
        R"("components": [{"phase": "tap", "categoryToken": "tap", "gradeTokens": []}, {"phase": "head", "categoryToken": "head", "gradeTokens": []}, {"phase": "body", "categoryToken": "body", "gradeTokens": []}, {"phase": "tail", "categoryToken": "tail", "gradeTokens": []}],)");
    return payload;
}
[[nodiscard]] auto chartText(
    std::string_view payload, std::string_view objects = "[]", std::string_view templates = "[]",
    std::string_view behaviors = "[]", std::string_view imports = "[]",
    std::string_view clips = "[]", std::string_view framings = "", std::string_view stops = "[]",
    std::string_view extensions = R"([{"id":"cuexis.gameplay.v3","version":3}])") -> std::string {
    std::string text = R"({
  "format": "cuexis.chart",
  "version": 5,
  "chartId": "019c0000-0000-7abc-8def-000000000003",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": )";
    text += std::string{stops};
    text += R"(},
  "parameters": [],
  "templates": )";
    text += std::string{templates};
    text += R"(,
  "behaviors": )";
    text += std::string{behaviors};
    text += R"(,
  "animationTemplateImports": )";
    text += std::string{imports};
    text += R"(,
  "animationClips": )";
    text += std::string{clips};
    text += R"(,
  "objects": )";
    text += std::string{objects};
    text += R"(,
  "gameplay": )";
    text += std::string{payload};
    text += R"(,
  "requiredExtensions": )";
    text += std::string{extensions};
    text += R"(,
  "extensions": {})";
    if (!framings.empty()) {
        text += R"(,
  "framings": )";
        text += std::string{framings};
    }
    text += "\n}\n";
    return text;
}

[[nodiscard]] auto accepted(std::string_view text) -> ChartV5SourceDocument {
    const auto result = ChartV5Loader::load(text, ChartLimits{});
    std::string report;
    for (const auto& diagnostic : result.diagnostics.items()) {
        report += std::string{diagnostic.code()} + " at " + std::string{diagnostic.fieldPath()} +
                  ": " + std::string{diagnostic.message()} + "\n";
    }
    INFO(report);
    REQUIRE(result.hasValue());
    return *result.document;
}

[[nodiscard]] auto rejected(std::string_view text) -> cuexis::core::Diagnostics {
    auto result = ChartV5Loader::load(text, ChartLimits{});
    std::string report;
    for (const auto& diagnostic : result.diagnostics.items()) {
        report += std::string{diagnostic.code()} + " at " + std::string{diagnostic.fieldPath()} +
                  ": " + std::string{diagnostic.message()} + "\n";
    }
    CHECK_FALSE(result.hasValue());
    CHECK(result.diagnostics.hasErrors());
    return std::move(result.diagnostics);
}

[[nodiscard]] auto hasCode(const cuexis::core::Diagnostics& diagnostics, std::string_view code)
    -> bool {
    return std::ranges::any_of(diagnostics.items(),
                               [&](const auto& item) { return item.code() == code; });
}

//  A source-value negative may be caught by the candidate schema (`json.schema.validation_failed`)
//  or by the typed source pass (`judgement.execution.relation_invalid` /
//  `chart.v5.source_shape_invalid`). Both are source rejections; the test only requires that the
//  document is not accepted.
[[nodiscard]] auto isRejected(const cuexis::core::Diagnostics& diagnostics) -> bool {
    return hasCode(diagnostics, "judgement.execution.relation_invalid") ||
           hasCode(diagnostics, "json.schema.validation_failed") ||
           hasCode(diagnostics, "chart.v5.source_shape_invalid");
}

constexpr auto kClipTransformOnly = R"([
  {"id": "clip.move", "version": 2, "durationBeats": {"numerator": 2, "denominator": 1},
   "tracks": [
     {"property": "transform.position.x", "segments": [
       {"startBeat": {"numerator": 0, "denominator": 1},
        "durationBeats": {"numerator": 1, "denominator": 1},
        "startValue": 0, "endValue": 1, "startSlope": 1, "endSlope": 1}
     ]}
   ],
   "stepTracks": [
     {"property": "render.visible", "steps": [
       {"beat": {"numerator": 0, "denominator": 1}, "value": true}
     ]}
   ]}
])";

constexpr auto kClipAlpha = R"([
  {"id": "clip.alpha", "version": 2, "durationBeats": {"numerator": 1, "denominator": 1},
   "tracks": [
     {"property": "render.alpha", "segments": [
       {"startBeat": {"numerator": 0, "denominator": 1},
        "durationBeats": {"numerator": 1, "denominator": 1},
        "startValue": 0, "endValue": 255, "startSlope": 0, "endSlope": 0}
     ]}
   ], "stepTracks": []}
])";

constexpr auto kBehaviorEvent2 = R"([
  {"id": "behavior.alpha", "type": "behavior.event", "version": 2,
   "events": [
     {"property": "render.alpha",
      "startBeat": {"numerator": 0, "denominator": 1},
      "durationBeats": {"numerator": 1, "denominator": 1},
      "startValue": 128, "endValue": 255, "startSlope": 0, "endSlope": 0}
   ],
   "stepEvents": []}
])";

constexpr auto kImports = R"([{"id": "import.one", "source": "templates/move-y.cxt"}])";

constexpr auto kObjects = R"([
  {"id": "019c0000-0000-5abc-8def-000000000001", "parent": null, "extensions": {},
   "components": {
     "cuexis.renderable": {"version": 1,
       "mesh": {"domain": "asset", "id": "mesh.note"},
       "material": {"domain": "asset", "id": "material.note"},
       "alpha": 128}
   }}
])";

constexpr auto kCxtAnimation = R"({
  "format": "cuexis.animation-template", "version": 2,
  "moduleId": "import.one", "moduleKind": "animation", "metadata": {},
  "parameters": [], "prototypes": [], "patterns": [],
  "animations": [
    {"id":"unused", "application":{"coordinateSpace":"local","blendMode":"override",
      "iterations":1,"fillMode":"none"},
      "clip":{"version":2,"durationBeats":{"numerator":1,"denominator":1},"tracks":[],
      "stepTracks":[{"property":"render.material","steps":[
        {"beat":{"numerator":0,"denominator":1},"value":{"domain":"asset","id":"material.unused"}}]}]}},
    {"id":"alpha.export", "application":{"coordinateSpace":"local","blendMode":"override",
      "iterations":2,"fillMode":"hold"},
      "clip":{"version":2,"durationBeats":{"numerator":1,"denominator":1},
      "tracks":[{"property":"render.alpha","segments":[
        {"startBeat":{"numerator":0,"denominator":1},"durationBeats":{"numerator":1,"denominator":1},
         "startValue":128,"endValue":255,"startSlope":1,"endSlope":0.5}]}],"stepTracks":[]}}
  ], "exports":[{"kind":"animation","id":"alpha.export"}],
  "requiredExtensions":[],"extensions":{}
})";

constexpr auto kTemplatesAnimator = R"([
  {"id": "019c0000-0000-5abc-8def-000000000002", "extends": null, "extensions": {},
   "prototype": {"components": {
     "cuexis.animator": {
       "version": 1,
       "templateBindings": [
         {"bindingId": "bind.one",
          "template": {"domain": "animation-template", "id": "import.one"},
          "startBeat": {"numerator": 0, "denominator": 1},
          "durationScale": {"numerator": 1, "denominator": 1}, "weight": 1.0, "priority": 0}
       ],
       "layers": [
         {"layerId": "layer.one", "priority": 0, "weight": 1.0,
          "propertyMask": {"properties": ["render.alpha"], "prefixes": ["transform."]},
          "blendGroups": [
            {"groupId": "group.one", "mode": "override", "weight": 1.0,
             "instances": [
               {"instanceId": "inst.one",
                "clip": {"domain": "animation", "id": "clip.move"},
                "startBeat": {"numerator": 0, "denominator": 1},
                "iterations": 1, "fillMode": "none", "weight": 1.0,
                "propertyMask": {"properties": ["render.alpha"], "prefixes": []}}
             ]}
          ]}
       ]
     }
   }}}
])";

//  One canonical author presentation binding row matching the GP-01 identity above. `start` and
//  `end` are exact JSON integers (i64) in both the v5 and author candidate schemas.
constexpr std::string_view kAuthorBindingRow =
    R"({"bindingId":"binding.one","source":{"chartEntryId":"chart.entry.one","invocationId":"invocation.one","moduleId":"__chart__","exportId":"__object__","requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"exact","target":"019c0000-0000-5abc-8def-000000000001","visible":false,"start":-5,"end":null,"aggregation":"any","groupMembers":[]})";

[[nodiscard]] auto authorPayloadWithBinding(std::string_view row) -> std::string {
    return replaceOnce(gameplayPayload(), R"("factBindings": [],)",
                       R"("factBindings": ["binding.one"], "presentationBindings": [)" +
                           std::string{row} + "],");
}

} // namespace

TEST_CASE("rr_candidate_schema", "[chart][candidate][v5]") {

    SECTION("the authored v3 schema accepts GP-01 and rejects the deltas") {
        expectSchemaValid(authorSchema(), gameplayPayload());
        expectSchemaInvalid(authorSchema(), replaceOnce(gameplayPayload(), R"("scoreMode": {)",
                                                        R"("scoreModeX": {)"));

        auto missingExact = replaceOnce(gameplayPayload(),
                                        R"({"id": "main", "exact": {"startMs": -10, "endMs": 15},)",
                                        R"({"id": "main",)");
        expectSchemaInvalid(authorSchema(), missingExact);

        auto disabledFalse = replaceOnce(gameplayPayload(), R"("scoring": [])",
                                         R"("scoring": [{"phase": "tap", "disabled": false}])");
        expectSchemaInvalid(authorSchema(), disabledFalse);
        expectSchemaInvalid(authorSchema(), replaceOnce(gameplayPayload(), R"("judgePoints": 1,)",
                                                        R"("judgePoints": 1.5,)"));

        auto oldScore = replaceOnce(
            gameplayPayload(), R"("gradeTables": [{"phase": "tap", "gradeTable": "main"}])",
            R"("gradeTables": [{"phase": "tap", "gradeTable": "main"}], "score": 1)");
        expectSchemaInvalid(authorSchema(), oldScore);
        expectSchemaInvalid(authorSchema(),
                            replaceOnce(gameplayPayload(), R"("graphRevision": "3")",
                                        R"("graphRevision": "3", "rulesetRef": "ruleset.old")"));
    }

    SECTION("the authored v3 schema types presentation bindings exactly like v5") {
        const auto row = [](std::string_view from, std::string_view to) {
            return std::string{replaceOnce(kAuthorBindingRow, from, to)};
        };
        //  Shape positives, including the i64 boundaries and an integer end.
        expectSchemaValid(authorSchema(), authorPayloadWithBinding(kAuthorBindingRow));
        expectSchemaValid(authorSchema(), authorPayloadWithBinding(row(
                                              R"("start":-5)", R"("start":-9223372036854775808)")));
        expectSchemaValid(authorSchema(), authorPayloadWithBinding(row(
                                              R"("start":-5)", R"("start":9223372036854775807)")));
        expectSchemaValid(authorSchema(), authorPayloadWithBinding(row(R"("start":-5,"end":null)",
                                                                       R"("start":-1,"end":10)")));
        expectSchemaValid(authorSchema(), gameplayPayload());

        //  start/end must be exact JSON integers (i64), not the old producer strings/floats.
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("start":-5)", R"("start":"0")")));
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("start":-5)", R"("start":1.5)")));
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("start":-5)", R"("start":null)")));
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("end":null)", R"("end":"0")")));
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("end":null)", R"("end":true)")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(
                                                row(R"("bindingId":"binding.one",)",
                                                    R"("bindingId":"binding.one","extra":1,)")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(
                                                row(R"("repeatIndex":"0")", R"("repeatIndex":0)")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(row(R"("repeatIndex":"0")",
                                                                         R"("repeatIndex":"00")")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(row(R"("start":-5,)", "")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(
                                                row(R"("requirementLocalId":"req.one",)", "")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(
                                                row(R"("phase":"tap")", R"("phase":"unknown")")));
        expectSchemaInvalid(authorSchema(), authorPayloadWithBinding(row(R"("groupMembers":[])",
                                                                         R"("groupMembers":[1])")));
        expectSchemaInvalid(authorSchema(),
                            authorPayloadWithBinding(row(R"("visible":false)", R"("visible":1)")));
    }

    SECTION("the chart v5 schema accepts the base shell and rejects old presentation syntax") {
        const auto payload = gameplayPayload();
        expectSchemaValid(chartSchema(), chartText(payload));

        expectSchemaInvalid(chartSchema(),
                            replaceOnce(chartText(payload, kObjects, kTemplatesAnimator,
                                                  kBehaviorEvent2, kImports, kClipTransformOnly),
                                        R"("version": 2, "durationBeats")",
                                        R"("version": 1, "durationBeats")"));
        expectSchemaInvalid(chartSchema(),
                            replaceOnce(chartText(payload, "[]", "[]", kBehaviorEvent2),
                                        R"("version": 2,)", R"("version": 1,)"));
        expectSchemaInvalid(chartSchema(),
                            replaceOnce(chartText(payload, "[]", "[]", kBehaviorEvent2),
                                        R"("type": "behavior.event")",
                                        R"("type": "behavior.transform.keyframe")"));
        expectSchemaInvalid(chartSchema(),
                            replaceOnce(chartText(payload, kObjects, "[]", "[]", "[]", kClipAlpha),
                                        R"("property": "render.alpha")",
                                        R"("property": "material.opacity")"));
        for (const auto* alpha : {"255.0", "-1", "256"}) {
            expectSchemaInvalid(
                chartSchema(),
                replaceOnce(chartText(payload, kObjects, "[]", "[]", "[]", kClipAlpha),
                            R"("startValue": 0, "endValue": 255, "startSlope": 0, "endSlope": 0)",
                            std::string{R"("startValue": 0, "endValue": )"} + alpha +
                                R"(, "startSlope": 0, "endSlope": 0)"));
        }
        expectSchemaInvalid(chartSchema(),
                            chartText(payload, "[]", "[]", "[]", "[]", "[]", "",
                                      R"([{"id": "capability.test", "version": 1}])"));
        expectSchemaInvalid(
            chartSchema(), replaceOnce(chartText(payload), R"("version": 3,)", R"("version": 2,)"));
    }

    SECTION("typed parse keeps the window phase ordinal and normalizes the table") {
        const auto document = accepted(chartText(gameplayPayload(2)));
        const auto& requirement = document.gameplay.requirements.front();
        REQUIRE(requirement.timing.successWindows.size() == 1);
        CHECK(requirement.timing.successWindows.front().phase.kind == BeatPhaseKind::tap);
        CHECK(requirement.timing.successWindows.front().phase.declarationOrdinal == 2);
        CHECK(requirement.phases.front().declarationOrdinal == 1);
        CHECK(requirement.timing.endBeat.numerator == 21);
        CHECK(requirement.timing.endBeat.denominator == 10);
        CHECK(requirement.timing.phaseTargets.front().beat.numerator == 2);

        const auto& table = document.gameplay.common.gradeTables.front();
        REQUIRE(table.intervals.size() == 3);
        CHECK(table.intervals[0].startMs == -50.0);
        CHECK(table.intervals[1].startMs == -10.0);
        CHECK(table.intervals[2].startMs == 10.0);
        CHECK(table.exactStartMs == -10.0);
        CHECK(table.exactEndMs == 15.0);

        const auto& mode = *document.gameplay.common.scoreMode;
        CHECK(mode.comboRewards.front().from == 1);
        REQUIRE(mode.rules.size() == 4);
        CHECK(mode.rules.front().phase == BeatPhaseKind::tap);
        CHECK(mode.rules.front().hit);
        CHECK(mode.rules.back().phase == BeatPhaseKind::tail);
        CHECK(mode.rules.back().grade.has_value());
    }

    SECTION("source windows keep all four phase kinds and their author ordinals") {
        //  The v3 Timing shape keys successWindows by a declared Phase (kind + declarationOrdinal)
        //  and does not restrict the array to tap/head/tail. Body coverage/deadline semantics are
        //  validated by the T-12 prepare-consistency pass, not by this source-shape parser.
        const auto payload = fourPhasePayload();
        const auto document = accepted(chartText(payload));
        const auto& timing = document.gameplay.requirements.front().timing;
        REQUIRE(timing.successWindows.size() == 4);
        //  The window keeps kind and ordinal together; the window ordinal does not have to equal
        //  the declared phase ordinal at the source-shape stage (that relation belongs to T-12).
        CHECK(timing.successWindows[0].phase.kind == BeatPhaseKind::tap);
        CHECK(timing.successWindows[0].phase.declarationOrdinal == 1);
        CHECK(timing.successWindows[1].phase.kind == BeatPhaseKind::head);
        CHECK(timing.successWindows[1].phase.declarationOrdinal == 2);
        CHECK(timing.successWindows[2].phase.kind == BeatPhaseKind::body);
        CHECK(timing.successWindows[2].phase.declarationOrdinal == 6);
        CHECK(timing.successWindows[3].phase.kind == BeatPhaseKind::tail);
        CHECK(timing.successWindows[3].phase.declarationOrdinal == 7);
        REQUIRE(timing.phaseTargets.size() == 4);
        //  phaseTargets stays kind-only; the ordinal is never reconstructed from this array.
        CHECK(timing.phaseTargets[0].phase == BeatPhaseKind::tap);
        CHECK(timing.phaseTargets[1].phase == BeatPhaseKind::head);
        CHECK(timing.phaseTargets[2].phase == BeatPhaseKind::body);
        CHECK(timing.phaseTargets[3].phase == BeatPhaseKind::tail);

        const auto rejectWindow = [&](std::string_view mutated, std::string_view what) {
            INFO(what);
            const auto diagnostics = rejected(chartText(mutated));
            CHECK(isRejected(diagnostics));
        };
        rejectWindow(replaceOnce(payload, R"({"kind": "head", "declarationOrdinal": 2})",
                                 R"({"kind": "hold", "declarationOrdinal": 2})"),
                     "unknown phase kind");
        rejectWindow(replaceOnce(payload, R"({"kind": "head", "declarationOrdinal": 2})",
                                 R"({"kind": "head"})"),
                     "missing window ordinal");
        rejectWindow(
            replaceOnce(payload, R"("declarationOrdinal": 7})", R"("declarationOrdinal": 7.0})"),
            "non-integer window ordinal");
        rejectWindow(
            replaceOnce(payload, R"("startMs": -40, "endMs": 40)", R"("startMs": 40, "endMs": 40)"),
            "empty window interval");
        rejectWindow(replaceOnce(payload, R"("startMs": -40, "endMs": 40)",
                                 R"("startMs": 40, "endMs": -40)"),
                     "reversed window interval");
    }

    SECTION("Animation clip alpha endpoints accept exact bytes and reject non-integers") {
        for (const auto& [start, end] :
             {std::pair{0, 255}, std::pair{255, 0}, std::pair{128, 128}}) {
            auto clip = std::string{kClipAlpha};
            clip = replaceOnce(clip, R"("startValue": 0, "endValue": 255)",
                               "\"startValue\": " + std::to_string(start) + R"(, "endValue": )" +
                                   std::to_string(end));
            const auto document =
                accepted(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", clip));
            const auto& segment = document.animationClips.at(0).tracks.at(0).segments.at(0);
            CHECK(std::get<double>(segment.startValue) == static_cast<double>(start) / 255.0);
            CHECK(std::get<double>(segment.endValue) == static_cast<double>(end) / 255.0);
        }
        for (const auto* token : {"128.0", "-1", "256"}) {
            auto clip = std::string{kClipAlpha};
            clip = replaceOnce(clip, R"("startValue": 0, "endValue": 255)",
                               std::string{R"("startValue": 128, "endValue": )"} + token);
            INFO(token);
            const auto diagnostics =
                rejected(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", clip));
            CHECK((hasCode(diagnostics, "json.schema.validation_failed") ||
                   hasCode(diagnostics, "chart.animation.clip_invalid")));
        }
    }

    SECTION("the candidate full reader rejects legacy presentation syntax in every carrier") {
        const auto compile = [](std::string_view text) {
            return cuexis::chart::compileChartV5Source(text, {}, ChartLimits{});
        };
        const auto checkLegacy = [&](std::string_view clips, std::string_view behaviors,
                                     std::string_view what) {
            INFO(what);
            const auto text = chartText(gameplayPayload(), "[]", "[]", behaviors, "[]", clips);
            CHECK(isRejected(rejected(text)));
            CHECK_FALSE(compile(text).value.has_value());
        };
        checkLegacy(replaceOnce(std::string{kClipAlpha}, R"("version": 2, "durationBeats")",
                                R"("version": 1, "durationBeats")"),
                    "[]", "Clip v1");
        checkLegacy(replaceOnce(std::string{kClipAlpha}, R"("property": "render.alpha")",
                                R"("property": "material.opacity")"),
                    "[]", "material.opacity on a clip");
        checkLegacy(
            "[]", replaceOnce(std::string{kBehaviorEvent2}, R"("version": 2,)", R"("version": 1,)"),
            "Behavior Event v1");
        checkLegacy("[]",
                    replaceOnce(std::string{kBehaviorEvent2}, R"("type": "behavior.event")",
                                R"("type": "behavior.transform.keyframe")"),
                    "old keyframe behavior");
    }

    SECTION("full v5 Reader and source compiler share the accepted and rejected matrix") {
        //  G3: the local source shape and the project-bound Source reader must agree on the same
        //  matrix. The accepted document carries four phase/window ordinals, local Clip2/Event2,
        //  alpha/mask, an explicit CXT2 animation import, and non-empty framings; the rejected
        //  variants only mutate one source dimension at a time.
        const std::vector<cuexis::chart::ProjectDocument> documents{
            {"templates/move-y.cxt", std::string{kCxtAnimation}}};
        const auto limits = ChartLimits{};
        const auto source =
            chartText(fourPhasePayload(), kObjects, kTemplatesAnimator, kBehaviorEvent2, kImports,
                      kClipTransformOnly, R"([{"width":16,"height":9},{"width":4,"height":3}])");
        const auto report = [](const auto& diagnostics) {
            std::string text;
            for (const auto& item : diagnostics.items())
                text += std::string{item.code()} + " at " + std::string{item.fieldPath()} + "\n";
            return text;
        };
        const auto loaded = ChartV5Loader::load(source, limits);
        INFO(report(loaded.diagnostics));
        REQUIRE(loaded.hasValue());
        const auto compiled = cuexis::chart::compileChartV5Source(source, documents, limits);
        INFO(report(compiled.diagnostics));
        REQUIRE(compiled.value.has_value());
        const auto& document = *loaded.document;
        REQUIRE(compiled.value->source.gameplay.requirements.size() == 1);
        CHECK(compiled.value->source.gameplay.requirements.front().timing.successWindows.size() ==
              4);
        CHECK(compiled.value->source.framings.size() == 2);
        REQUIRE(document.gameplay.requirements.size() == 1);
        const auto& timing = document.gameplay.requirements.front().timing;
        REQUIRE(timing.successWindows.size() == 4);
        CHECK(timing.successWindows[0].phase.kind == BeatPhaseKind::tap);
        CHECK(timing.successWindows[0].phase.declarationOrdinal == 1);
        CHECK(timing.successWindows[1].phase.kind == BeatPhaseKind::head);
        CHECK(timing.successWindows[1].phase.declarationOrdinal == 2);
        CHECK(timing.successWindows[2].phase.kind == BeatPhaseKind::body);
        CHECK(timing.successWindows[2].phase.declarationOrdinal == 6);
        CHECK(timing.successWindows[3].phase.kind == BeatPhaseKind::tail);
        CHECK(timing.successWindows[3].phase.declarationOrdinal == 7);
        REQUIRE(document.animationClips.size() == 1);
        CHECK(document.animationClips.front().id == "clip.move");
        REQUIRE(document.behaviors.size() == 1);
        CHECK(document.behaviors.front().version == 2);
        REQUIRE(document.behaviors.front().events.size() == 1);
        CHECK(std::get<double>(document.behaviors.front().events.front().startValue) ==
              128.0 / 255.0);
        REQUIRE(document.animators.size() == 1);
        CHECK(document.animators.front().component.templateBindings.front().templateId ==
              "import.one");
        CHECK(document.framings.size() == 2);
        const auto checkBothReject = [&](const std::string& text, std::string_view what) {
            INFO(what);
            const auto loader = ChartV5Loader::load(text, limits);
            CHECK_FALSE(loader.hasValue());
            const auto compiler = cuexis::chart::compileChartV5Source(text, documents, limits);
            CHECK_FALSE(compiler.value.has_value());
        };
        checkBothReject(replaceOnce(source, R"("version": 2, "durationBeats")",
                                    R"("version": 1, "durationBeats")"),
                        "local Clip1");
        checkBothReject(replaceOnce(source, R"("type": "behavior.event", "version": 2)",
                                    R"("type": "behavior.event", "version": 1)"),
                        "local Behavior Event1");
        checkBothReject(replaceOnce(source, R"("type": "behavior.event")",
                                    R"("type": "behavior.transform.keyframe")"),
                        "old keyframe behavior");
        checkBothReject(replaceOnce(source, R"("property": "render.alpha")",
                                    R"("property": "material.opacity")"),
                        "material.opacity");
        checkBothReject(replaceOnce(source, R"("startValue": 128, "endValue": 255)",
                                    R"("startValue": 128.0, "endValue": 255)"),
                        "non-integer alpha");
        checkBothReject(replaceOnce(source, R"("properties": ["render.alpha"])",
                                    R"("properties": ["material.opacity"])"),
                        "mask conflict");
        checkBothReject(replaceOnce(source, R"("id": "import.one")", R"("id": "missing.one")"),
                        "missing template import");
        checkBothReject(replaceOnce(source, R"("phase": {"kind": "head", "declarationOrdinal": 2})",
                                    R"("phase": {"kind": "head"})"),
                        "missing window ordinal");
        checkBothReject(replaceOnce(source, R"({"kind": "head", "declarationOrdinal": 2})",
                                    R"({"kind": "hold", "declarationOrdinal": 2})"),
                        "unknown phase kind");
    }
    SECTION("table source values reject the geometry and key negatives") {
        const auto text = chartText(gameplayPayload());
        for (const auto& mutation :
             {replaceOnce(text, R"("intervals": [
         {"grade": "Good", "startMs": 10, "endMs": 50},
         {"grade": "Great", "startMs": -10, "endMs": 10},
         {"grade": "Good", "startMs": -50, "endMs": -10}
       ]})",
                          R"("intervals": []})"),
              replaceOnce(text, R"("startMs": -50, "endMs": -10)",
                          R"("startMs": -10, "endMs": -10)"),
              replaceOnce(text, R"("startMs": 10, "endMs": 50)", R"("startMs": 5, "endMs": 50)"),
              replaceOnce(text, R"("exact": {"startMs": -10, "endMs": 15})",
                          R"("exact": {"startMs": 1, "endMs": 15})"),
              replaceOnce(text, R"("exact": {"startMs": -10, "endMs": 15})",
                          R"("exact": {"startMs": -10, "endMs": 0})"),
              replaceOnce(text, R"("gradeTables": [
      {"id": "main",)",
                          R"("gradeTables": [
      {"id": "main", "exact": {"startMs": -10, "endMs": 15},
       "intervals": [{"grade": "Good", "startMs": -50, "endMs": -10}]},
      {"id": "main",)")}) {
            const auto diagnostics = rejected(mutation);
            CHECK(isRejected(diagnostics));
        }
        //  The same table declared in another order is accepted and normalized.
        CHECK(accepted(text).gameplay.common.gradeTables.front().intervals.size() == 3);
    }

    SECTION("selection and uniqueness negatives stay source rejections") {
        const auto text = chartText(gameplayPayload());
        for (const auto& mutation :
             {replaceOnce(text, R"({"phase": "tap", "gradeTable": "main"})",
                          R"({"phase": "tap", "gradeTable": "missing"})"),
              replaceOnce(text, R"("gradeTables": [{"phase": "tap", "gradeTable": "main"}])",
                          R"("gradeTables": [{"phase": "tap", "gradeTable": "main"},
                                             {"phase": "tap", "gradeTable": "main"}])"),
              replaceOnce(text, R"("noteTypes": [
      {"id": "tap", "gradeTables": [{"phase": "tap", "gradeTable": "main"}]}
    ])",
                          R"("noteTypes": [
      {"id": "tap", "gradeTables": [{"phase": "tap", "gradeTable": "main"}]},
      {"id": "tap", "gradeTables": []}
    ])")}) {
            CHECK(isRejected(rejected(mutation)));
        }
        //  A NoteType phase selection that the current instance does not use is legal.
        CHECK(accepted(replaceOnce(text, R"({"phase": "tap", "gradeTable": "main"}]})",
                                   R"({"phase": "tap", "gradeTable": "main"},
                                      {"phase": "body", "gradeTable": "main"}]})"))
                  .gameplay.common.noteTypes.front()
                  .gradeTables.size() == 2);
    }

    SECTION("score mode source values reject the reward, key and qualification negatives") {
        const auto text = chartText(gameplayPayload());
        for (const auto& mutation :
             {replaceOnce(text, R"("onExhausted": "reset")", R"("onExhausted": "increment")"),
              replaceOnce(text, R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}])",
                          R"("comboRewards": [])"),
              replaceOnce(text, R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}])",
                          R"("comboRewards": [{"from": 2, "rewardAtFrom": 1, "slope": 1}])"),
              replaceOnce(text, R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}])",
                          R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 0},
                                              {"from": 1, "rewardAtFrom": 1, "slope": 1}])"),
              replaceOnce(text, R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}])",
                          R"("comboRewards": [{"from": 1, "rewardAtFrom": 5, "slope": 0},
                                              {"from": 2, "rewardAtFrom": 4, "slope": 0}])"),
              replaceOnce(text, R"("qualifies": false,
         "judgePoints": 0, "combo": "keep")",
                          R"("qualifies": false,
         "judgePoints": 3, "combo": "keep")"),
              replaceOnce(text, R"("qualifies": false,
         "judgePoints": 0, "combo": "keep")",
                          R"("qualifies": false,
         "judgePoints": 0, "combo": "increment")"),
              replaceOnce(
                  text,
                  R"({"phase": "tail", "outcome": "miss", "grade": "Good", "qualifies": true,)",
                  R"({"phase": "tap", "outcome": "miss", "grade": null, "qualifies": true,)")}) {
            CHECK(isRejected(rejected(mutation)));
        }
        //  The zero-reward segment and the zero-point keep row are legal on their own.
        auto zeroReward =
            replaceOnce(text, R"("comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}])",
                        R"("comboRewards": [{"from": 1, "rewardAtFrom": 0, "slope": 0}])");
        CHECK(accepted(zeroReward).gameplay.common.scoreMode->comboRewards.front().slope == 0);
    }

    SECTION("framings keep the author pair and normalize the projection") {
        const auto document = accepted(chartText(
            gameplayPayload(), "[]", "[]", "[]", "[]", "[]",
            R"([{"width": 42, "height": 18}, {"width": 9, "height": 16, "verticalScale": 2}])"));
        REQUIRE(document.framings.size() == 2);
        CHECK(document.framings[0].width == 42);
        CHECK(document.framings[0].height == 18);
        CHECK_FALSE(document.framings[0].verticalScale.has_value());
        CHECK(document.framings[1].verticalScale == 2.0);
        const auto& normalized = document.normalizedFramings;
        REQUIRE(normalized.size() == 2);
        CHECK(normalized[0].width == 7);
        CHECK(normalized[0].height == 3);
        CHECK(normalized[0].verticalScale == 1.0);
        CHECK(normalized[1].width == 9);
        CHECK(normalized[1].height == 16);

        for (const auto* invalid :
             {R"([])", R"([{"width": 0, "height": 18}])",
              R"([{"width": 2147483648, "height": 18}])",
              R"([{"width": 42, "height": 18, "verticalScale": 0.124}])",
              R"([{"width": 42, "height": 18, "verticalScale": 8.001}])",
              R"([{"width": 42, "height": 18, "centerX": 0}])",
              R"([{"width": 42, "height": 18}, {"width": 21, "height": 9}])"}) {
            const auto diagnostics =
                rejected(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", "[]", invalid));
            CHECK((hasCode(diagnostics, "chart.framing.invalid") ||
                   hasCode(diagnostics, "chart.framing.duplicate_aspect") ||
                   hasCode(diagnostics, "json.schema.validation_failed")));
        }
    }

    SECTION("local presentation shapes accept Clip2, event2, alpha and mask") {
        const auto document = accepted(chartText(gameplayPayload(), kObjects, kTemplatesAnimator,
                                                 kBehaviorEvent2, kImports, kClipTransformOnly));
        REQUIRE(document.animationClips.size() == 1);
        CHECK(document.animationClips[0].id == "clip.move");
        REQUIRE(document.behaviors.size() == 1);
        CHECK(document.behaviors[0].version == 2);
        REQUIRE(document.behaviors[0].events.size() == 1);
        CHECK(std::get<double>(document.behaviors[0].events[0].startValue) == 128.0 / 255.0);
        REQUIRE(document.animators.size() == 1);
        const auto& animator = document.animators[0].component;
        REQUIRE(animator.templateBindings.size() == 1);
        CHECK(animator.templateBindings[0].templateId == "import.one");
        REQUIRE(animator.layers.size() == 1);
        CHECK(std::ranges::find(animator.layers[0].propertyMask.properties, "material.opacity") !=
              animator.layers[0].propertyMask.properties.end());
        CHECK(animator.layers[0].propertyMask.prefixes.empty());
        const auto alpha =
            accepted(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", kClipAlpha));
        const auto& track = alpha.animationClips.at(0).tracks.at(0);
        CHECK(track.property == cuexis::chart::AnimationProperty::MaterialOpacity);
        CHECK(std::get<double>(track.segments.at(0).startValue) == 0.0);
        CHECK(std::get<double>(track.segments.at(0).endValue) == 1.0);
    }

    SECTION("static alpha is an exact byte and is independent of animation endpoints") {
        const auto load = [](std::string_view objects) {
            return ChartV5Loader::load(chartText(gameplayPayload(), objects), ChartLimits{});
        };
        const auto loaded = load(kObjects);
        REQUIRE(loaded.hasValue());
        const auto& statics = loaded.document->staticRenderables;
        REQUIRE(statics.size() == 1);
        CHECK(statics.front().alpha == 128);
        CHECK(statics.front().ownerId == "019c0000-0000-5abc-8def-000000000001");
        const auto defaults = load(replaceOnce(kObjects, ",\n       \"alpha\": 128", ""));
        REQUIRE(defaults.hasValue());
        CHECK(defaults.document->staticRenderables.at(0).alpha == 255);
        const auto bad = load(replaceOnce(kObjects, R"("alpha": 128)", R"("alpha": 128.0)"));
        CHECK_FALSE(bad.hasValue());
        CHECK(hasCode(bad.diagnostics, "json.schema.validation_failed"));
    }

    SECTION("v5 static alpha uses inherited and overridden component values") {
        constexpr auto templates = R"([
          {"id":"019c0000-0000-5abc-8def-000000000002","extends":null,"extensions":{},
           "prototype":{"components":{"cuexis.renderable":{"version":1,
            "mesh":{"domain":"asset","id":"mesh.note"},
            "material":{"domain":"asset","id":"material.note"},"alpha":128}}}},
          {"id":"019c0000-0000-5abc-8def-000000000003","extensions":{},
           "extends":{"domain":"template","id":"019c0000-0000-5abc-8def-000000000002"},
           "patch":[{"op":"replace","path":"/components/cuexis.renderable/alpha","value":64}]}
        ])";
        constexpr auto object = R"([{
          "id":"019c0000-0000-5abc-8def-000000000001","parent":null,"extensions":{},
          "template":{"domain":"template","id":"019c0000-0000-5abc-8def-000000000003"},
          "overrides": @PATCH@
        }])";
        const auto load = [&](std::string_view patch) {
            return ChartV5Loader::load(
                chartText(gameplayPayload(), replaceOnce(object, "@PATCH@", patch), templates), {});
        };
        const auto inherited = load("[]");
        REQUIRE(inherited.hasValue());
        CHECK(inherited.document->staticRenderables.at(0).alpha == 64);
        const auto removed =
            load(R"([{"op":"remove","path":"/components/cuexis.renderable/alpha"}])");
        REQUIRE(removed.hasValue());
        CHECK(removed.document->staticRenderables.at(0).alpha == 255);
        const auto overridden = load(R"([
          {"op":"remove","path":"/components/cuexis.renderable/alpha"},
          {"op":"add","path":"/components/cuexis.renderable/alpha","value":0}
        ])");
        REQUIRE(overridden.hasValue());
        CHECK(overridden.document->staticRenderables.at(0).alpha == 0);
        const auto invalid = load(R"([
          {"op":"replace","path":"/components/cuexis.renderable/alpha","value":64.0},
          {"op":"replace","path":"/components/cuexis.renderable/alpha","value":63}
        ])");
        CHECK_FALSE(invalid.hasValue());
        CHECK(std::ranges::any_of(invalid.diagnostics.items(), [](const auto& item) {
            return item.code() == "chart.renderable.alpha_invalid" &&
                   item.fieldPath() == "$/objects/0/overrides/0/value";
        }));
    }

    SECTION("v5 animator expands author prefixes before mapping opacity") {
        for (const auto* prefix : {"render.", "material."}) {
            const auto mask = replaceOnce(
                kTemplatesAnimator, R"("properties": ["render.alpha"], "prefixes": ["transform."])",
                R"("properties": [], "prefixes": [")" + std::string{prefix} + "\"]");
            const auto document = accepted(
                chartText(gameplayPayload(), "[]", mask, "[]", kImports, kClipTransformOnly));
            const auto& properties =
                document.animators.at(0).component.layers.at(0).propertyMask.properties;
            CHECK((std::ranges::find(properties, "material.opacity") != properties.end()) ==
                  (std::string_view{prefix} == "render."));
            if (std::string_view{prefix} == "material.") {
                CHECK(properties == std::vector<std::string>{"material.tint"});
            } else {
                CHECK(properties == std::vector<std::string>{"material.opacity", "render.material",
                                                             "render.visible"});
            }
        }
    }

    SECTION("alpha tokens and the v5 mask whitelist reject old syntax") {
        const auto clips = std::string{kClipAlpha};
        for (const auto* alpha : {"255.0", "-1", "256"}) {
            const auto mutated = replaceOnce(
                clips, R"("startValue": 0, "endValue": 255, "startSlope": 0, "endSlope": 0)",
                std::string{R"("startValue": 0, "endValue": )"} + alpha +
                    R"(, "startSlope": 0, "endSlope": 0)");
            const auto diagnostics =
                rejected(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", mutated));
            CHECK((hasCode(diagnostics, "json.schema.validation_failed") ||
                   hasCode(diagnostics, "chart.animation.clip_invalid")));
        }
        const auto mask =
            replaceOnce(std::string{kTemplatesAnimator}, R"("properties": ["render.alpha"])",
                        R"("properties": ["material.opacity"])");
        CHECK(
            hasCode(rejected(chartText(gameplayPayload(), "[]", mask, "[]", kImports, kClipAlpha)),
                    "chart.animation.mask_conflict"));
        //  A binding whose template import does not exist is a local-shape rejection.
        const auto missingBinding = replaceOnce(std::string{kTemplatesAnimator},
                                                R"("id": "import.one")", R"("id": "missing.one")");
        CHECK(hasCode(rejected(chartText(gameplayPayload(), "[]", missingBinding, "[]", kImports,
                                         kClipTransformOnly)),
                      "chart.animation.template_reference_missing"));
        //  A clip instance must refer to a local AnimationClip.
        const auto missingClip = replaceOnce(std::string{kTemplatesAnimator},
                                             R"("id": "clip.move")", R"("id": "clip.missing")");
        CHECK(hasCode(rejected(chartText(gameplayPayload(), "[]", missingClip, "[]", kImports,
                                         kClipTransformOnly)),
                      "chart.animation.reference_missing"));
        //  The Animator component itself keeps component version 1.
        CHECK(hasCode(rejected(chartText(gameplayPayload(), "[]",
                                         replaceOnce(std::string{kTemplatesAnimator},
                                                     R"("version": 1,)", R"("version": 2,)"),
                                         "[]", kImports, kClipAlpha)),
                      "json.schema.validation_failed"));
    }

    SECTION("v5 source stops local clip parsing at the configured budget") {
        const auto clipBody = [](std::string_view id) {
            std::string text = replaceOnce(std::string{kClipAlpha}, R"("id": "clip.alpha")",
                                           "\"id\": \"" + std::string{id} + "\"");
            return text.substr(1, text.size() - 2);
        };
        const auto first = clipBody("clip.one");
        const auto second = clipBody("clip.two");
        const auto third = clipBody("clip.three");
        ChartLimits limits;
        limits.maxAnimationClips = 2;
        const auto load = [&](const std::string& clips) {
            return cuexis::chart::compileChartV5Source(
                chartText(gameplayPayload(), "[]", "[]", "[]", "[]", "[" + clips + "]"), {},
                limits);
        };
        const auto one = load(first);
        REQUIRE(one.value.has_value());
        CHECK(one.value->animation.clips.size() == 1);
        const auto pair = first + "," + second;
        const auto two = load(pair);
        REQUIRE(two.value.has_value());
        CHECK(two.value->animation.clips.size() == 2);
        // A duplicate in the tail passes schema and fails the typed ID relation.
        const auto badTail = pair + "," + first;
        for (const auto& clips : {pair + "," + third, badTail}) {
            const auto over = load(clips);
            CHECK_FALSE(over.value.has_value());
            CHECK(hasCode(over.diagnostics, "chart.animation.generated_limit"));
            CHECK_FALSE(hasCode(over.diagnostics, "chart.animation.clip_invalid"));
        }
        limits.maxAnimationClips = 3;
        const auto admitted = load(badTail);
        CHECK_FALSE(admitted.value.has_value());
        CHECK(hasCode(admitted.diagnostics, "chart.animation.clip_invalid"));
        CHECK_FALSE(hasCode(admitted.diagnostics, "chart.animation.generated_limit"));
    }

    SECTION("Stop shape and the old v5/v2 path") {
        for (
            const auto* stop :
            {R"([{"beat": {"numerator": 1, "denominator": 1}, "durationMs": 20, "endBeat": {"numerator": 2, "denominator": 1}}])",
             R"([{"beat": {"numerator": 1, "denominator": 1}, "durationMs": 0}])"}) {
            const auto diagnostics =
                rejected(chartText(gameplayPayload(), "[]", "[]", "[]", "[]", "[]", "", stop));
            CHECK((hasCode(diagnostics, "json.schema.validation_failed") ||
                   hasCode(diagnostics, "judgement.execution.relation_invalid") ||
                   hasCode(diagnostics, "chart.v5.source_shape_invalid")));
        }
        auto v2 = replaceOnce(gameplayPayload(), R"("version": 3,)", R"("version": 2,)");
        const auto diagnostics = rejected(chartText(v2));
        CHECK(hasCode(diagnostics, "format.gameplay_version_unsupported"));
        CHECK(ChartV5Loader::isV5(chartText(gameplayPayload()), ChartLimits{}));
        CHECK_FALSE(ChartV5Loader::isV5(std::string{"{\"format\":\"cuexis.chart\",\"version\":4}"},
                                        ChartLimits{}));
    }

    SECTION("the candidate gameplay entry v2 directory accepts the three carriers") {
        const auto& schema = candidateSchema("cuexis.gameplay-entry.v2.schema.json");
        const std::string digest(64, '0');
        const std::string binding =
            R"({"bindingId":"binding.one","source":{"chartEntryId":"doc.chart","invocationId":"chart.entry.one","moduleId":"module.one","exportId":"export.one","requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"any","target":"019c0000-0000-5abc-8def-000000000001","visible":true,"start":0,"end":null,"aggregation":"any","groupMembers":[]})";
        const std::string sourceRow =
            std::string{
                R"({"format":"cuexis.gameplay-entry","version":2,"path":"chart/source.chart.json","playback":true,"entryKind":"chart","encoding":"source-json","compilerProfile":"gameplay.author.beat-us.v1","artifactIdentity":")"} +
            digest + R"("})";
        const auto compiledRow = [&](std::string_view entryKind, std::string_view encoding) {
            return std::string{
                       R"({"format":"cuexis.gameplay-entry","version":2,"path":"compiled/artifact.bin","playback":true,"entryKind":")"} +
                   std::string{entryKind} + R"(","encoding":")" + std::string{encoding} +
                   R"(","compilerProfile":"gameplay.author.beat-us.v1","artifactIdentity":")" +
                   digest +
                   R"(","expandedEntityCount":1,"expandedRequirementCount":0,"compiledSemanticIdentity":")" +
                   digest + R"(","rulesetBinding":{"modeId":"standard","scoreDigest":")" + digest +
                   R"("},"capabilityClosure":{"declared":[],"derived":[],"requiredFeatures":[]},"resourcePresentationClosure":{"gameplayResources":[],"chartResources":[],"assets":[],"bindings":[)" +
                   binding +
                   R"(]},"sourceOf":{"kind":"not-packaged","documentIds":["doc.chart"]}})";
        };
        const auto directory = [](const std::string& rows) {
            return std::string{R"({"entries":[)"} + rows + "]}";
        };
        const auto packedRow = compiledRow("packed-chart", "capsule.5");
        const auto graphRow = compiledRow("gameplay-graph", "graph.2");
        expectSchemaValid(schema, directory(sourceRow + "," + packedRow + "," + graphRow));
        expectSchemaInvalid(schema, R"({"entries":[]})");
        expectSchemaInvalid(schema,
                            replaceOnce(directory(packedRow), R"("entryKind":"packed-chart")",
                                        R"("entryKind":"chart")"));
        expectSchemaInvalid(
            schema, replaceOnce(directory(packedRow),
                                R"("sourceOf":{"kind":"not-packaged","documentIds":["doc.chart"]})",
                                R"("sourceOf":{"kind":"packaged","documentIds":["doc.chart"]})"));
        expectSchemaInvalid(schema, replaceOnce(directory(packedRow), R"(,"groupMembers":[])", ""));
        expectSchemaInvalid(schema,
                            replaceOnce(directory(packedRow), R"("start":0)", R"("start":"0")"));
        expectSchemaInvalid(schema,
                            replaceOnce(directory(sourceRow), digest, std::string(64, 'A')));
        expectSchemaInvalid(
            schema,
            replaceOnce(
                directory(sourceRow), R"("compilerProfile":"gameplay.author.beat-us.v1")",
                R"("compilerProfile":"gameplay.author.beat-us.v1","compiledSemanticIdentity":")" +
                    digest + "\""));
        expectSchemaInvalid(schema, replaceOnce(directory(graphRow), R"("encoding":"graph.2")",
                                                R"("encoding":"capsule.5")"));
        expectSchemaInvalid(schema,
                            replaceOnce(directory(sourceRow), R"("version":2)", R"("version":1)"));
        const std::string u64Max = "18446744073709551615";
        expectSchemaValid(schema, replaceOnce(directory(packedRow), R"("repeatIndex":"0")",
                                              R"("repeatIndex":")" + u64Max + "\""));
        expectSchemaInvalid(schema, replaceOnce(directory(packedRow), R"("repeatIndex":"0")",
                                                R"("repeatIndex":0)"));
        expectSchemaInvalid(schema, replaceOnce(directory(packedRow), R"("repeatIndex":"0")",
                                                R"("repeatIndex":"00")"));
        expectSchemaInvalid(schema, replaceOnce(directory(packedRow), R"("repeatIndex":"0")",
                                                R"("repeatIndex":"100000000000000000000")"));
    }

    SECTION("the candidate gameplay graph v2 accepts the canonical graph and rejects drift") {
        const auto& schema = candidateSchema("cuexis.gameplay-graph.v2.schema.json");
        constexpr std::string_view graphFixture =
            "tests/consumers/gameplay-compiled-reader/source.graph";
        const auto graph = sourceText(graphFixture);
        expectSchemaValid(schema, graph);
        expectSchemaInvalid(
            schema, replaceOnce(graph, R"("graphFormatRevision":2)", R"("graphFormatRevision":1)"));
        expectSchemaInvalid(schema,
                            replaceOnce(graph, R"("capsuleRevision":5)", R"("capsuleRevision":3)"));
        expectSchemaInvalid(schema, mutatedJson(graphFixture, [](cuexis::json::Value& value) {
                                value.object()->erase("resourcePayload");
                            }));
        expectSchemaInvalid(schema, mutatedJson(graphFixture, [](cuexis::json::Value& value) {
                                *value.find("scenePayload") =
                                    cuexis::json::Value{std::string{"AA"}};
                            }));
        expectSchemaInvalid(schema, mutatedJson(graphFixture, [](cuexis::json::Value& value) {
                                *value.find("resourcePayload") =
                                    cuexis::json::Value{std::string{"abc"}};
                            }));
        expectSchemaInvalid(schema, mutatedJson(graphFixture, [](cuexis::json::Value& value) {
                                value.object()->emplace("extra",
                                                        cuexis::json::Value{std::int64_t{0}});
                            }));
    }

    SECTION("the candidate animation template v2 splits Core gameplay and Animation branches") {
        const auto& schema = candidateSchema("cuexis.animation-template.beat-us.v2.schema.json");
        constexpr std::string_view coreFixture =
            "tests/gameplay_packed/fixtures/core_twin_module.cxt.json";
        const std::string coreWithGameplay = sourceText(coreFixture);
        const std::string coreWithoutGameplay =
            R"({"format":"cuexis.animation-template","version":2,"moduleId":"module.core","moduleKind":"prototype","metadata":{},"parameters":[],"prototypes":[],"patterns":[],"animations":[],"exports":[{"kind":"pattern","id":"pattern.one"}],"requiredExtensions":[],"extensions":{}})";
        const std::string animation =
            R"({"format":"cuexis.animation-template","version":2,"moduleId":"motion.move-y","moduleKind":"animation","metadata":{"name":"moveY"},"parameters":[],"prototypes":[],"patterns":[],"animations":[{"id":"move-y.export","application":{"coordinateSpace":"local","blendMode":"additive","iterations":1,"fillMode":"hold"},"clip":{"version":2,"durationBeats":{"numerator":1,"denominator":1},"tracks":[{"property":"transform.position.y","segments":[{"startBeat":{"numerator":0,"denominator":1},"durationBeats":{"numerator":1,"denominator":1},"startValue":0,"endValue":1,"startSlope":1,"endSlope":1}]}],"stepTracks":[]}}],"exports":[{"kind":"animation","id":"move-y.export"}],"requiredExtensions":[],"extensions":{}})";
        expectSchemaValid(schema, coreWithGameplay);
        expectSchemaValid(schema, coreWithoutGameplay);
        expectSchemaValid(schema, animation);

        const auto alphaAnimation =
            replaceOnce(replaceOnce(animation, R"("transform.position.y")", R"("render.alpha")"),
                        R"("startValue":0,"endValue":1)", R"("startValue":0,"endValue":255)");
        expectSchemaValid(schema, alphaAnimation);

        const auto tintAnimation = replaceOnce(
            replaceOnce(animation, R"("transform.position.y")", R"("material.tint")"),
            R"("startValue":0,"endValue":1)", R"("startValue":[0,0.5,1],"endValue":[1,0.5,0])");
        expectSchemaValid(schema, tintAnimation);
        expectSchemaInvalid(schema, replaceOnce(tintAnimation, R"("startValue":[0,0.5,1])",
                                                R"("startValue":[0,1.5,1])"));

        const std::string coreWithPrototype =
            R"({"format":"cuexis.animation-template","version":2,"moduleId":"module.core","moduleKind":"prototype","metadata":{},"parameters":[],"prototypes":[{"id":"p","slots":[],"components":[],"requirements":[],"extensions":{}}],"patterns":[],"animations":[],"exports":[{"kind":"prototype","id":"p"}],"requiredExtensions":[],"extensions":{}})";
        expectSchemaValid(schema, coreWithPrototype);
        expectSchemaInvalid(schema, replaceOnce(coreWithPrototype, R"("requirements":[])",
                                                R"("requirements":[{}])"));
        expectSchemaValid(
            schema,
            replaceOnce(
                coreWithPrototype, R"("parameters":[])",
                R"("parameters":[{"id":"offset","type":"beat","default":{"numerator":-1,"denominator":2}}])"));

        const auto oldExtension = replaceOnce(coreWithoutGameplay, R"("extensions":{})",
                                              R"("extensions":{"cuexis.gameplay.v2":{}})");
        expectSchemaInvalid(schema, oldExtension);

        const auto rootGameplay = replaceOnce(coreWithGameplay, R"("moduleId": "module.one",)",
                                              R"("gameplay": {}, "moduleId": "module.one",)");
        expectSchemaInvalid(schema, rootGameplay);

        const auto clipV1 =
            replaceOnce(animation, R"("clip":{"version":2)", R"("clip":{"version":1)");
        expectSchemaInvalid(schema, clipV1);

        const auto opacity =
            replaceOnce(animation, R"("transform.position.y")", R"("material.opacity")");
        expectSchemaInvalid(schema, opacity);

        const auto twoExports = replaceOnce(
            animation, R"("exports":[{"kind":"animation","id":"move-y.export"}])",
            R"("exports":[{"kind":"animation","id":"move-y.export"},{"kind":"animation","id":"move-y.export"}])");
        expectSchemaInvalid(schema, twoExports);

        const auto infiniteHold = replaceOnce(animation, R"("iterations":1,"fillMode":"hold")",
                                              R"("iterations":"infinite","fillMode":"hold")");
        expectSchemaInvalid(schema, infiniteHold);

        const auto animationGameplayExtension = replaceOnce(
            animation, R"("extensions":{})", R"("extensions":{"cuexis.gameplay.v3":{}})");
        expectSchemaInvalid(schema, animationGameplayExtension);

        const auto coreAnimation = replaceOnce(coreWithoutGameplay, R"("animations":[])",
                                               R"("animations":[)" + animation + "]");
        expectSchemaInvalid(schema, coreAnimation);

        const auto floatAlpha =
            replaceOnce(alphaAnimation, R"("endValue":255)", R"("endValue":255.0)");
        expectSchemaInvalid(schema, floatAlpha);
    }

    SECTION("chart v5 presentation bindings stay optional and keep the source shape") {
        const auto& schema = chartSchema();
        const std::string fixture =
            sourceText("tests/playback/fixtures/compiled_presentation.chart.json");
        const std::string binding =
            R"({"bindingId":"binding.one","source":{"chartEntryId":"doc.chart","invocationId":"chart.entry.one","moduleId":"module.one","exportId":"export.one","requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"any","target":"019c0000-0000-5abc-8def-000000000001","visible":true,"start":0,"end":null,"aggregation":"any","groupMembers":[]})";
        expectSchemaValid(schema, fixture);
        const auto withBindings =
            replaceOnce(fixture, R"("factBindings": [],)",
                        R"("factBindings": [], "presentationBindings": [)" + binding + "],");
        expectSchemaValid(schema, withBindings);
        const std::string u64Max = "18446744073709551615";
        expectSchemaValid(schema, replaceOnce(withBindings, R"("repeatIndex":"0")",
                                              R"("repeatIndex":")" + u64Max + "\""));
        expectSchemaInvalid(
            schema, replaceOnce(withBindings, R"("repeatIndex":"0")", R"("repeatIndex":0)"));
        expectSchemaInvalid(
            schema, replaceOnce(withBindings, R"("repeatIndex":"0")", R"("repeatIndex":"00")"));
        expectSchemaInvalid(schema, replaceOnce(withBindings, R"("repeatIndex":"0")",
                                                R"("repeatIndex":"100000000000000000000")"));
        expectSchemaInvalid(schema, replaceOnce(withBindings, R"(,"groupMembers":[])", ""));
        expectSchemaInvalid(schema, replaceOnce(withBindings, R"("start":0)", R"("start":"0")"));
        expectSchemaInvalid(schema,
                            replaceOnce(withBindings, R"("phase":"tap")", R"("phase":"hold")"));
        expectSchemaInvalid(schema, replaceOnce(withBindings, R"("end":null)", R"("end":0.5)"));
    }
}

TEST_CASE("Chart v5 rejects a project path shared by Core and Animation imports",
          "[chart][candidate][cxt2]") {
    const auto text = readFile(std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests/fixtures" /
                               "chart_format_update/presentation_source.chart.json");
    REQUIRE(ChartV5Loader::load(text, {}).hasValue());
    const auto collision = replaceOnce(text, "templates/core.cxt", "templates/move-y.cxt");
    const auto result = ChartV5Loader::load(collision, {});
    REQUIRE_FALSE(result.document.has_value());
    const auto diagnostics = result.diagnostics.items();
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().code() == "cxt.import.duplicate");
    CHECK(diagnostics.front().fieldPath() == "$/cxtImports/0/source");
}

TEST_CASE("rr_cxt_v2_animation_source", "[chart][candidate][cxt2][rr-f547]") {
    using cuexis::chart::ProjectDocument;
    using cuexis::chart::resolveChartV5AnimationImports;
    constexpr auto documentPath = "templates/move-y.cxt";
    const auto source =
        accepted(chartText(gameplayPayload(), kObjects, "[]", "[]", kImports, kClipAlpha));
    const auto resolve = [&](std::string text, const ChartLimits& limits = {}) {
        return resolveChartV5AnimationImports(
            source, std::array{ProjectDocument{documentPath, std::move(text)}}, limits);
    };
    const auto expectError = [&](std::string text, std::string_view code, std::string_view path) {
        const auto result = resolve(std::move(text));
        CHECK_FALSE(result.hasValue());
        CHECK_FALSE(result.imports.has_value());
        const auto found = std::ranges::find_if(result.diagnostics.items(), [&](const auto& item) {
            return item.code() == code && item.fieldPath() == path;
        });
        REQUIRE(found != result.diagnostics.items().end());
        CHECK(std::ranges::any_of(found->context(), [&](const auto& item) {
            return item.key == "source" && item.value == documentPath;
        }));
        CHECK(std::ranges::any_of(found->context(), [](const auto& item) {
            return item.key == "import_id" && item.value == "import.one";
        }));
    };

    SECTION("project compile keeps static and generated values on the effective object") {
        const std::array documents{ProjectDocument{documentPath, kCxtAnimation}};
        const auto objects = replaceOnce(
            kObjects, R"("cuexis.renderable":)",
            R"("cuexis.animator":{"version":1,"layers":[],"templateBindings":[{"bindingId":"test.bind","template":{"domain":"animation-template","id":"import.one"},"startBeat":{"numerator":3,"denominator":1},"durationScale":{"numerator":2,"denominator":1},"weight":0.75,"priority":4}]},"cuexis.renderable":)");
        const auto compile = [&](const std::string& obj, const ChartLimits& limits = {}) {
            return cuexis::chart::compileChartV5Source(
                chartText(gameplayPayload(), obj, "[]", "[]", kImports, kClipAlpha), documents,
                limits);
        };
        const auto result = compile(objects);
        for (const auto& d : result.diagnostics.items()) {
            UNSCOPED_INFO(d.code() << " " << d.fieldPath());
        }
        REQUIRE(result.value);
        const auto& output = *result.value;
        const auto& object = output.source.objects.at(0);
        REQUIRE(object.components.renderable);
        CHECK(object.components.renderable->material.value == "material.note");
        CHECK(output.source.staticRenderables.at(0).ownerId == object.id.value);
        CHECK(output.source.staticRenderables.at(0).alpha == 128);
        CHECK(output.importedMaterials.at(0).id.value == "material.unused");
        REQUIRE(output.animation.clips.size() == 2);
        const auto& program = output.animation.objects.at(0);
        CHECK(program.objectId == object.id);
        const auto& layer = program.layers.at(0);
        const auto& group = layer.blendGroups.at(0);
        const auto& instance = group.instances.at(0);
        using namespace cuexis::chart;
        for (const auto& [identity, kind] :
             std::array{std::pair{layer.identity, GeneratedRecordKind::Layer},
                        std::pair{group.identity, GeneratedRecordKind::BlendGroup},
                        std::pair{instance.identity, GeneratedRecordKind::ClipInstance},
                        std::pair{instance.clipIdentity, GeneratedRecordKind::Clip}}) {
            const auto& generated = std::get<GeneratedAnimationIdentity>(identity);
            CHECK(generated.objectId == object.id.value);
            CHECK(generated.bindingId == "test.bind");
            CHECK(generated.templateId == "import.one");
            CHECK(generated.recordKind == kind);
        }
        CHECK(output.animation.clips.at(1).identity == instance.clipIdentity);
        CHECK(std::get<double>(
                  output.animation.clips.at(1).clip.tracks.at(0).segments.at(0).startValue) ==
              128.0 / 255.0);
        CHECK(layer.priority == 4);
        CHECK(group.weight == 0.75);
        CHECK(instance.iterations.count == 2);
        ChartLimits limits;
        limits.maxGeneratedAnimationRecords = 3;
        const auto rejected = compile(objects, limits);
        CHECK_FALSE(rejected.value);
        CHECK(hasCode(rejected.diagnostics, "chart.animation.generated_limit"));
    }

    SECTION("unique export selects typed Clip2 and original identity, even without a binding") {
        CHECK(source.animators.empty());
        CHECK(source.capabilityRequirements ==
              std::vector<std::string>{"cuexis.animation.clip.v2", "cuexis.animation.layers.v1",
                                       "cuexis.chart.v5", "cuexis.source.cxt.v2"});
        const auto loaded = resolve(kCxtAnimation);
        for (const auto& item : loaded.diagnostics.items()) {
            UNSCOPED_INFO(item.code() << " " << item.fieldPath());
        }
        REQUIRE(loaded.hasValue());
        const auto& imports = *loaded.imports;
        REQUIRE(imports.templates.size() == 1);
        const auto& entry = imports.templates.front();
        CHECK(entry.source == documentPath);
        CHECK(entry.importId == "import.one");
        CHECK(entry.animation.templateId == "import.one");
        CHECK(entry.animation.clip.id == "import.one");
        CHECK(entry.animation.application.iterations.count == 2);
        CHECK(entry.animation.application.fillMode == cuexis::chart::AnimationFillMode::Hold);
        const auto& track = entry.animation.clip.tracks.at(0);
        CHECK(track.property == cuexis::chart::AnimationProperty::MaterialOpacity);
        const auto& segment = track.segments.at(0);
        CHECK(std::get<double>(segment.startValue) == 128.0 / 255.0);
        CHECK(std::get<double>(segment.endValue) == 1.0);
        CHECK(segment.startSlope == 1.0);
        CHECK(segment.endSlope == 0.5);
        REQUIRE(imports.materials.size() == 1);
        CHECK(imports.materials.front().id.value == "material.unused");
        CHECK(imports.materials.front().fieldPath ==
              "$/animations/0/clip/stepTracks/0/steps/0/value");
        CHECK(source.staticRenderables.at(0).alpha == 128);
        const auto core = cuexis::chart::CxtV2Loader::expand(kCxtAnimation, {});
        CHECK_FALSE(core.chart.has_value());
        CHECK(hasCode(core.diagnostics, "cxt.v2.module_kind_unsupported"));
    }

    SECTION("the same module can export its discrete material clip") {
        const auto loaded =
            resolve(replaceOnce(kCxtAnimation, R"("kind":"animation","id":"alpha.export")",
                                R"("kind":"animation","id":"unused")"));
        REQUIRE(loaded.hasValue());
        const auto& imports = *loaded.imports;
        REQUIRE(imports.templates.size() == 1);
        const auto& animation = imports.templates.front().animation;
        CHECK(animation.clip.id == "import.one");
        CHECK(animation.application.iterations.count == 1);
        CHECK(animation.application.fillMode == cuexis::chart::AnimationFillMode::None);
        CHECK(animation.clip.tracks.empty());
        REQUIRE(animation.clip.stepTracks.size() == 1);
        const auto& track = animation.clip.stepTracks.front();
        CHECK(track.property == cuexis::chart::AnimationStepProperty::RenderMaterial);
        REQUIRE(track.steps.size() == 1);
        CHECK(track.steps.front().beat == cuexis::chart::RationalBeat::zero());
        REQUIRE(std::holds_alternative<cuexis::chart::AssetId>(track.steps.front().value));
        CHECK(std::get<cuexis::chart::AssetId>(track.steps.front().value).value ==
              "material.unused");
    }

    SECTION("native syntax rejects incompatible modules, definitions and export relations") {
        expectError(replaceOnce(kCxtAnimation, R"("version": 2)", R"("version": 1)"),
                    "cxt.version.unsupported", "$/version");
        expectError(replaceOnce(kCxtAnimation, R"("moduleKind": "animation")",
                                R"("moduleKind": "pattern")"),
                    "cxt.v2.module_kind_unsupported", "$/moduleKind");
        expectError(replaceOnce(kCxtAnimation, R"("moduleId": "import.one")",
                                R"("moduleId": "import.other")"),
                    "cxt.template.id_mismatch", "$/moduleId");
        expectError(
            replaceOnce(kCxtAnimation, R"([{"kind":"animation","id":"alpha.export"}])", "[]"),
            "cxt.v2.exports_invalid", "$/exports");
        expectError(replaceOnce(kCxtAnimation, R"("kind":"animation")", R"("kind":"pattern")"),
                    "cxt.v2.exports_invalid", "$/exports");
        expectError(replaceOnce(kCxtAnimation, R"("kind":"animation","id":"alpha.export")",
                                R"("kind":"animation","id":"gone")"),
                    "cxt.v2.exports_invalid", "$/exports/0/id");
        expectError(replaceOnce(kCxtAnimation, R"("id":"unused")", R"("id":"alpha.export")"),
                    "cxt.v2.id_duplicate", "$/animations/1/id");
        expectError(replaceOnce(kCxtAnimation, R"("parameters": [])", R"("parameters": [{}])"),
                    "cxt.v2.module_shape_invalid", "$/parameters");
        expectError(replaceOnce(kCxtAnimation, R"("requiredExtensions":[])",
                                R"("requiredExtensions":[{}])"),
                    "cxt.v2.extension_unsupported", "$/requiredExtensions");
        expectError(replaceOnce(kCxtAnimation, R"("clip":{"version":2)", R"("clip":{"version":1)"),
                    "chart.version.unsupported", "$/animations/0/clip/version");
        expectError(replaceOnce(kCxtAnimation, R"("property":"render.alpha")",
                                R"("property":"material.opacity")"),
                    "chart.animation.clip_invalid", "$/animations/1/clip/tracks/0/property");
        expectError(replaceOnce(kCxtAnimation, R"("coordinateSpace":"local")",
                                R"("coordinateSpace":"world")"),
                    "cxt.template.invalid", "$/animations/0/application/coordinateSpace");
        expectError(
            replaceOnce(kCxtAnimation, R"("blendMode":"override")", R"("blendMode":"additive")"),
            "chart.animation.additive_unsupported", "$/animations/0/clip/stepTracks");
        expectError(replaceOnce(kCxtAnimation, R"("endSlope":0.5)", R"("endSlope":-0.5)"),
                    "chart.animation.clip_invalid", "$/animations/1/clip/tracks/0/segments/0");
        for (const auto* token : {"255.0", "-1", "256"}) {
            expectError(replaceOnce(kCxtAnimation, R"("endValue":255)",
                                    R"("endValue":)" + std::string{token}),
                        "chart.animation.clip_invalid",
                        "$/animations/1/clip/tracks/0/segments/0/endValue");
        }
    }

    SECTION("snapshot lookup and cumulative budgets reject without a partial import") {
        const auto missing = resolveChartV5AnimationImports(source, {}, {});
        CHECK_FALSE(missing.hasValue());
        CHECK(hasCode(missing.diagnostics, "cxt.import.missing"));
        const auto duplicate = resolveChartV5AnimationImports(
            source,
            std::array{ProjectDocument{documentPath, kCxtAnimation},
                       ProjectDocument{"templates/MOVE-Y.cxt", kCxtAnimation}},
            {});
        CHECK_FALSE(duplicate.hasValue());
        CHECK(hasCode(duplicate.diagnostics, "cxt.import.duplicate"));
        ChartLimits limits;
        limits.maxAnimationClips = 3;
        limits.maxAnimationTracks = 3;
        limits.maxAnimationSegmentsAndSteps = 3;
        CHECK(resolve(kCxtAnimation, limits).hasValue());
        for (auto member : {&ChartLimits::maxAnimationClips, &ChartLimits::maxAnimationTracks,
                            &ChartLimits::maxAnimationSegmentsAndSteps}) {
            auto low = limits;
            low.*member = 2;
            const auto result = resolve(kCxtAnimation, low);
            CHECK_FALSE(result.imports.has_value());
            CHECK(hasCode(result.diagnostics, "chart.animation.generated_limit"));
        }
        limits.maxAnimationTemplateBytes = std::string_view{kCxtAnimation}.size() - 1;
        const auto tooLarge = resolve(kCxtAnimation, limits);
        CHECK_FALSE(tooLarge.imports.has_value());
        CHECK(hasCode(tooLarge.diagnostics, "cxt.budget.exceeded"));
    }
}
