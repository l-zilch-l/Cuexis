#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/gameplay_packed/chart_beat_gameplay.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <catch2/catch_test_macros.hpp>

namespace {

namespace chart = cuexis::chart;
namespace timing = cuexis::timing;
namespace packed = cuexis::gameplay_packed;
using namespace cuexis::judgement;

// The T-11 parser carries the timing and scoring DTOs. The fixed graph context below supplies
// the already-merged declarations at the T-12 boundary, as the full source adapter will in T-13.
constexpr std::string_view kChart = R"chart({
  "format": "cuexis.chart",
  "version": 5,
  "chartId": "019c0000-0000-7abc-8def-000000000003",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "parameters": [],
  "templates": [],
  "behaviors": [],
  "animationTemplateImports": [],
  "animationClips": [],
  "objects": [],
  "requiredExtensions": [{"id":"cuexis.gameplay.v3","version":3}],
  "extensions": {},
  "gameplay":
{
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
        {"phase": "tap", "outcome": "hit", "grade": "Great", "qualifies": true,
         "judgePoints": 2, "combo": "increment"}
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
          {"phase": {"kind": "tap", "declarationOrdinal": 1},
           "startMs": -50, "endMs": 50}
        ]
      },
      "atomBindings": [], "solverProfileRef": "solver.one",
      "localClosePolicyToken": "local.close.t4.v1", "factBindingRefs": [],
      "requiredRefs": {"features": [], "capabilities": []},
      "noteType": "tap",
      "gradeTables": [{"phase": "tap", "gradeTable": "main"}],
      "scoring": [{"phase": "tap", "unit": "tap.solo"}]
    }
  ],
  "rankAssignment": {"mode": "explicit", "rows": []}
}
})chart";

auto beat(std::int64_t numerator, std::int64_t denominator) -> timing::RationalBeat {
    const auto value = timing::RationalBeat::create(numerator, denominator);
    REQUIRE(value);
    return *value;
}

auto loadChart(std::string_view text = kChart) -> chart::ChartV5SourceDocument {
    auto parsed = chart::ChartV5Loader::load(text, chart::ChartLimits{});
    for (const auto& diagnostic : parsed.diagnostics.items()) {
        UNSCOPED_INFO(diagnostic.fieldPath() << ": " << diagnostic.message());
    }
    REQUIRE(parsed.hasValue());
    return *parsed.document;
}

void checkRow(const GraphRow& actual, const GraphRow& expected) {
    REQUIRE(actual.size() == expected.size());
    for (std::size_t index = 0; index < actual.size(); ++index) {
        CAPTURE(index);
        std::visit(
            [&](const auto& atom) {
                using T = std::decay_t<decltype(atom)>;
                const auto* expectedAtom = std::get_if<T>(&expected[index]);
                REQUIRE(expectedAtom);
                if constexpr (std::is_same_v<T, GraphReference>) {
                    CHECK(atom.kind == expectedAtom->kind);
                    CHECK(atom.token == expectedAtom->token);
                } else {
                    CHECK(atom == *expectedAtom);
                }
            },
            actual[index]);
    }
}

void checkRows(const std::vector<GraphRow>& actual, const std::vector<GraphRow>& expected) {
    REQUIRE(actual.size() == expected.size());
    for (std::size_t index = 0; index < actual.size(); ++index) {
        CAPTURE(index);
        checkRow(actual[index], expected[index]);
    }
}

template <typename Product>
void requireWindowRelationError(const cuexis::core::Result<Product>& result) {
    REQUIRE_FALSE(result);
    CHECK(result.error().code() == "judgement.execution.relation_invalid");
    bool foundReason = false;
    bool foundPath = false;
    for (const auto& field : result.error().context()) {
        if (field.key == "reason") {
            CHECK(field.value == "invalid_relation");
            foundReason = true;
        }
        if (field.key == "fieldPath") {
            CHECK(field.value == "/gameplay/requirements/0/timing/successWindows/0/phase");
            foundPath = true;
        }
    }
    CHECK(foundReason);
    CHECK(foundPath);
}

