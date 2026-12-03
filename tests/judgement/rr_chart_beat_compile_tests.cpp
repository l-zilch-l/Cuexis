#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/chart_v5_timing.hpp>
#include <cuexis/chart/timing_source_adapter.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>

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
         "judgePoints": 2, "combo": "increment"},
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
          {"phase": {"kind": "tap", "declarationOrdinal": WINDOW_ORDINAL},
           "startMs": -50, "endMs": 50}
        ]
      },
      "atomBindings": [], "solverProfileRef": "solver.one",
      "localClosePolicyToken": "local.close.t4.v1", "factBindingRefs": [],
      "requiredRefs": {"features": [], "capabilities": []},
      "noteType": "tap",
      "gradeTables": [{"phase": "tap", "gradeTable": "main"}],
      "scoring": []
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

auto loadChart(std::uint32_t windowOrdinal) -> chart::ChartV5SourceDocument {
    std::string text{kChart};
    constexpr std::string_view marker = "WINDOW_ORDINAL";
    const auto at = text.find(marker);
    REQUIRE(at != std::string::npos);
    text.replace(at, marker.size(), std::to_string(windowOrdinal));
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

void requireWindowRelationError(const cuexis::core::Result<BeatGameplayProduct>& result) {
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

    for (const auto ordinal : {1U, 2U}) {
        CAPTURE(ordinal);
        const auto document = loadChart(ordinal);
        REQUIRE(document.gameplay.requirements.size() == 1);
        const auto& row = document.gameplay.requirements.front();
        REQUIRE(row.phases.size() == 1);
        REQUIRE(row.phases.front() == chart::BeatPhaseSource{chart::BeatPhaseKind::tap, 1});
        REQUIRE(row.timing.phaseTargets.size() == 1);
        REQUIRE(row.timing.phaseTargets.front().phase == chart::BeatPhaseKind::tap);
        REQUIRE(row.timing.successWindows.size() == 1);
        const auto& window = row.timing.successWindows.front();
        REQUIRE(window.phase == chart::BeatPhaseSource{chart::BeatPhaseKind::tap, ordinal});
        REQUIRE(row.gradeTables.size() == 1);
        REQUIRE(row.gradeTables.front().phase == chart::BeatPhaseKind::tap);
        REQUIRE(row.identity.chartEntryId == direct.identity.chartEntryId);
        REQUIRE(row.identity.requirementLocalId == direct.identity.requirementLocalId);

        BeatRequirementSource adapted{};
        adapted.identity = direct.identity;
        adapted.beats.end = beat(row.timing.endBeat.numerator, row.timing.endBeat.denominator);
        const auto& target = row.timing.phaseTargets.front().beat;
        adapted.beats.phaseTargets = {{PhaseKind::tap, beat(target.numerator, target.denominator)}};
        adapted.successWindows = {
            {{PhaseKind::tap, window.phase.declarationOrdinal}, window.startMs, window.endMs}};
        adapted.gradeTables = {{PhaseKind::tap, row.gradeTables.front().gradeTable}};
        std::vector<BeatGradeTable> tables;
        for (const auto& input : document.gameplay.common.gradeTables) {
            BeatGradeTable out{input.id, input.exactStartMs, input.exactEndMs, {}};
            for (const auto& interval : input.intervals) {
                out.intervals.push_back({interval.grade, interval.startMs, interval.endMs});
            }
            tables.push_back(std::move(out));
        }
        const std::array chartAnchors{adapted.beats.phaseTargets.front().second, adapted.beats.end};
        const auto compiled = chart::compileChartTiming(document.timing, chartAnchors);
        REQUIRE(compiled);
        const auto declared = chart::makeChartTiming(document.timing);
        REQUIRE(declared);
        const auto timing = chart::makeTimingSource(*declared);
        REQUIRE(timing);
        const auto actual = graph.compile(timing->view(), compiled->map, adapted, tables);
        if (ordinal == 1) {
            REQUIRE(actual);
            checkRow(actual->rows.gph0, expected->rows.gph0);
            checkRows(actual->rows.gpr0, expected->rows.gpr0);
            checkRows(actual->rows.gpd0Patterns, expected->rows.gpd0Patterns);
            checkRows(actual->rows.gpd0Measures, expected->rows.gpd0Measures);
            checkRows(actual->rows.gpd0JudgementDomains, expected->rows.gpd0JudgementDomains);
            checkRows(actual->rows.grc0SolverProfiles, expected->rows.grc0SolverProfiles);
            REQUIRE(actual->requirements.size() == 1);
            CHECK(actual->requirements.front().timing == expected->requirements.front().timing);
        } else {
            requireWindowRelationError(actual);
            auto invalidDirect = direct;
            invalidDirect.successWindows.front().phase.declarationOrdinal = 2;
            requireWindowRelationError(
                graph.compile(directTiming, *directMap, invalidDirect, directTables));
        }
    }
}