struct GraphContext final {
    GameplaySource source;
    ScoreMode mode;
    LatePolicyParameters late;
    DeclaredCapabilitySet capabilities;
    FeatureClosure features;
    ClosureContributions contributions;
    CompileCapabilityContext compileCapabilities;
    ContentProfileLimits contentLimits;
    PatternCompileBudget patternBudget;
    runtime::PrepareGameplayLimits prepareLimits;

    GraphContext() {
        source.form = SourceForm::memory;
        source.provenanceToken = "chart-ordinal-fixture";
        source.document.sourceDocumentId = "doc.chart";
        source.document.chartVersion = 5;
        source.document.gameplayVersion = 3;
        source.document.judgementDomains.push_back(
            {"domain.one", "axis.xy", {{"x", -5, 5}}, FrameResolution::staticDeclaration, "", {}});
        source.document.solverProfiles.push_back({"solver.one",
                                                  "revision.one",
                                                  "coordinator.policy.greedy_v1",
                                                  {"first-eligible"},
                                                  {"priority.asc", "tieRank.asc"},
                                                  true,
                                                  {}});
        RequirementRecord requirement{};
        requirement.stableId = {"doc.chart", 0};
        requirement.identity = {"chart.entry.one", "invocation.one",    "__chart__",
                                "__object__",      {{"__direct__", 0}}, "req.one"};
        const auto action = RequiredActionRef::fromToken("action.one");
        const auto domain = DomainBindingRef::fromToken("domain.one");
        REQUIRE(action);
        REQUIRE(domain);
        requirement.requiredActions = {*action};
        requirement.domainBinding = *domain;
        requirement.judgementDomainId = "domain.one";
        requirement.solverProfileRef = "solver.one";
        requirement.localClosePolicyToken = "local.close.t4.v1";
        requirement.grace = {GraceResolutionPolicy::explicitDeclaration, "", false};
        requirement.phases = {{PhaseKind::tap, 1}};
        requirement.pattern = {"",
                               MatchPolicy::leftmostFirst,
                               PatternNodeDeclaration{PatternPrimitive::instant, {}},
                               {}};
        requirement.measure.components.push_back({PhaseKind::tap, "tap", {}, {}});
        source.document.requirements.push_back(std::move(requirement));

        mode = {
            "standard",
            100,
            90,
            10,
            ComboAction::reset,
            {{1, 1, 1}},
            {{PhaseKind::tap, Outcome::hit, std::string{"Good"}, true, 1, ComboAction::increment},
             {PhaseKind::tap, Outcome::hit, std::string{"Great"}, true, 2, ComboAction::increment},
             {PhaseKind::tap, Outcome::miss, {}, false, 0, ComboAction::keep}}};
        const auto measured = [](std::int64_t value) {
            return MeasuredParameter<TickSpan>::measured(TickSpan{value});
        };
        late.finalizationWatermark = measured(8);
        late.maxQueueHop = measured(4);
        late.windowCloseThreshold = measured(3);
        late.windowOpenThreshold = measured(2);
        late.policy = LateEventPolicy::queueNextTick;
    }

    [[nodiscard]] auto compile(timing::TimingSourceView timing, const timing::TimingMap& map,
                               const BeatRequirementSource& authored,
                               std::span<const BeatGradeTable> tables) const
        -> cuexis::core::Result<BeatGameplayProduct> {
        const BeatGameplaySourceView view{timing,
                                          {&source, 1},
                                          {},
                                          {},
                                          {&authored, 1},
                                          1,
                                          tables,
                                          {},
                                          mode,
                                          late,
                                          capabilities,
                                          features,
                                          contributions,
                                          "gameplay.execution.beat-us.v1",
                                          "gameplay.normalization.beat-us.v1",
                                          "coordinator.policy.greedy_v1"};
        return compileBeatGameplay(
            view, map, {compileCapabilities, contentLimits, patternBudget, prepareLimits});
    }
};

} // namespace

TEST_CASE("cuexis_rr_chart_beat_compile_ordinal", "[judgement][beat-us]") {
    const GraphContext graph;
    BeatRequirementSource direct{};
    direct.identity = graph.source.document.requirements.front().identity;
    direct.beats.end = beat(21, 10);
    direct.beats.phaseTargets = {{PhaseKind::tap, beat(2, 1)}};
    direct.gradeTables = {{PhaseKind::tap, "main"}};
    direct.scoring = {{PhaseKind::tap, std::string{"tap.solo"}}};
    direct.successWindows = {{{PhaseKind::tap, 1}, -50, 50}};
    const std::array anchors{direct.beats.phaseTargets.front().second, direct.beats.end};
    const timing::TimingSourceView directTiming{120.0, {}, {}};
    const auto directMap = timing::TimingMap::compile(directTiming, anchors);
    REQUIRE(directMap);
    const std::array directTables{
        BeatGradeTable{"main",
                       -10.0,
                       15.0,
                       {{"Good", -50.0, -10.0}, {"Great", -10.0, 10.0}, {"Good", 10.0, 50.0}}}};
    const auto expected = graph.compile(directTiming, *directMap, direct, directTables);
    REQUIRE(expected);
    REQUIRE(expected->rows.gpr0.size() == 1);
    CHECK_FALSE(expected->rows.gpr0.front().empty());
    CHECK(expected->normalizedScore.basis.jMax == 2);
    CHECK(expected->normalizedScore.basis.cMax == 1);

    auto document = loadChart();
    REQUIRE(document.gameplay.requirements.size() == 1);
    auto& row = document.gameplay.requirements.front();
    REQUIRE(row.phases.size() == 1);
    REQUIRE(row.phases.front() == chart::BeatPhaseSource{chart::BeatPhaseKind::tap, 1});
    REQUIRE(row.timing.successWindows.size() == 1);
    auto& window = row.timing.successWindows.front();
    REQUIRE(window.phase == chart::BeatPhaseSource{chart::BeatPhaseKind::tap, 1});
    const auto compileChart = [&] {
        auto resolved = graph.source;
        // The production adapter takes the phase declarations from the parsed DTO.
        resolved.document.requirements.front().phases.clear();
        const std::array placements{packed::ChartBeatRequirementPlacement{0, 0, 0}};
        return packed::compileChartBeatGameplay(document.timing, document.gameplay,
                                                {{std::move(resolved)},
                                                 placements,
                                                 1,
                                                 {},
                                                 {},
                                                 graph.late,
                                                 graph.capabilities,
                                                 graph.features,
                                                 graph.contributions},
                                                {graph.compileCapabilities, graph.contentLimits,
                                                 graph.patternBudget, graph.prepareLimits});
    };

    SECTION("TT-05 one typed Chart anchors both Step and Judgement") {
        const auto two = chart::RationalBeat::create(2, 1).value();
        const auto four = chart::RationalBeat::create(4, 1).value();
        document.timing.tempoEvents = {{chart::RationalBeat::zero(), four, 120, 240, 1, 1}};
        document.behaviors = {
            {.id = {"visibility"},
             .type = "behavior.event",
             .version = 2,
             .stepEvents = {{chart::BehaviorStepProperty::RenderVisible, two, true, {}}}}};
        const std::array placements{packed::ChartBeatRequirementPlacement{0, 0, 0}};
        const auto both =
            packed::compileChartBeatGameplay(document,
                                             {{graph.source},
                                              placements,
                                              1,
                                              {},
                                              {},
                                              graph.late,
                                              graph.capabilities,
                                              graph.features,
                                              graph.contributions},
                                             {graph.compileCapabilities, graph.contentLimits,
                                              graph.patternBudget, graph.prepareLimits});
        REQUIRE(both);
        REQUIRE(both->stepBehaviors.size() == 1);
        const auto& tracks = both->stepBehaviors.front().stepTracks;
        REQUIRE(tracks.size() == 1);
        REQUIRE(tracks.front().savedTicks == std::vector<std::int64_t>{810930});
        REQUIRE(both->gameplay.requirements.size() == 1);
        const auto& targets = both->gameplay.requirements.front().timing.phaseTargets;
        REQUIRE(targets.size() == 1);
        CHECK(targets.front().chartTick.value() == tracks.front().savedTicks.front());
        const auto sample = both->timing.map.timeToBeat(timing::TimeUs{810930});
        REQUIRE(sample);
        CHECK(sample->beat < 2.0);
    }

    SECTION("parsed declarations and windows yield the direct canonical rows") {
        const auto actual = compileChart();
        REQUIRE(actual);
        const auto& gameplay = actual->gameplay;
        checkRow(gameplay.rows.gph0, expected->rows.gph0);
        checkRows(gameplay.rows.gpr0, expected->rows.gpr0);
        checkRows(gameplay.rows.gpd0Patterns, expected->rows.gpd0Patterns);
        checkRows(gameplay.rows.gpd0Measures, expected->rows.gpd0Measures);
        checkRows(gameplay.rows.gpd0JudgementDomains, expected->rows.gpd0JudgementDomains);
        checkRows(gameplay.rows.gpd0MergedDeclarations, expected->rows.gpd0MergedDeclarations);
        checkRows(gameplay.rows.grc0Resources, expected->rows.grc0Resources);
        checkRows(gameplay.rows.grc0Relations, expected->rows.grc0Relations);
        checkRows(gameplay.rows.grc0SolverProfiles, expected->rows.grc0SolverProfiles);
        checkRows(gameplay.rows.grc0FactBindings, expected->rows.grc0FactBindings);
        checkRows(gameplay.rows.grc0Claims, expected->rows.grc0Claims);
        REQUIRE(gameplay.requirements.size() == 1);
        CHECK(gameplay.requirements.front().phases == expected->requirements.front().phases);
        CHECK(gameplay.requirements.front().timing == expected->requirements.front().timing);
        REQUIRE(gameplay.beatKeys.size() == 1);
        CHECK(gameplay.beatKeys.front().phaseTargets == expected->beatKeys.front().phaseTargets);
        CHECK(gameplay.normalizedScore.basis.jMax == 2);
        CHECK(gameplay.normalizedScore.basis.cMax == 1);
        REQUIRE(gameplay.normalizedScore.units.size() == 1);
        CHECK(gameplay.normalizedScore.units.front().phaseIndices == std::vector<std::uint32_t>{0});
        REQUIRE(expected->normalizedScore.units.size() == 1);
        CHECK(expected->normalizedScore.units.front().phaseIndices ==
              std::vector<std::uint32_t>{0});
    }
    SECTION("GP-01 typed grade tables, intervals and score rules retain canonical ordering") {
        // Both tables and all intervals/rules enter through the T-11 parser. The secondary
        // table uses asymmetric half-tick endpoints and two intervals sharing one endpoint.
        std::string json{kChart};
        const auto at = json.find(R"({"id": "main", "exact")");
        REQUIRE(at != std::string::npos);
        json.insert(at, R"({"id":"zeta","exact":{"startMs":-0.0015,"endMs":0.0025},
          "intervals":[{"grade":"Great","startMs":0.0015,"endMs":0.0065},
                       {"grade":"Good","startMs":-0.0035,"endMs":0.0015}]},)");
        document = loadChart(json);
        for (int order = 0; order < 2; ++order) {
            const auto result = compileChart();
            REQUIRE(result);
            const auto& score = result->gameplay.normalizedScore;
            REQUIRE(score.gradeTables.size() == 2);
            const auto& main = score.gradeTables[0];
            const auto& zeta = score.gradeTables[1];
            CHECK(main.id == "main");
            CHECK(main.exactStart == -10000);
            CHECK(main.exactEnd == 15000);
            REQUIRE(main.intervals.size() == 3);
            const std::array bounds{-50000, -10000, 10000, 50000};
            const std::array<std::string_view, 3> grades{"Good", "Great", "Good"};
            for (std::size_t i = 0; i < 3; ++i) {
                CHECK(main.intervals[i].start == bounds[i]);
                CHECK(main.intervals[i].end == bounds[i + 1]);
                CHECK(main.intervals[i].grade == grades[i]);
            }
            CHECK(zeta.id == "zeta");
            CHECK(zeta.exactStart == -2);
            CHECK(zeta.exactEnd == 2);
            REQUIRE(zeta.intervals.size() == 2);
            CHECK(zeta.intervals[0].start == -4);
            CHECK(zeta.intervals[0].end == 2);
            CHECK(zeta.intervals[0].grade == "Good");
            CHECK(zeta.intervals[1].start == 2);
            CHECK(zeta.intervals[1].end == 6);
            CHECK(zeta.intervals[1].grade == "Great");
            REQUIRE(score.mode.rules.size() == 3);
            for (std::size_t i = 0; i < 3; ++i) {
                const auto& rule = score.mode.rules[i];
                CHECK(rule.phase == PhaseKind::tap);
                CHECK(rule.outcome == (i == 2 ? Outcome::miss : Outcome::hit));
                CHECK(rule.grade ==
                      (i == 2 ? std::nullopt : std::optional<std::string>{grades[i]}));
                CHECK(rule.qualifies == (i != 2));
                CHECK(rule.judgePoints == (i == 2 ? 0 : i + 1));
                CHECK(rule.combo == (i == 2 ? ComboAction::keep : ComboAction::increment));
            }
            REQUIRE(score.units.size() == 1);
            CHECK(score.units.front().phaseIndices == std::vector<std::uint32_t>{0});
            auto& common = document.gameplay.common;
            std::reverse(common.gradeTables.begin(), common.gradeTables.end());
            for (auto& table : common.gradeTables)
                std::reverse(table.intervals.begin(), table.intervals.end());
            std::reverse(common.scoreMode->rules.begin(), common.scoreMode->rules.end());
        }
    }
    SECTION("GP-01 legal source loses an Exact band or interval only at quantization") {
        for (bool exact : {true, false}) {
            std::string json{kChart};
            const auto replace = [&](std::string_view old, std::string_view value) {
                const auto pos = json.find(old);
                REQUIRE(pos != std::string::npos);
                json.replace(pos, old.size(), value);
            };
            if (exact)
                replace(R"("exact": {"startMs": -10, "endMs": 15})",
                        R"("exact":{"startMs":-0.001,"endMs":0.0004})");
            else
                replace(R"("startMs": -50, "endMs": -10)", R"("startMs":-10.0004,"endMs":-10)");
            document = loadChart(json);
            const auto result = compileChart();
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "judgement.execution.relation_invalid");
            const std::string_view reason = exact ? "exact_band" : "interval_collapsed";
            const std::string_view path = exact ? "/gameplay/common/gradeTables/0/exact"
                                                : "/gameplay/common/gradeTables/0/intervals/0";
            const auto& ctx = result.error().context();
            CHECK(std::any_of(ctx.begin(), ctx.end(), [&](const auto& c) {
                return c.key == "reason" && c.value == reason;
            }));
            CHECK(std::any_of(ctx.begin(), ctx.end(), [&](const auto& c) {
                return c.key == "fieldPath" && c.value == path;
            }));
        }
    }
    SECTION("changing only the parsed ordinal rejects both entries") {
        window.phase.declarationOrdinal = 2;
        requireWindowRelationError(compileChart());
        direct.successWindows.front().phase.declarationOrdinal = 2;
        requireWindowRelationError(graph.compile(directTiming, *directMap, direct, directTables));
    }
    SECTION("changing only the parsed kind reaches the author relation check") {
        window.phase.kind = chart::BeatPhaseKind::head;
        requireWindowRelationError(compileChart());
    }
}
