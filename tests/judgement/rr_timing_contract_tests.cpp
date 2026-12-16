//  T-12 candidate timing and author compiler contract.
//
//  Built only in the candidate configuration: the file includes the build-only Chart v5 source
//  values and the compile-side compiler header, neither of which exists in the default build.

#include <catch2/catch_test_macros.hpp>
#include <cuexis/judgement/compile/legacy_beat_mapping.hpp>

#include "advance_testing.hpp"

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/chart_v5_timing.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>
#include <cuexis/judgement/gameplay_assembler.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/prepared_identity.hpp>
#include <cuexis/timing/timing_map.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using cuexis::chart::ChartTimingSource;
using cuexis::judgement::BeatGameplaySourceView;
using cuexis::judgement::BeatGradeSelection;
using cuexis::judgement::BeatGradeTable;
using cuexis::judgement::BeatMeasureDefinition;
using cuexis::judgement::BeatNoteType;
using cuexis::judgement::BeatRequirementSource;
using cuexis::judgement::BeatWindow;
using cuexis::judgement::CapabilityRef;
using cuexis::judgement::ClosureContributions;
using cuexis::judgement::CompileCapabilityContext;
using cuexis::judgement::CompiledBeatKeys;
using cuexis::judgement::ContentProfileLimits;
using cuexis::judgement::DeclarationKind;
using cuexis::judgement::DeclarationRef;
using cuexis::judgement::DeclaredCapabilitySet;
using cuexis::judgement::FeatureClosure;
using cuexis::judgement::FeatureRef;
using cuexis::judgement::FrameResolution;
using cuexis::judgement::GameplayCompileContext;
using cuexis::judgement::GameplaySource;
using cuexis::judgement::GraceDeclaration;
using cuexis::judgement::GraceResolutionPolicy;
using cuexis::judgement::GraphAtom;
using cuexis::judgement::GraphReference;
using cuexis::judgement::GraphRow;
using cuexis::judgement::JudgementAxisRange;
using cuexis::judgement::JudgementDomainRecord;
using cuexis::judgement::LatePolicyParameters;
using cuexis::judgement::LocalDeclaration;
using cuexis::judgement::MatchPolicy;
using cuexis::judgement::MeasureComponentDeclaration;
using cuexis::judgement::MeasureSpecDeclaration;
using cuexis::judgement::PatternDeclaration;
using cuexis::judgement::PatternNodeDeclaration;
using cuexis::judgement::PatternPrimitive;
using cuexis::judgement::PhaseDeclaration;
using cuexis::judgement::PhaseKind;
using cuexis::judgement::PreparedGrace;
using cuexis::judgement::ReferenceScope;
using cuexis::judgement::RequiredRefs;
using cuexis::judgement::RequirementIdentity;
using cuexis::judgement::RequirementRecord;
using cuexis::judgement::ScoreMode;
using cuexis::judgement::ScoreRuleRow;
using cuexis::judgement::SourceForm;
using cuexis::judgement::StableDeclarationId;
using cuexis::judgement::TickSpan;
using cuexis::timing::RationalBeat;
using cuexis::timing::TimingMap;
using cuexis::timing::TimingSourceView;

auto beat(std::int64_t numerator, std::int64_t denominator) -> RationalBeat {
    auto created = RationalBeat::create(numerator, denominator);
    REQUIRE(created);
    return *created;
}

auto chartBeat(std::int64_t numerator, std::int64_t denominator) -> cuexis::chart::RationalBeat {
    auto created = cuexis::chart::RationalBeat::create(numerator, denominator);
    REQUIRE(created);
    return *created;
}

auto reasonOf(const cuexis::core::Error& error) -> std::string {
    for (const auto& context : error.context()) {
        if (context.key == "reason") {
            return context.value;
        }
    }
    return {};
}

auto fieldPathOf(const cuexis::core::Error& error, std::string_view key = "fieldPath")
    -> std::string {
    for (const auto& context : error.context()) {
        if (context.key == key) {
            return context.value;
        }
    }
    return {};
}

struct TimingFixture final {
    double defaultBpm{120.0};
    std::vector<cuexis::timing::TempoEvent> tempos;
    std::vector<cuexis::timing::Stop> stops;

    [[nodiscard]] auto view() const -> TimingSourceView {
        return TimingSourceView{defaultBpm, tempos, stops};
    }
};

void addFixtureGraphContext(GameplaySource& source) {
    source.document.judgementDomains.push_back(
        {"domain.t12", "axis.xy", {{"x", -5, 5}}, FrameResolution::staticDeclaration, "", {}});
    source.document.solverProfiles.push_back({"solver.t12",
                                              "revision.one",
                                              "coordinator.policy.greedy_v1",
                                              {"first-eligible"},
                                              {"priority.asc", "tieRank.asc"},
                                              true,
                                              {}});
}

void bindFixtureGraphContext(RequirementRecord& requirement) {
    requirement.judgementDomainId = "domain.t12";
    requirement.solverProfileRef = "solver.t12";
    requirement.localClosePolicyToken = "local.close.t4.v1";
    requirement.grace = {GraceResolutionPolicy::explicitDeclaration, "", false};
    const auto action = cuexis::judgement::RequiredActionRef::fromToken("action.primary");
    REQUIRE(action);
    requirement.requiredActions = {*action};
    const auto domain = cuexis::judgement::DomainBindingRef::fromToken("domain.t12");
    REQUIRE(domain);
    requirement.domainBinding = *domain;
}

struct AuthoredFixture final {
    GameplaySource source;
    BeatRequirementSource authored;
    std::vector<PatternDeclaration> patterns;
    std::vector<cuexis::judgement::BeatMeasureDefinition> measures;
    ScoreMode mode;
    cuexis::judgement::LatePolicyParameters latePolicy;
    std::vector<cuexis::judgement::BeatGradeTable> gradeTables;
    std::vector<cuexis::judgement::BeatNoteType> noteTypes;
    std::vector<GameplaySource> sources;
    std::vector<PhaseDeclaration> phases;
    //  The view borrows these sets; the fixture owns them so the reference members stay valid for
    //  the whole synchronous compile call.
    cuexis::judgement::DeclaredCapabilitySet declaredCapabilities;
    cuexis::judgement::FeatureClosure declaredFeatures;
    cuexis::judgement::ClosureContributions closureContributions;

    AuthoredFixture() {
        source.form = cuexis::judgement::SourceForm::memory;
        source.provenanceToken = "t-12-test";
        source.document.sourceDocumentId = "doc";
        source.document.chartVersion = 5;
        source.document.gameplayVersion = 3;
        addFixtureGraphContext(source);

        phases.push_back(PhaseDeclaration{PhaseKind::tap, 0});

        RequirementRecord requirement{};
        requirement.stableId = cuexis::judgement::StableDeclarationId{"doc", 0};
        requirement.identity = cuexis::judgement::RequirementIdentity{
            "entry", "invocation", "__chart__", "__object__", {}, "local"};
        requirement.phases = phases;
        requirement.pattern =
            PatternDeclaration{"",
                               MatchPolicy::leftmostFirst,
                               PatternNodeDeclaration{PatternPrimitive::instant, {}},
                               {}};
        requirement.measure.components.push_back(
            MeasureComponentDeclaration{PhaseKind::tap, "", {}, std::nullopt});
        requirement.requiresReleaseTailSemantics = false;
        bindFixtureGraphContext(requirement);
        source.document.requirements.push_back(std::move(requirement));

        authored.identity = source.document.requirements.front().identity;
        authored.beats.end = beat(2, 1);
        authored.beats.phaseTargets.push_back({PhaseKind::tap, beat(1, 1)});
        authored.successWindows.push_back(
            BeatWindow{PhaseDeclaration{PhaseKind::tap, 0}, -50.0, 50.0});
        authored.gradeTables.push_back(BeatGradeSelection{PhaseKind::tap, "main"});

        gradeTables.push_back(
            BeatGradeTable{"main", -1.0, 1.0, {{"Good", -50.0, 0.0}, {"Bad", 0.0, 50.0}}});

        mode.id = "mode.test";
        mode.total = 1000;
        mode.mj = 1000;
        mode.mc = 0;
        mode.onExhausted = cuexis::judgement::ComboAction::keep;
        mode.comboRewards.push_back(cuexis::judgement::ComboRewardSegment{1, 0, 0});
        mode.rules.push_back(ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::miss,
                                          std::nullopt, true, 0,
                                          cuexis::judgement::ComboAction::keep});
        mode.rules.push_back(ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::hit,
                                          std::string{"Good"}, true, 10,
                                          cuexis::judgement::ComboAction::increment});
        mode.rules.push_back(ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::hit,
                                          std::string{"Bad"}, true, 5,
                                          cuexis::judgement::ComboAction::keep});

        const auto measured = [](std::int64_t value) {
            return cuexis::judgement::MeasuredParameter<cuexis::judgement::TickSpan>::measured(
                cuexis::judgement::TickSpan{value});
        };
        latePolicy.finalizationWatermark = measured(0);
        latePolicy.maxQueueHop = measured(0);
        latePolicy.windowCloseThreshold = measured(0);
        latePolicy.windowOpenThreshold = measured(0);
        latePolicy.policy = cuexis::judgement::LateEventPolicy::rejectLate;

        sources.push_back(source);
    }

    [[nodiscard]] auto view(const TimingFixture& timing) const -> BeatGameplaySourceView {
        return BeatGameplaySourceView{timing.view(),
                                      sources,
                                      patterns,
                                      measures,
                                      {&authored, 1},
                                      1,
                                      gradeTables,
                                      noteTypes,
                                      mode,
                                      latePolicy,
                                      declaredCapabilities,
                                      declaredFeatures,
                                      closureContributions,
                                      "gameplay.execution.beat-us.v1",
                                      "gameplay.normalization.beat-us.v1",
                                      "coordinator.policy.greedy_v1"};
    }

    [[nodiscard]] auto
    context(const CompileCapabilityContext& capabilities, const ContentProfileLimits& contentLimits,
            const cuexis::judgement::PatternCompileBudget& patternBudget,
            const cuexis::judgement::runtime::PrepareGameplayLimits& prepareLimits) const
        -> GameplayCompileContext {
        return GameplayCompileContext{capabilities, contentLimits, patternBudget, prepareLimits};
    }
};

struct CompileFixture final {
    CompileCapabilityContext capabilities;
    ContentProfileLimits contentLimits;
    cuexis::judgement::PatternCompileBudget patternBudget;
    cuexis::judgement::runtime::PrepareGameplayLimits prepareLimits;
    AuthoredFixture authored;
    TimingFixture timing;

    [[nodiscard]] auto map() const -> cuexis::core::Result<TimingMap> {
        const std::vector<RationalBeat> anchors{
            authored.authored.beats.end, authored.authored.beats.phaseTargets.front().second};
        return TimingMap::compile(timing.view(), anchors);
    }
};

} // namespace

//  ---------------------------------------------------------------------------------------------
//  T-12 GP-01/02/04: the product -> Prepared bridge and the runtime trace recorder.
//
//  The compile test above stops at `BeatGameplayProduct`. The helpers below publish that product as
//  an owning `runtime::PreparedGameplay` with a dummy timebase / identity and the default prepare
//  limits, then drive the delivered `runtime::AdvanceKernel` through
//  receiveCanonicalBatch -> advance/advanceStopCut. The authored fixtures are source values only;
//  every requirement, window, grade table and scoring unit below comes out of
//  `compileBeatGameplay`.
//  ---------------------------------------------------------------------------------------------

namespace {

namespace rt = cuexis::judgement::runtime;

using cuexis::judgement::BeatGameplayProduct;
using cuexis::judgement::BeatNoteType;
using cuexis::judgement::BeatRequirementSource;
using cuexis::judgement::BeatScoreSelection;
using cuexis::judgement::Outcome;
using cuexis::judgement::PhaseDeclaration;
using cuexis::judgement::PhaseKind;
using cuexis::judgement::RequirementRecord;
using cuexis::judgement::SettlementEvent;
using cuexis::judgement::Tick;
using cuexis::judgement::TimingDirection;

constexpr auto kUngraded = std::numeric_limits<std::uint32_t>::max();

auto queueLatePolicy() -> cuexis::judgement::LatePolicyParameters {
    const auto measured = [](std::int64_t value) {
        return cuexis::judgement::MeasuredParameter<cuexis::judgement::TickSpan>::measured(
            cuexis::judgement::TickSpan{value});
    };
    cuexis::judgement::LatePolicyParameters policy;
    policy.finalizationWatermark = measured(8);
    policy.maxQueueHop = measured(4);
    policy.windowCloseThreshold = measured(3);
    policy.windowOpenThreshold = measured(2);
    policy.policy = cuexis::judgement::LateEventPolicy::queueNextTick;
    return policy;
}

auto tapRule(std::string grade, std::uint32_t judgePoints, cuexis::judgement::ComboAction combo)
    -> cuexis::judgement::ScoreRuleRow {
    return cuexis::judgement::ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::move(grade),
                                           true,           judgePoints,  combo};
}

auto tapMissRule() -> cuexis::judgement::ScoreRuleRow {
    return cuexis::judgement::ScoreRuleRow{PhaseKind::tap,
                                           Outcome::miss,
                                           std::nullopt,
                                           false,
                                           0,
                                           cuexis::judgement::ComboAction::keep};
}

auto scoreMode(std::uint32_t total, std::uint32_t mj, std::uint32_t mc,
               std::vector<cuexis::judgement::ScoreRuleRow> rules) -> cuexis::judgement::ScoreMode {
    cuexis::judgement::ScoreMode mode;
    mode.id = "mode.t12";
    mode.total = total;
    mode.mj = mj;
    mode.mc = mc;
    mode.onExhausted = cuexis::judgement::ComboAction::reset;
    mode.comboRewards.push_back(cuexis::judgement::ComboRewardSegment{1, 1, 1});
    mode.rules = std::move(rules);
    return mode;
}

auto gp01Mode() -> cuexis::judgement::ScoreMode {
    return scoreMode(100, 90, 10,
                     {tapRule("Good", 1, cuexis::judgement::ComboAction::increment),
                      tapRule("Great", 2, cuexis::judgement::ComboAction::increment),
                      tapMissRule()});
}

auto gp01FiveMode() -> cuexis::judgement::ScoreMode {
    return scoreMode(100, 90, 10,
                     {tapRule("G1", 1, cuexis::judgement::ComboAction::increment),
                      tapRule("G2", 2, cuexis::judgement::ComboAction::increment),
                      tapRule("G3", 3, cuexis::judgement::ComboAction::increment),
                      tapRule("G4", 4, cuexis::judgement::ComboAction::increment),
                      tapRule("G5", 5, cuexis::judgement::ComboAction::increment), tapMissRule()});
}

//  The "unselected table" sample: the requirement declares a tap Measure component but selects no
//  table, and the mode carries no qualified rule for the phase, so the phase is not a scoring unit.
auto gp01UnselectedMode() -> cuexis::judgement::ScoreMode {
    return scoreMode(100, 90, 10, {tapMissRule()});
}

auto gp02Mode() -> cuexis::judgement::ScoreMode {
    using cuexis::judgement::ComboAction;
    using cuexis::judgement::ScoreRuleRow;
    std::vector<ScoreRuleRow> rules{
        ScoreRuleRow{PhaseKind::head, Outcome::hit, std::nullopt, true, 2, ComboAction::increment},
        ScoreRuleRow{PhaseKind::head, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::nullopt, true, 2, ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::string{"break"}, true, 2,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::string{"break"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::string{"release"}, true, 2,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::string{"release"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::hit, std::string{"break"}, true, 6,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::string{"break"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::hit, std::string{"release"}, true, 6,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::string{"release"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
    };
    return scoreMode(100, 90, 10, std::move(rules));
}

auto gp04Mode() -> cuexis::judgement::ScoreMode {
    return scoreMode(1000000, 900000, 100000,
                     {tapRule("A", 2, cuexis::judgement::ComboAction::increment),
                      tapRule("B", 5, cuexis::judgement::ComboAction::increment),
                      tapRule("solo", 3, cuexis::judgement::ComboAction::increment),
                      tapMissRule()});
}

auto gp01MainTable() -> cuexis::judgement::BeatGradeTable {
    return cuexis::judgement::BeatGradeTable{
        "main",
        -10.0,
        15.0,
        {{"Good", -50.0, -10.0}, {"Great", -10.0, 10.0}, {"Good", 10.0, 50.0}}};
}

auto gp01FiveTable() -> cuexis::judgement::BeatGradeTable {
    return cuexis::judgement::BeatGradeTable{"five",
                                             -10.0,
                                             10.0,
                                             {{"G1", -50.0, -30.0},
                                              {"G2", -30.0, -10.0},
                                              {"G3", -10.0, 10.0},
                                              {"G4", 10.0, 30.0},
                                              {"G5", 30.0, 50.0}}};
}

auto gp02Table() -> cuexis::judgement::BeatGradeTable {
    //  Author fields are milliseconds; the compile step quantizes them by 1000 into tick (us)
    //  endpoints, so these values become the contract's [-154,0)/[0,20) tick intervals and the
    //  Exact [-10,15) tick band.
    return cuexis::judgement::BeatGradeTable{
        "main", -0.010, 0.015, {{"break", -0.154, 0.0}, {"release", 0.0, 0.020}}};
}

auto gp04Table(std::string id) -> cuexis::judgement::BeatGradeTable {
    const std::string grade = id;
    return cuexis::judgement::BeatGradeTable{std::move(id), 0.0, 1.0, {{grade, 0.0, 1.0}}};
}

struct WindowSpec final {
    PhaseDeclaration phase;
    std::int64_t startTick{};
    std::int64_t endTick{};
};

struct RuntimeRequirementSpec final {
    std::string name;
    std::vector<PhaseDeclaration> phases;
    std::vector<std::pair<PhaseKind, std::int64_t>> targets;
    std::int64_t endTick{};
    std::optional<std::pair<std::int64_t, std::int64_t>> bodyTicks;
    std::vector<WindowSpec> windows;
    std::vector<PhaseKind> measuredPhases;
    std::optional<std::string> noteType;
    std::vector<cuexis::judgement::BeatGradeSelection> gradeSelections;
    std::vector<BeatScoreSelection> scoring;
    std::string channel{"channel.zero"};
    bool press{true};
    bool release{false};
};

//  One authored source document, its typed timing rows and the compile context. The only beat unit
//  is BPM 120 = 500000 us, so an authored beat is `tick/500000`; every boundary used is passed to
//  the timing map as a required anchor.
struct RuntimeAuthorFixture final {
    std::vector<cuexis::judgement::GameplaySource> sources;
    std::vector<BeatRequirementSource> rows;
    std::vector<PatternDeclaration> patterns;
    std::vector<BeatMeasureDefinition> measures;
    std::uint32_t entityCount{1};
    std::vector<BeatNoteType> noteTypes;
    std::vector<cuexis::judgement::BeatGradeTable> gradeTables;
    cuexis::judgement::ScoreMode mode;
    cuexis::judgement::LatePolicyParameters latePolicy;
    TimingFixture timing;
    std::vector<RationalBeat> anchors;
    CompileCapabilityContext capabilities;
    ContentProfileLimits contentLimits;
    cuexis::judgement::PatternCompileBudget patternBudget;
    rt::PrepareGameplayLimits prepareLimits;
    //  The view borrows these sets; the fixture owns them for the synchronous compile call.
    cuexis::judgement::DeclaredCapabilitySet declaredCapabilities;
    cuexis::judgement::FeatureClosure declaredFeatures;
    cuexis::judgement::ClosureContributions closureContributions;
    std::uint32_t nextOrdinal{0};

    RuntimeAuthorFixture() {
        cuexis::judgement::GameplaySource source;
        source.form = cuexis::judgement::SourceForm::memory;
        source.provenanceToken = "t-12-gp";
        source.document.sourceDocumentId = "doc.t12";
        source.document.chartVersion = 5;
        source.document.gameplayVersion = 3;
        addFixtureGraphContext(source);
        sources.push_back(std::move(source));
        latePolicy = queueLatePolicy();
    }

    auto tickBeat(std::int64_t tick) -> RationalBeat {
        auto created = RationalBeat::create(tick, 500000);
        REQUIRE(created);
        return *created;
    }

    void anchor(std::int64_t tick) {
        anchors.push_back(tickBeat(tick));
    }

    void addRequirement(RuntimeRequirementSpec spec) {
        auto& document = sources.front().document;
        RequirementRecord requirement{};
        requirement.stableId = cuexis::judgement::StableDeclarationId{"doc.t12", nextOrdinal++};
        requirement.identity = cuexis::judgement::RequirementIdentity{
            "chart.t12", "invocation.t12", "module.t12", "export.t12", {}, spec.name};
        requirement.phases = spec.phases;
        requirement.requiresReleaseTailSemantics =
            std::any_of(spec.phases.begin(), spec.phases.end(), [](const PhaseDeclaration& phase) {
                return phase.kind == PhaseKind::tail;
            });
        requirement.pattern = cuexis::judgement::PatternDeclaration{
            "",
            cuexis::judgement::MatchPolicy::leftmostFirst,
            cuexis::judgement::PatternNodeDeclaration{cuexis::judgement::PatternPrimitive::instant,
                                                      {}},
            {}};
        for (const auto phase : spec.measuredPhases) {
            requirement.measure.components.push_back(
                cuexis::judgement::MeasureComponentDeclaration{phase, "", {}, std::nullopt});
        }
        const auto binding = [&spec](cuexis::judgement::InputAction action) {
            return cuexis::judgement::AtomBinding{"atom." + std::string{"input"},
                                                  "domain.t12",
                                                  "keyboard",
                                                  spec.channel,
                                                  action,
                                                  std::nullopt,
                                                  false};
        };
        if (spec.press) {
            requirement.atomBindings.push_back(binding(cuexis::judgement::InputAction::press));
        }
        if (spec.release) {
            requirement.atomBindings.push_back(binding(cuexis::judgement::InputAction::release));
        }
        bindFixtureGraphContext(requirement);
        document.requirements.push_back(std::move(requirement));

        anchor(spec.endTick);
        if (spec.bodyTicks) {
            anchor(spec.bodyTicks->first);
            anchor(spec.bodyTicks->second);
        }
        for (const auto& target : spec.targets) {
            anchor(target.second);
        }

        BeatRequirementSource row;
        row.identity = document.requirements.back().identity;
        row.beats.end = tickBeat(spec.endTick);
        if (spec.bodyTicks) {
            row.beats.body = std::pair<RationalBeat, RationalBeat>{
                tickBeat(spec.bodyTicks->first), tickBeat(spec.bodyTicks->second)};
        }
        for (const auto& target : spec.targets) {
            row.beats.phaseTargets.push_back(
                std::pair<PhaseKind, RationalBeat>{target.first, tickBeat(target.second)});
        }
        for (const auto& window : spec.windows) {
            std::optional<std::int64_t> targetTick;
            for (const auto& target : spec.targets) {
                if (target.first == window.phase.kind) {
                    targetTick = target.second;
                }
            }
            REQUIRE(targetTick.has_value());
            row.successWindows.push_back(cuexis::judgement::BeatWindow{
                window.phase, static_cast<double>(window.startTick - *targetTick) / 1000.0,
                static_cast<double>(window.endTick - *targetTick) / 1000.0});
        }
        row.noteType = spec.noteType;
        row.gradeTables = spec.gradeSelections;
        row.scoring = spec.scoring;
        rows.push_back(std::move(row));
    }

    [[nodiscard]] auto view() const -> cuexis::judgement::BeatGameplaySourceView {
        return cuexis::judgement::BeatGameplaySourceView{timing.view(),
                                                         sources,
                                                         patterns,
                                                         measures,
                                                         rows,
                                                         entityCount,
                                                         gradeTables,
                                                         noteTypes,
                                                         mode,
                                                         latePolicy,
                                                         declaredCapabilities,
                                                         declaredFeatures,
                                                         closureContributions,
                                                         "gameplay.execution.beat-us.v1",
                                                         "gameplay.normalization.beat-us.v1",
                                                         "coordinator.policy.greedy_v1"};
    }

    [[nodiscard]] auto map() const -> cuexis::core::Result<TimingMap> {
        auto sorted = anchors;
        std::sort(sorted.begin(), sorted.end(),
                  [](const RationalBeat& left, const RationalBeat& right) { return left < right; });
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
        return TimingMap::compile(timing.view(), sorted);
    }

    [[nodiscard]] auto compile() const -> cuexis::core::Result<BeatGameplayProduct> {
        auto compiledMap = map();
        if (!compiledMap) {
            return cuexis::core::unexpected(compiledMap.error());
        }
        const auto context = cuexis::judgement::GameplayCompileContext{
            capabilities, contentLimits, patternBudget, prepareLimits};
        return cuexis::judgement::compileBeatGameplay(view(), *compiledMap, context);
    }
};

//  The minimal product -> Prepared bridge: dummy identity declarations, the fixed 1:1 tick
//  timebase, dummy content/prepared/execution tokens and the default prepare limits.
auto prepareProduct(const BeatGameplayProduct& product)
    -> cuexis::core::Result<rt::PreparedGameplay> {
    const rt::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    cuexis::judgement::PreparedIdentityDeclarations identities;
    identities.engine.judgementSemanticRevision = "judgement.semantics.t12";
    identities.engine.factSemanticRevision = "fact.semantics.t12";
    identities.engine.fixedPointTableId = "fixed-point.t12";
    identities.engine.coordinationPhaseOrderToken = "coordination.t12";
    identities.ruleset.interfaceProjectionToken = "ruleset.t12";
    identities.session.judgementConfigToken = "session.t12";
    const rt::CompiledGameplayView view{
        timebase,          product.latePolicy,       identities,
        "content.t12",     "prepared.t12",           "execution.t12",
        nullptr,           &product.normalizedScore, product.requirements,
        product.resources, product.timers,
    };
    return rt::prepareCompiledGameplay(view, rt::PrepareGameplayLimits{});
}

struct TraceStep final {
    std::vector<SettlementEvent> events;
    rt::AdvanceSummary summary;
};

auto advanceStep(rt::AdvanceKernel& kernel, std::size_t capacity, Tick horizon)
    -> cuexis::core::Result<TraceStep> {
    std::vector<SettlementEvent> slots(capacity);
    auto summary = kernel.advance(horizon, slots);
    if (!summary) {
        return cuexis::core::unexpected(summary.error());
    }
    TraceStep step;
    step.events.assign(slots.begin(),
                       slots.begin() + static_cast<std::ptrdiff_t>(summary->written));
    step.summary = *summary;
    return step;
}

auto stopCutStep(rt::AdvanceKernel& kernel, std::size_t capacity, const rt::StopCut& cut)
    -> cuexis::core::Result<TraceStep> {
    std::vector<SettlementEvent> slots(capacity);
    auto summary = kernel.advanceStopCut(cut, slots);
    if (!summary) {
        return cuexis::core::unexpected(summary.error());
    }
    TraceStep step;
    step.events.assign(slots.begin(),
                       slots.begin() + static_cast<std::ptrdiff_t>(summary->written));
    step.summary = *summary;
    return step;
}

auto tapRecord(std::int64_t tick, std::string channel = "channel.zero",
               rt::InputAction action = rt::InputAction::press) -> rt::TickRecord {
    return rt::TickRecord{Tick{tick},         "domain.t12", "keyboard",
                          std::move(channel), action,       std::nullopt};
}

auto gradeName(const rt::AdvanceKernel& kernel, const SettlementEvent& event) -> std::string {
    if (event.gradeIndex == kUngraded) {
        return {};
    }
    const auto& grades = kernel.dictionary().grades;
    REQUIRE(event.gradeIndex < grades.size());
    return grades[event.gradeIndex];
}

auto directionName(std::optional<TimingDirection> direction) -> std::string {
    if (!direction) {
        return "none";
    }
    switch (*direction) {
    case TimingDirection::early:
        return "early";
    case TimingDirection::exact:
        return "exact";
    case TimingDirection::late:
        return "late";
    }
    return "unknown";
}

void checkEvent(const rt::AdvanceKernel& kernel, const SettlementEvent& event, Tick tick,
                Outcome outcome, std::string_view grade, std::optional<TimingDirection> direction,
                std::optional<std::int64_t> error) {
    CHECK(event.tick.value() == tick.value());
    CHECK(event.outcome == outcome);
    CHECK(gradeName(kernel, event) == grade);
    CHECK(directionName(event.direction) == directionName(direction));
    if (error) {
        CHECK(event.error.has_value());
        if (event.error.has_value()) {
            CHECK(event.error->value() == *error);
        }
    } else {
        CHECK_FALSE(event.error.has_value());
    }
}

//  The same check without the direction assertion: used where the vector only fixes the grade
//  boundary and the contract's Early/Exact/Late split is asserted elsewhere.
void checkEventCore(const rt::AdvanceKernel& kernel, const SettlementEvent& event, Tick tick,
                    Outcome outcome, std::string_view grade, std::optional<std::int64_t> error) {
    CHECK(event.tick == tick);
    CHECK(event.outcome == outcome);
    CHECK(gradeName(kernel, event) == grade);
    if (error) {
        CHECK(event.error.has_value());
        if (event.error.has_value()) {
            CHECK(event.error->value() == *error);
        }
    } else {
        CHECK_FALSE(event.error.has_value());
    }
}

auto makeGp01Fixture(bool five, bool instanceSelection, bool noteType, bool declareTable,
                     cuexis::judgement::ScoreMode mode) -> RuntimeAuthorFixture {
    RuntimeAuthorFixture fixture;
    fixture.mode = std::move(mode);
    if (declareTable) {
        fixture.gradeTables.push_back(five ? gp01FiveTable() : gp01MainTable());
    }
    if (noteType) {
        fixture.noteTypes.push_back(BeatNoteType{
            "tap", {{PhaseKind::tap, five ? std::string{"five"} : std::string{"main"}}}});
    }
    RuntimeRequirementSpec spec;
    spec.name = "gp01.req";
    spec.phases = {PhaseDeclaration{PhaseKind::tap, 0}};
    spec.targets = {{PhaseKind::tap, 1000000}};
    spec.endTick = 1050000;
    spec.windows = {WindowSpec{PhaseDeclaration{PhaseKind::tap, 0}, 950000, 1050000}};
    if (declareTable) {
        spec.measuredPhases = {PhaseKind::tap};
    }
    if (instanceSelection) {
        spec.gradeSelections = {{PhaseKind::tap, five ? std::string{"five"} : std::string{"main"}}};
    }
    if (noteType) {
        spec.noteType = std::string{"tap"};
    }
    fixture.addRequirement(std::move(spec));
    return fixture;
}

auto gp02Requirement(bool shortHold) -> RuntimeRequirementSpec {
    const std::int64_t bodyStart = shortHold ? 850 : 900;
    const std::int64_t bodyEnd = shortHold ? 851 : 1000;
    const std::int64_t bodyTarget = shortHold ? 851 : 1000;
    const std::int64_t headTarget = shortHold ? 850 : 900;
    RuntimeRequirementSpec spec;
    spec.name = "gp02.hold";
    spec.phases = {PhaseDeclaration{PhaseKind::head, 0}, PhaseDeclaration{PhaseKind::body, 1},
                   PhaseDeclaration{PhaseKind::tail, 2}};
    spec.targets = {
        {PhaseKind::head, headTarget}, {PhaseKind::body, bodyTarget}, {PhaseKind::tail, 1000}};
    spec.endTick = 1040;
    spec.bodyTicks = std::pair<std::int64_t, std::int64_t>{bodyStart, bodyEnd};
    spec.windows = {
        WindowSpec{PhaseDeclaration{PhaseKind::head, 0}, 850, 901},
        WindowSpec{PhaseDeclaration{PhaseKind::body, 1}, bodyStart, bodyEnd},
        WindowSpec{PhaseDeclaration{PhaseKind::tail, 2}, 1000, 1010},
        WindowSpec{PhaseDeclaration{PhaseKind::tail, 2}, 1015, 1020},
    };
    spec.measuredPhases = {PhaseKind::body, PhaseKind::tail};
    spec.gradeSelections = {{PhaseKind::body, std::string{"main"}},
                            {PhaseKind::tail, std::string{"main"}}};
    spec.release = true;
    return spec;
}

auto makeGp02Fixture(bool shortHold) -> RuntimeAuthorFixture {
    RuntimeAuthorFixture fixture;
    fixture.mode = gp02Mode();
    fixture.gradeTables.push_back(gp02Table());
    fixture.addRequirement(gp02Requirement(shortHold));
    return fixture;
}

void addSharedResource(RuntimeAuthorFixture& fixture, bool terminal,
                       cuexis::judgement::ClaimPolicyDeclaration::CompetitionKey first,
                       cuexis::judgement::ClaimPolicyDeclaration::CompetitionKey second) {
    using namespace cuexis::judgement;
    auto& doc = fixture.sources.front().document;
    REQUIRE(doc.requirements.size() == 2);
    const std::array keys{first, second};
    for (std::size_t i = 0; i < keys.size(); ++i) {
        doc.requirements[i].resourceClaims.push_back({
            {"resource.shared"},
            {"coordinator.policy.greedy_v1", "namespace.shared", keys[i]},
            ResourceClaimIntent::claim,
            {GraceOverrideMode::none, ""},
        });
    }
    doc.resources.push_back({{"resource.shared"},
                             1,
                             "slot.shared",
                             "coordinator.policy.greedy_v1",
                             terminal,
                             TickSpan{0},
                             {},
                             {}});
    doc.relations.push_back({RelationKind::exclusive,
                             {"resource.shared"},
                             {doc.requirements[0].stableId, doc.requirements[1].stableId},
                             {"coordinator.policy.greedy_v1", "", std::nullopt},
                             1,
                             {}});
}

void checkPhase(const rt::AdvanceKernel& kernel, const SettlementEvent& event, PhaseKind phase,
                std::string_view requirement) {
    REQUIRE(event.phaseIndex < kernel.dictionary().phases.size());
    const auto& entry = kernel.dictionary().phases[event.phaseIndex];
    CHECK(entry.phase == phase);
    CHECK(entry.requirement.requirementLocalId == requirement);
}

auto makeGp04Requirement(RuntimeAuthorFixture& fixture, std::string name, std::string grade,
                         std::string channel, std::int64_t target, std::optional<std::string> unit)
    -> void {
    RuntimeRequirementSpec spec;
    spec.name = std::move(name);
    spec.phases = {PhaseDeclaration{PhaseKind::tap, 0}};
    spec.targets = {{PhaseKind::tap, target}};
    spec.endTick = target + 50;
    spec.windows = {WindowSpec{PhaseDeclaration{PhaseKind::tap, 0}, target - 50, target + 50}};
    spec.measuredPhases = {PhaseKind::tap};
    spec.gradeSelections = {{PhaseKind::tap, std::move(grade)}};
    if (unit) {
        spec.scoring = {{PhaseKind::tap, std::move(unit)}};
    }
    spec.channel = std::move(channel);
    fixture.addRequirement(std::move(spec));
}

auto makeGp04SingletonFixture(std::size_t count) -> RuntimeAuthorFixture {
    RuntimeAuthorFixture fixture;
    fixture.mode = gp04Mode();
    fixture.gradeTables.push_back(gp04Table("A"));
    for (std::size_t index = 0; index < count; ++index) {
        makeGp04Requirement(fixture, "gp04.a." + std::to_string(index), "A",
                            "channel." + std::to_string(index), 1000, std::nullopt);
    }
    return fixture;
}

auto makeGp04GroupFixture(bool stagger) -> RuntimeAuthorFixture {
    RuntimeAuthorFixture fixture;
    fixture.mode = gp04Mode();
    fixture.gradeTables.push_back(gp04Table("A"));
    fixture.gradeTables.push_back(gp04Table("B"));
    fixture.gradeTables.push_back(gp04Table("solo"));
    makeGp04Requirement(fixture, "gp04.a", "A", "channel.0", 1000, std::string{"ab"});
    makeGp04Requirement(fixture, "gp04.b", "B", "channel.1", stagger ? 1100 : 1000,
                        std::string{"ab"});
    makeGp04Requirement(fixture, "gp04.solo", "solo", "channel.2", stagger ? 900 : 1000,
                        std::string{"solo"});
    return fixture;
}

//  ---------------------------------------------------------------------------------------------
//  Canonical row fixtures and atom comparison.
//  ---------------------------------------------------------------------------------------------

auto u32Atom(std::uint32_t value) -> GraphAtom {
    return GraphAtom{static_cast<std::uint64_t>(value)};
}

auto intAtom(std::int64_t value) -> GraphAtom {
    if (value < 0) {
        return GraphAtom{value};
    }
    return GraphAtom{static_cast<std::uint64_t>(value)};
}

auto textAtom(std::string value) -> GraphAtom {
    return GraphAtom{std::move(value)};
}

auto refAtom(std::uint8_t kind, std::string token) -> GraphAtom {
    return GraphAtom{GraphReference{kind, std::move(token)}};
}

void appendU32(std::string& bytes, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<char>((value >> shift) & 255U));
    }
}

void appendU64(std::string& bytes, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        bytes.push_back(static_cast<char>((value >> shift) & 255U));
    }
}

void appendProjectionText(std::string& bytes, std::string_view text) {
    appendU32(bytes, static_cast<std::uint32_t>(text.size()));
    bytes.append(text.data(), text.size());
}

//  The independent reimplementation of `structuralProjectionFields` +
//  `formatStructuralProjectionKey` used by the graph: one tag byte, length-framed tokens and the
//  six E fields.
auto projectionToken(std::uint8_t subdomain, std::initializer_list<std::string_view> tokens,
                     const RequirementIdentity* identity = nullptr) -> std::string {
    std::string bytes;
    bytes.push_back(static_cast<char>(subdomain));
    for (const auto token : tokens) {
        appendProjectionText(bytes, token);
    }
    if (identity != nullptr) {
        appendProjectionText(bytes, identity->chartEntryId);
        appendProjectionText(bytes, identity->invocationId);
        appendProjectionText(bytes, identity->moduleId);
        appendProjectionText(bytes, identity->exportId);
        appendU32(bytes, static_cast<std::uint32_t>(identity->emissionPath.size()));
        for (const auto& step : identity->emissionPath) {
            appendProjectionText(bytes, step.nodeId);
            appendU64(bytes, step.repeatIndex);
        }
        appendProjectionText(bytes, identity->requirementLocalId);
    }
    constexpr char digits[] = "0123456789abcdef";
    std::string key{"cxgp2:"};
    key.reserve(key.size() + 2 * bytes.size());
    for (const unsigned char byte : bytes) {
        key.push_back(digits[byte >> 4U]);
        key.push_back(digits[byte & 15U]);
    }
    return key;
}

auto sameAtom(const GraphAtom& left, const GraphAtom& right) -> bool {
    if (left.index() != right.index()) {
        return false;
    }
    if (const auto* value = std::get_if<bool>(&left)) {
        return *value == std::get<bool>(right);
    }
    if (const auto* value = std::get_if<std::int64_t>(&left)) {
        return *value == std::get<std::int64_t>(right);
    }
    if (const auto* value = std::get_if<std::uint64_t>(&left)) {
        return *value == std::get<std::uint64_t>(right);
    }
    if (const auto* value = std::get_if<std::string>(&left)) {
        return *value == std::get<std::string>(right);
    }
    const auto& leftRef = std::get<GraphReference>(left);
    const auto& rightRef = std::get<GraphReference>(right);
    return leftRef.kind == rightRef.kind && leftRef.token == rightRef.token;
}

auto describeAtom(const GraphAtom& atom) -> std::string {
    if (const auto* value = std::get_if<bool>(&atom)) {
        return *value ? "bool(true)" : "bool(false)";
    }
    if (const auto* value = std::get_if<std::int64_t>(&atom)) {
        return "i64(" + std::to_string(*value) + ")";
    }
    if (const auto* value = std::get_if<std::uint64_t>(&atom)) {
        return "u64(" + std::to_string(*value) + ")";
    }
    if (const auto* value = std::get_if<std::string>(&atom)) {
        return "str(" + *value + ")";
    }
    const auto& ref = std::get<GraphReference>(atom);
    return "ref(" + std::to_string(ref.kind) + "," + ref.token + ")";
}

void checkRow(std::string_view label, const GraphRow& actual, const GraphRow& expected) {
    INFO(label);
    REQUIRE(actual.size() == expected.size());
    for (std::size_t index = 0; index < expected.size(); ++index) {
        INFO("atom " << index);
        INFO("expected " << describeAtom(expected[index]) << ", got "
                         << describeAtom(actual[index]));
        CHECK(sameAtom(actual[index], expected[index]));
    }
}

// Two independently playable Taps share a named Measure. Source requirement, owner and
// resource orders intentionally disagree with one another; the golden fixes each index space.
struct RowFixture final {
    RuntimeAuthorFixture author;

    RowFixture() {
        using namespace cuexis::judgement;
        author.entityCount = 2;
        author.mode = gp01FiveMode();
        author.mode.id = "standard";
        author.mode.rules.push_back(tapRule("Good", 1, ComboAction::increment));
        author.mode.rules.push_back(tapRule("Great", 2, ComboAction::increment));
        auto five = gp01FiveTable();
        five.exactEndMs = 15.0;
        author.gradeTables = {gp01MainTable(), std::move(five)};
        author.noteTypes = {{"tap", {{PhaseKind::tap, "main"}}}};
        auto& doc = author.sources.front().document;
        doc.judgementDomains.clear();
        doc.solverProfiles.clear();
        doc.sourceDocumentId = "doc.alpha";
        const auto declaration = [&doc](std::uint32_t ordinal, DeclarationKind kind,
                                        std::string name, std::vector<DeclarationRef> refs = {}) {
            doc.declarations.push_back(
                {{"doc.alpha", ordinal}, kind, std::move(name), std::move(refs), {}});
        };
        const auto addTap = [&](bool first) {
            const std::int64_t target = first ? 1000000 : 1500000;
            const auto stable = first ? 4U : 5U;
            RuntimeRequirementSpec tap;
            tap.name = first ? "requirement.one" : "requirement.two";
            tap.phases = {{PhaseKind::tap, 1}};
            tap.targets = {{PhaseKind::tap, target}};
            tap.endTick = target + 50000;
            tap.windows = {{{PhaseKind::tap, 1}, target - 50000, target + 50000}};
            tap.measuredPhases = {PhaseKind::tap};
            tap.noteType = "tap";
            if (!first) {
                tap.gradeSelections = {{PhaseKind::tap, "five"}};
            }
            author.addRequirement(std::move(tap));
            auto& requirement = doc.requirements.back();
            requirement.identity.invocationId = first ? "object.0002" : "object.0003";
            requirement.identity.emissionPath = {{"__direct__", 0}};
            requirement.stableId = {"doc.alpha", stable};
            requirement.judgementDomainId = first ? "domain.z" : "domain.a";
            requirement.solverProfileRef = first ? "solver.z" : "solver.a";
            requirement.factBindingRefs = {first ? "binding.z" : "binding.a"};
            requirement.localClosePolicyToken = "local.close.t4.v1";
            requirement.grace = {GraceResolutionPolicy::explicitDeclaration, "", false};
            requirement.maxArmElements = MeasuredParameter<std::uint64_t>::measured(2);
            requirement.maxDeadlineElements =
                MeasuredParameter<std::uint64_t>::pendingMeasurement();
            auto domainBinding = DomainBindingRef::fromToken("domain.t12");
            REQUIRE(domainBinding);
            requirement.domainBinding = *domainBinding;
            auto action = RequiredActionRef::fromToken("action.primary");
            REQUIRE(action);
            requirement.requiredActions = {*action};
            requirement.resourceClaims.push_back(
                {{first ? "resource.z" : "resource.a"},
                 {"coordinator.policy.greedy_v1", "namespace.rows",
                  ClaimPolicyDeclaration::CompetitionKey{first ? -3 : 7, first ? 10U : 11U}},
                 ResourceClaimIntent::claim,
                 {GraceOverrideMode::none, ""}});
            author.rows.back().identity = requirement.identity;
            author.rows.back().entityOrdinal = first ? 0U : 1U;
            declaration(stable, DeclarationKind::requirement,
                        requirement.identity.requirementLocalId,
                        {{ReferenceScope::sameDocument, "", 101}});
        };
        addTap(false);
        addTap(true);
        declaration(100, DeclarationKind::patternDefinition, "unused.pattern");
        declaration(101, DeclarationKind::measureDefinition, "unused.measure");
        // Equal bodies with distinct names cannot be deduplicated as one definition.
        declaration(102, DeclarationKind::patternDefinition, "alias.pattern");
        declaration(103, DeclarationKind::measureDefinition, "alias.measure");
        author.patterns = {{"unused.pattern",
                            MatchPolicy::leftmostFirst,
                            PatternNodeDeclaration{PatternPrimitive::instant, {}},
                            {}},
                           {"alias.pattern",
                            MatchPolicy::leftmostFirst,
                            PatternNodeDeclaration{PatternPrimitive::instant, {}},
                            {}}};
        const auto& measure = doc.requirements.front().measure;
        author.measures = {{"unused.measure", measure}, {"alias.measure", measure}};
        for (const bool first : {true, false}) {
            const std::string suffix = first ? ".z" : ".a";
            const auto stable = first ? 4U : 5U;
            const auto declarationBase = first ? 10U : 20U;
            declaration(declarationBase, DeclarationKind::judgementDomain, "domain" + suffix);
            declaration(declarationBase + 1, DeclarationKind::solverProfile, "solver" + suffix);
            declaration(declarationBase + 2, DeclarationKind::resourceRecord, "resource" + suffix);
            doc.judgementDomains.push_back({"domain" + suffix,
                                            "axis.xy",
                                            {{"x", -5, 5}},
                                            FrameResolution::staticDeclaration,
                                            "",
                                            {}});
            doc.solverProfiles.push_back({"solver" + suffix,
                                          "revision.one",
                                          "coordinator.policy.greedy_v1",
                                          {"first-eligible"},
                                          {"priority.asc", "tieRank.asc"},
                                          true,
                                          {}});
            doc.factBindings.push_back({"binding" + suffix});
            doc.resources.push_back({{"resource" + suffix},
                                     1,
                                     "slot" + suffix,
                                     "coordinator.policy.greedy_v1",
                                     false,
                                     TickSpan{0},
                                     {},
                                     {}});
            doc.relations.push_back({RelationKind::exclusive,
                                     {"resource" + suffix},
                                     {{"doc.alpha", stable}},
                                     {"coordinator.policy.greedy_v1", "", std::nullopt},
                                     1,
                                     {}});
        }
    }

    void reverseSourceOrder() {
        auto& doc = author.sources.front().document;
        const auto reverse = [](auto& rows) { std::reverse(rows.begin(), rows.end()); };
        reverse(doc.requirements);
        reverse(doc.declarations);
        reverse(doc.resources);
        reverse(doc.relations);
        reverse(doc.solverProfiles);
        reverse(doc.factBindings);
        reverse(doc.judgementDomains);
        reverse(author.patterns);
        reverse(author.measures);
        reverse(author.gradeTables);
        reverse(author.mode.rules);
        for (auto& table : author.gradeTables) {
            reverse(table.intervals);
        }
        // Requirement records and authored timing rows are joined by E, not by input position.
    }
};

// Expected values are project contract literals, not read from the production writer, sorted
// tables, or compiled runtime arrays. Only the repeated atom framing lives in these helpers.
auto expectedTapRow(bool first, const RequirementIdentity& identity) -> GraphRow {
    const auto ix = u32Atom(first ? 1 : 0);
    const auto target = first ? 1000000 : 1500000;
    return {u32Atom(first ? 0 : 1),
            textAtom("doc.alpha"),
            u32Atom(first ? 4 : 5),
            textAtom("chart.t12"),
            textAtom(first ? "object.0002" : "object.0003"),
            textAtom("module.t12"),
            textAtom("export.t12"),
            u32Atom(1),
            textAtom("__direct__"),
            u32Atom(0),
            textAtom(first ? "requirement.one" : "requirement.two"),
            refAtom(12, projectionToken(0, {}, &identity)),
            refAtom(13, projectionToken(1, {}, &identity)),
            u32Atom(1),
            refAtom(5, "action.primary"),
            textAtom("domain.t12"),
            ix,
            u32Atom(1),
            u32Atom(1),
            u32Atom(1),
            false,
            u32Atom(0),
            u32Atom(2),
            u32Atom(2),
            u32Atom(1),
            u32Atom(0),
            u32Atom(1),
            u32Atom(1),
            ix, // one shared named Measure; one claim per requirement
            u32Atom(0),
            textAtom("local.close.t4.v1"),
            ix,
            u32Atom(1),
            ix,
            u32Atom(0),
            u32Atom(0), // required refs
            true,
            intAtom(target + 50000),
            u32Atom(1),
            u32Atom(1),
            u32Atom(1),
            intAtom(target - 50000),
            intAtom(target + 50000),
            false,
            u32Atom(1),
            false,
            false, // explicit grace, no inherited ID, no chart grace
            u32Atom(1),
            u32Atom(1),
            intAtom(target),
            u32Atom(1),
            textAtom("atom.input"),
            textAtom("domain.t12"),
            textAtom("keyboard"),
            textAtom("channel.zero"),
            u32Atom(1),
            false,
            false,
            false};
}

auto expectedIdentity(bool first) -> RequirementIdentity {
    return {"chart.t12",         first ? "object.0002" : "object.0003",
            "module.t12",        "export.t12",
            {{"__direct__", 0}}, first ? "requirement.one" : "requirement.two"};
}

auto expectedGlobalRow() -> GraphRow {
    constexpr std::string_view normalized = "gameplay.normalization.beat-us.v1";
    constexpr std::string_view coordinator = "coordinator.policy.greedy_v1";
    constexpr std::string_view timebase = "engine.tick.us.v1";
    return {u32Atom(3),
            u32Atom(3),
            textAtom("standard"),
            refAtom(13, projectionToken(8, {"standard"})),
            textAtom(std::string{normalized}),
            refAtom(13, projectionToken(4, {normalized})),
            textAtom(std::string{coordinator}),
            refAtom(13, projectionToken(6, {coordinator})),
            textAtom("grace.resolver.s2.v1"),
            textAtom("local.close.t4.v1"),
            refAtom(13, projectionToken(2, {timebase})),
            textAtom(std::string{timebase}),
            textAtom("us"),
            u32Atom(1),
            u32Atom(1),
            u32Atom(0),
            u32Atom(1),
            false,
            u32Atom(0),
            u32Atom(0),
            refAtom(13, projectionToken(3, {timebase})),
            true,
            u32Atom(2),
            u32Atom(2),
            u32Atom(8),
            u32Atom(2),
            u32Atom(4),
            u32Atom(2),
            u32Atom(3),
            u32Atom(2),
            u32Atom(2),
            u32Atom(0),
            u32Atom(0),
            u32Atom(0),
            u32Atom(0),
            u32Atom(0),
            u32Atom(0),
            u32Atom(2),
            refAtom(10, "resource.a"),
            refAtom(10, "resource.z"),
            u32Atom(1),
            textAtom("doc.alpha"),
            textAtom("gameplay.author.beat-us.v1"),
            u32Atom(2),
            u32Atom(3),
            u32Atom(2),
            u32Atom(2),
            u32Atom(12),
            u32Atom(2),
            u32Atom(2),
            u32Atom(2),
            u32Atom(2),
            u32Atom(2),
            textAtom("gameplay.execution.beat-us.v1")};
}

void checkRows(std::string_view label, const std::vector<GraphRow>& actual,
               const std::vector<GraphRow>& expected) {
    INFO(label);
    REQUIRE(actual.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CAPTURE(i);
        checkRow(label, actual[i], expected[i]);
    }
}

void checkDefinitionRows(const cuexis::judgement::CanonicalGameplayRows& rows, bool skip) {
    checkRows("GPD0 patterns", rows.gpd0Patterns,
              {{false, u32Atom(1), u32Atom(0), u32Atom(0), u32Atom(1), u32Atom(6), u32Atom(0)},
               {true, refAtom(8, "alias.pattern"), u32Atom(1), u32Atom(0), u32Atom(0), u32Atom(1),
                u32Atom(6), u32Atom(0)},
               {true, refAtom(8, "unused.pattern"), u32Atom(1), u32Atom(0), u32Atom(0), u32Atom(1),
                u32Atom(skip ? 5 : 6), u32Atom(0)}});
    checkRows("GPD0 measures", rows.gpd0Measures,
              {{true, refAtom(9, "alias.measure"), u32Atom(1), u32Atom(1), textAtom(""), u32Atom(0),
                u32Atom(0), u32Atom(0)},
               {true, refAtom(9, "unused.measure"), u32Atom(1), u32Atom(1), textAtom(""),
                u32Atom(0), u32Atom(0), u32Atom(0)}});
    checkRows("GPD0 domains", rows.gpd0JudgementDomains,
              {{refAtom(4, "domain.a"), textAtom("axis.xy"), u32Atom(1), textAtom("x"), intAtom(-5),
                u32Atom(5), u32Atom(1), textAtom(""), u32Atom(0), u32Atom(0)},
               {refAtom(4, "domain.z"), textAtom("axis.xy"), u32Atom(1), textAtom("x"), intAtom(-5),
                u32Atom(5), u32Atom(1), textAtom(""), u32Atom(0), u32Atom(0)}});
    const auto merged = [](std::uint32_t ordinal, std::uint32_t tag, std::string name) -> GraphRow {
        GraphRow row{textAtom("doc.alpha"), u32Atom(ordinal), u32Atom(tag),
                     textAtom(std::move(name))};
        if (tag == 1) {
            row.insert(row.end(), {u32Atom(1), textAtom("doc.alpha"), u32Atom(101)});
        } else {
            row.push_back(u32Atom(0));
        }
        row.insert(row.end(), {u32Atom(0), u32Atom(0)});
        return row;
    };
    checkRows("GPD0 stable declarations", rows.gpd0MergedDeclarations,
              {merged(4, 1, "requirement.one"), merged(5, 1, "requirement.two"),
               merged(10, 5, "domain.z"), merged(11, 6, "solver.z"), merged(12, 4, "resource.z"),
               merged(20, 5, "domain.a"), merged(21, 6, "solver.a"), merged(22, 4, "resource.a"),
               merged(100, 2, "unused.pattern"), merged(101, 3, "unused.measure"),
               merged(102, 2, "alias.pattern"), merged(103, 3, "alias.measure")});
}

void checkResourceRows(const cuexis::judgement::CanonicalGameplayRows& rows) {
    constexpr std::string_view policy = "coordinator.policy.greedy_v1";
    std::vector<GraphRow> resources, relations, solvers, bindings, claims;
    for (const bool first : {false, true}) { // resource.a precedes resource.z (opposite E order)
        const std::string suffix = first ? ".z" : ".a";
        const auto resource = u32Atom(first ? 1 : 0);
        const auto identity = expectedIdentity(first);
        const auto solver = "solver" + suffix;
        const auto binding = "binding" + suffix;
        resources.push_back({refAtom(10, "resource" + suffix), u32Atom(1),
                             textAtom("slot" + suffix), textAtom(std::string{policy}), false,
                             u32Atom(0), u32Atom(0), u32Atom(0)});
        relations.push_back({u32Atom(1), resource, u32Atom(1), textAtom("doc.alpha"),
                             u32Atom(first ? 4 : 5), textAtom(std::string{policy}), u32Atom(1),
                             u32Atom(0), u32Atom(0)});
        solvers.push_back({textAtom(solver), textAtom("revision.one"),
                           textAtom(std::string{policy}), u32Atom(1), textAtom("first-eligible"),
                           u32Atom(2), textAtom("priority.asc"), textAtom("tieRank.asc"), true,
                           u32Atom(0), u32Atom(0),
                           refAtom(13, projectionToken(5, {solver, "revision.one"}))});
        bindings.push_back({textAtom(binding), refAtom(13, projectionToken(7, {binding}))});
        claims.push_back({u32Atom(first ? 0 : 1), resource, u32Atom(3),
                          textAtom(std::string{policy}), true, textAtom("namespace.rows"), true,
                          refAtom(11, projectionToken(0, {"namespace.rows"}, &identity)), true,
                          intAtom(first ? -3 : 7), u32Atom(first ? 10 : 11), true, u32Atom(0),
                          u32Atom(0)});
    }
    checkRows("GRC0 resources", rows.grc0Resources, resources);
    checkRows("GRC0 relations", rows.grc0Relations, relations);
    checkRows("GRC0 solvers", rows.grc0SolverProfiles, solvers);
    checkRows("GRC0 bindings", rows.grc0FactBindings, bindings);
    checkRows("GRC0 claim back-links", rows.grc0Claims, claims);
}

auto receiveDoubleTap(rt::AdvanceKernel& kernel, std::string_view secondChannel)
    -> std::array<rt::TickRecord, 3> {
    const std::array input{tapRecord(970000),
                           tapRecord(1100000, "channel.zero", rt::InputAction::release),
                           tapRecord(1470000, std::string{secondChannel})};
    const auto receipt = kernel.receiveCanonicalBatch(input);
    REQUIRE(receipt);
    REQUIRE(receipt->size() == input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        CAPTURE(i);
        CHECK((*receipt)[i].accepted);
        CHECK_FALSE((*receipt)[i].forwarded);
        CHECK((*receipt)[i].rejectionCode.empty());
        CHECK((*receipt)[i].dispatchTick.value() == input[i].observationTick.value());
        if (i > 0) {
            CHECK((*receipt)[i].sequence.value() == (*receipt)[i - 1].sequence.value() + 1);
        }
    }
    return input;
}

void checkDoubleTapScore(const rt::AdvanceSummary& summary, bool bothHit) {
    // Unit maxima are 2 and 5; full combo rewards are 1 and 2. Round once at the end.
    // First Hit: 90/7 + 10/3 = 340/21 -> 16. Both Hits: 90*3/7 + 10 = 340/7 -> 49.
    CHECK(summary.jMax == 7);
    CHECK(summary.cMax == 3);
    CHECK(summary.j == (bothHit ? 3 : 1));
    CHECK(summary.c == (bothHit ? 3 : 1));
    CHECK(summary.score == (bothHit ? 49U : 16U));
    CHECK(summary.combo == (bothHit ? 2U : 1U));
    CHECK(summary.maxCombo == (bothHit ? 2U : 1U));
}

auto compileDiagnostic(const cuexis::core::Result<BeatGameplayProduct>& result) -> std::string {
    if (result) {
        return {};
    }
    const auto& error = result.error();
    return std::string{error.code()} + " / " + reasonOf(error) + " @ " + fieldPathOf(error);
}

void checkRejected(const cuexis::core::Result<BeatGameplayProduct>& result, std::string_view reason,
                   std::string_view path) {
    REQUIRE_FALSE(result);
    CHECK(result.error().code() == "judgement.execution.relation_invalid");
    CHECK(reasonOf(result.error()) == reason);
    CHECK(fieldPathOf(result.error()) == path);
}

} // namespace

TEST_CASE("cuexis_rr_timing_contract", "[timing][contract]") {
    SECTION("owning graph golden checks all ten counts and both directions of every row index") {
        RowFixture fixture;
        auto product = fixture.author.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        checkRow("GPH0", product->rows.gph0, expectedGlobalRow());
        checkDefinitionRows(product->rows, false);
        checkRows("GPR0", product->rows.gpr0,
                  {expectedTapRow(true, expectedIdentity(true)),
                   expectedTapRow(false, expectedIdentity(false))});
        checkResourceRows(product->rows);
    }

    SECTION("owning graph projections preserve all eight bytes of a typed repeat index") {
        RowFixture fixture;
        auto& identity = fixture.author.sources.front().document.requirements.front().identity;
        REQUIRE(identity == expectedIdentity(false));
        identity.emissionPath = {{"repeat.tap", 0x0102030405060708ULL}};
        fixture.author.rows.front().identity = identity;
        // These literal bytes independently pin the string/array lengths and the u64 repeat.
        constexpr std::string_view emission =
            "0900000063686172742e743132"           // chart.t12
            "0b0000006f626a6563742e30303033"       // object.0003
            "0a0000006d6f64756c652e743132"         // module.t12
            "0a0000006578706f72742e743132"         // export.t12
            "010000000a0000007265706561742e746170" // one step, repeat.tap
            "0807060504030201"
            "0f000000726571756972656d656e742e74776f"; // requirement.two
        const auto key = [emission](std::string_view prefix) {
            return std::string{"cxgp2:"} + std::string{prefix} + std::string{emission};
        };
        CHECK(projectionToken(0, {}, &identity) == key("00"));
        auto product = fixture.author.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->requirements.size() == 2);
        CHECK(product->requirements[1].identity == identity);
        REQUIRE(product->rows.gpr0.size() == 2);
        const auto& requirement = product->rows.gpr0[1];
        REQUIRE(requirement.size() > 12);
        CHECK(sameAtom(requirement[9], GraphAtom{std::uint64_t{0x0102030405060708ULL}}));
        CHECK(sameAtom(requirement[11], refAtom(12, key("00"))));
        CHECK(sameAtom(requirement[12], refAtom(13, key("01"))));
        REQUIRE(product->rows.grc0Claims.size() == 2);
        const auto& claim = product->rows.grc0Claims[0];
        REQUIRE(claim.size() > 7);
        CHECK(sameAtom(claim[7], refAtom(11, key("000e0000006e616d6573706163652e726f7773"))));
    }

    SECTION("reversed source orders preserve rows, runtime indices and the same-run double Tap") {
        RowFixture fixture;
        auto baseline = fixture.author.compile();
        INFO(compileDiagnostic(baseline));
        REQUIRE(baseline);
        fixture.reverseSourceOrder();
        auto reversed = fixture.author.compile();
        INFO(compileDiagnostic(reversed));
        REQUIRE(reversed);
        checkRow("GPH0", reversed->rows.gph0, baseline->rows.gph0);
        checkDefinitionRows(reversed->rows, false);
        // Compare runtime first so an absent row group cannot mask a bad runtime permutation.
        for (const auto* product : {&*baseline, &*reversed}) {
            const bool reversedInput = product == &*reversed;
            CAPTURE(reversedInput);
            REQUIRE(product->requirements.size() == 2);
            REQUIRE(product->beatKeys.size() == 2);
            REQUIRE(product->resources.size() == 2);
            REQUIRE(product->normalizedScore.units.size() == 2);
            REQUIRE(product->normalizedScore.gradeTables.size() == 2);
            for (std::size_t i = 0; i < 2; ++i) {
                CAPTURE(i);
                const bool first = i == 0;
                const auto& requirement = product->requirements[i];
                CHECK(requirement.identity == expectedIdentity(first));
                CHECK(requirement.stableId.declarationOrdinal == (first ? 4U : 5U));
                CHECK(requirement.timing.end == Tick{first ? 1050000 : 1550000});
                REQUIRE(requirement.timing.successWindows.size() == 1);
                const auto& window = requirement.timing.successWindows.front();
                CHECK(window.start.value() == (first ? 950000 : 1450000));
                CHECK(window.end.value() == (first ? 1050000 : 1550000));
                CHECK(window.phase == PhaseDeclaration{PhaseKind::tap, 1});
                CHECK(requirement.phases == std::vector<PhaseDeclaration>{{PhaseKind::tap, 1}});
                REQUIRE(requirement.atomBindings.size() == 1);
                CHECK(requirement.atomBindings.front() ==
                      rt::AtomBinding{"atom.input", "domain.t12", "keyboard", "channel.zero",
                                      rt::InputAction::press, std::nullopt, false});
                CHECK(product->beatKeys[i].end == beat(first ? 21 : 31, 10));
                CHECK(product->beatKeys[i].phaseTargets ==
                      std::vector<std::pair<PhaseKind, RationalBeat>>{
                          {PhaseKind::tap, beat(first ? 2 : 3, 1)}});
                REQUIRE(requirement.measure.size() == 1);
                REQUIRE(requirement.measure.front().gradeTableIndex == (first ? 1U : 0U));
                CHECK(product->normalizedScore
                          .gradeTables[*requirement.measure.front().gradeTableIndex]
                          .id == (first ? "main" : "five"));
                CHECK(product->normalizedScore.units[i].phaseIndices ==
                      std::vector<std::uint32_t>{static_cast<std::uint32_t>(i)});
                CHECK(product->resources[i].resourceId == (first ? "resource.a" : "resource.z"));
                CHECK(product->resources[i].requirementIndices ==
                      std::vector<std::uint32_t>{first ? 1U : 0U});
                REQUIRE(requirement.resourceClaims.size() == 1);
                CHECK(requirement.resourceClaims.front().resourceId ==
                      (first ? "resource.z" : "resource.a"));
                CHECK(std::count_if(product->timers.begin(), product->timers.end(),
                                    [&](const auto& timer) {
                                        return timer.kind == rt::PreparedTimerKind::hardDeadline &&
                                               timer.requirement == expectedIdentity(first) &&
                                               timer.phase == PhaseKind::tap &&
                                               timer.tick == Tick{first ? 1050000 : 1550000};
                                    }) == 1);
            }
            auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{13, 1});
            REQUIRE(kernel);
            const auto input = receiveDoubleTap(*kernel, "channel.zero");
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1550003});
            REQUIRE(step);
            CHECK(step->summary.processedRecords == input.size());
            CHECK(step->summary.status == cuexis::judgement::AdvanceStatus::completed);
            REQUIRE(step->events.size() == 2);
            REQUIRE(kernel->dictionary().phases.size() == 2);
            for (std::size_t i = 0; i < 2; ++i) {
                const bool first = i == 0;
                const auto& event = step->events[i];
                REQUIRE(event.phaseIndex == i);
                CHECK(kernel->dictionary().phases[event.phaseIndex].requirement ==
                      expectedIdentity(first));
                checkEvent(*kernel, event, Tick{first ? 970000 : 1470000}, Outcome::hit,
                           first ? "Good" : "G2", TimingDirection::early, -30000);
            }
            checkDoubleTapScore(step->summary, true);
        }
        CHECK(reversed->timers == baseline->timers);
        REQUIRE(baseline->rows.gpr0.size() == 2);
        checkRows("GPR0 permutation", reversed->rows.gpr0, baseline->rows.gpr0);
        checkResourceRows(reversed->rows);
    }

    SECTION("staged double Tap separates ingress, release and per-unit settlement") {
        const auto verifyChannel = [&](std::string_view secondChannel) {
            CAPTURE(secondChannel);
            RowFixture fixture;
            auto& second = fixture.author.sources.front().document.requirements.front();
            REQUIRE(second.identity == expectedIdentity(false));
            REQUIRE(second.atomBindings.size() == 1);
            second.atomBindings.front().channelToken = secondChannel;
            auto product = fixture.author.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{15, 1});
            REQUIRE(kernel);
            const auto input = receiveDoubleTap(*kernel, secondChannel);

            auto first = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(first);
            CHECK(first->summary.processedRecords == 1);
            REQUIRE(first->events.size() == 1);
            CHECK(first->events.front().phaseIndex == 0);
            checkEvent(*kernel, first->events.front(), Tick{970000}, Outcome::hit, "Good",
                       TimingDirection::early, -30000);
            checkDoubleTapScore(first->summary, false);

            auto release = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1100003});
            REQUIRE(release);
            CHECK(release->summary.processedRecords == 1);
            CHECK(release->summary.status == cuexis::judgement::AdvanceStatus::ongoing);
            CHECK(release->events.empty());
            checkDoubleTapScore(release->summary, false);
            {
                const auto replay = kernel->replay();
                CHECK_FALSE(replay.receiveClosed);
                CHECK_FALSE(replay.completed);
                CHECK(replay.settledPerUnit == std::vector<bool>{true, false});
                CHECK(replay.remainingPerUnit == std::vector<std::uint32_t>{0, 1});
                REQUIRE(replay.pending.size() == 1);
                CHECK(replay.pending.front().record == input.back());
            }

            auto press = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1470003});
            REQUIRE(press);
            CHECK(press->summary.processedRecords == 1);
            CHECK(press->summary.status == cuexis::judgement::AdvanceStatus::ongoing);
            CHECK(kernel->replay().pending.empty());
            CHECK(press->events.size() == 1);
            if (press->events.size() == 1) {
                CHECK(press->events.front().phaseIndex == 1);
                checkEvent(*kernel, press->events.front(), Tick{1470000}, Outcome::hit, "G2",
                           TimingDirection::early, -30000);
            }
            checkDoubleTapScore(press->summary, true);

            auto deadline = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1550003});
            REQUIRE(deadline);
            CHECK(deadline->summary.processedRecords == 0);
            CHECK(deadline->summary.status == cuexis::judgement::AdvanceStatus::completed);
            if (!deadline->events.empty()) {
                const auto& unexpected = deadline->events.front();
                INFO("unexpected settlement at " << unexpected.tick.value() << " on phase "
                                                 << unexpected.phaseIndex);
                FAIL_CHECK("deadline must not emit after two Hits");
            }
            checkDoubleTapScore(deadline->summary, true);
        };
        SECTION("shared channel and atom") {
            verifyChannel("channel.zero");
        }
        SECTION("distinct channel with the same atom") {
            verifyChannel("channel.one");
        }
    }

    SECTION("unused instant and skip retain identities without changing a real GP-01 trace") {
        RowFixture fixture;
        auto instant = fixture.author.compile();
        INFO(compileDiagnostic(instant));
        REQUIRE(instant);
        fixture.author.patterns.front().root.primitive = PatternPrimitive::skip;
        auto skip = fixture.author.compile();
        INFO(compileDiagnostic(skip));
        REQUIRE(skip);
        checkDefinitionRows(instant->rows, false);
        checkDefinitionRows(skip->rows, true);
        checkRow("GPH0 unaffected", skip->rows.gph0, instant->rows.gph0);
        const auto trace = [](const BeatGameplayProduct& product) {
            auto prepared = prepareProduct(product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{14, 1});
            REQUIRE(kernel);
            REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(970000)}));
            auto result = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(result);
            REQUIRE(result->events.size() == 1);
            checkEvent(*kernel, result->events.front(), Tick{970000}, Outcome::hit, "Good",
                       TimingDirection::early, -30000);
            return *result;
        };
        const auto a = trace(*instant);
        const auto b = trace(*skip);
        CHECK(a.events == b.events);
        CHECK(std::tie(a.summary.j, a.summary.c, a.summary.jMax, a.summary.cMax, a.summary.combo,
                       a.summary.maxCombo, a.summary.score, a.summary.status) ==
              std::tie(b.summary.j, b.summary.c, b.summary.jMax, b.summary.cMax, b.summary.combo,
                       b.summary.maxCombo, b.summary.score, b.summary.status));
        REQUIRE(instant->rows.gpr0.size() == 2);
        checkRows("GPR0 unaffected", skip->rows.gpr0, instant->rows.gpr0);
        checkResourceRows(skip->rows);
    }

    SECTION("GP-01 complete author projection retains one unused Pattern and Measure") {
        using namespace cuexis::judgement;
        auto f = makeGp01Fixture(false, false, true, true, gp01Mode());
        f.mode.id = "standard";
        auto& doc = f.sources.front().document;
        doc.sourceDocumentId = "doc.alpha";
        doc.judgementDomains = {{"domain.main",
                                 "coordinate.plane",
                                 {{"axis.horizontal", 0, 1000}},
                                 FrameResolution::staticDeclaration,
                                 "",
                                 {}}};
        doc.solverProfiles.front().solverId = "solver.exclusive";
        auto& r = doc.requirements.front();
        r.identity = {"chart.entry.one",   "019a0000-0000-7000-8000-000000000002",
                      "__chart__",         "__object__",
                      {{"__direct__", 0}}, "requirement.one"};
        r.stableId = {doc.sourceDocumentId, 4};
        r.phases = {{PhaseKind::tap, 1}};
        r.pattern.root = {PatternPrimitive::atom, {}, "atom.one"};
        r.patternArmRefs = {"atom.one"};
        r.maxArmElements = r.maxDeadlineElements = MeasuredParameter<std::uint64_t>::measured(1);
        r.grace = {GraceResolutionPolicy::explicitDeclaration, "", true};
        r.judgementDomainId = "domain.main";
        r.solverProfileRef = "solver.exclusive";
        r.independentCompetition = ClaimPolicyDeclaration::CompetitionKey{-1, 10};
        const auto domain = DomainBindingRef::fromToken("domain.binding.one");
        REQUIRE(domain);
        r.domainBinding = *domain;
        r.atomBindings = {{"atom.one",
                           "domain.binding.one",
                           "keyboard",
                           "lane.one",
                           cuexis::judgement::InputAction::press,
                           {},
                           false}};
        r.measure.components.front().categoryToken = "tap";
        f.rows.front().scoring = {{PhaseKind::tap, std::string{"gp01.solo"}}};
        f.rows.front().identity = r.identity;
        f.rows.front().successWindows.front().phase = r.phases.front();
        doc.declarations = {
            {{"doc.alpha", 1}, DeclarationKind::judgementDomain, "domain.main", {}, {}},
            {{"doc.alpha", 3}, DeclarationKind::solverProfile, "solver.exclusive", {}, {}},
            {{"doc.alpha", 4}, DeclarationKind::requirement, "requirement.0", {}, {}},
            {{"doc.alpha", 100}, DeclarationKind::patternDefinition, "unused.pattern", {}, {}},
            {{"doc.alpha", 101}, DeclarationKind::measureDefinition, "unused.measure", {}, {}}};
        f.patterns = {
            {"unused.pattern", MatchPolicy::leftmostFirst, {PatternPrimitive::instant, {}}, {}}};
        f.measures = {{"unused.measure", r.measure}};
        for (bool pattern : {true, false}) {
            for (unsigned defect : {0U, 1U, 2U}) {
                auto bad = f;
                auto& ds = bad.sources.front().document.declarations;
                if (defect == 1)
                    ds.erase(ds.begin() + (pattern ? 3 : 4));
                else if (pattern) {
                    if (defect == 0)
                        bad.patterns.clear();
                    else
                        bad.patterns.push_back(f.patterns.front());
                } else {
                    if (defect == 0)
                        bad.measures.clear();
                    else
                        bad.measures.push_back(f.measures.front());
                }
                const std::array prefix{"missing_", "orphan_", "duplicate_"};
                checkRejected(bad.compile(),
                              std::string(prefix[defect]) +
                                  (pattern ? "pattern_definition" : "measure_definition"),
                              pattern ? "/gameplay/common/patternDefinitions"
                                      : "/gameplay/common/measureDefinitions");
            }
        }
        auto original = f.compile();
        INFO(compileDiagnostic(original));
        REQUIRE(original);
        f.patterns.front().root.primitive = PatternPrimitive::skip;
        auto variant = f.compile();
        INFO(compileDiagnostic(variant));
        REQUIRE(variant);
        const auto& a = original->rows;
        const auto& b = variant->rows;
        REQUIRE(a.gpr0.size() == 1);
        REQUIRE(a.gpd0MergedDeclarations.size() == 5);
        REQUIRE(a.gpd0Patterns.size() == 2);
        REQUIRE(b.gpd0Patterns.size() == 2);
        checkRow("inline Pattern", a.gpd0Patterns[0], b.gpd0Patterns[0]);
        for (bool skip : {false, true}) {
            const auto& rows = skip ? b : a;
            checkRow("named Pattern", rows.gpd0Patterns[1],
                     {true, refAtom(8, "unused.pattern"), u32Atom(1), u32Atom(0), u32Atom(0),
                      u32Atom(1), u32Atom(skip ? 5 : 6), u32Atom(0)});
        }
        checkRow("GPH0", a.gph0, b.gph0);
        checkRows("gpr0", a.gpr0, b.gpr0);
        checkRows("gpd0Measures", a.gpd0Measures, b.gpd0Measures);
        checkRows(
            "GPD0 explicitly retains the declared unused Measure", a.gpd0Measures,
            {{false, u32Atom(1), u32Atom(1), textAtom("tap"), u32Atom(0), u32Atom(0), u32Atom(0)},
             {true, refAtom(9, "unused.measure"), u32Atom(1), u32Atom(1), textAtom("tap"),
              u32Atom(0), u32Atom(0), u32Atom(0)}});
        checkRow("GPD0 names the unused Measure declaration", a.gpd0MergedDeclarations.back(),
                 {textAtom("doc.alpha"), u32Atom(101), u32Atom(3), textAtom("unused.measure"),
                  u32Atom(0), u32Atom(0), u32Atom(0)});
        REQUIRE(original->normalizedScore.units.size() == 1);
        CHECK(original->normalizedScore.units.front().phaseIndices ==
              std::vector<std::uint32_t>{0});
        REQUIRE(variant->normalizedScore.units.size() == 1);
        CHECK(variant->normalizedScore.units.front().phaseIndices == std::vector<std::uint32_t>{0});
        checkRows("gpd0JudgementDomains", a.gpd0JudgementDomains, b.gpd0JudgementDomains);
        checkRows("gpd0MergedDeclarations", a.gpd0MergedDeclarations, b.gpd0MergedDeclarations);
        checkRows("grc0Resources", a.grc0Resources, b.grc0Resources);
        checkRows("grc0Relations", a.grc0Relations, b.grc0Relations);
        checkRows("grc0SolverProfiles", a.grc0SolverProfiles, b.grc0SolverProfiles);
        checkRows("grc0FactBindings", a.grc0FactBindings, b.grc0FactBindings);
        checkRows("grc0Claims", a.grc0Claims, b.grc0Claims);
        for (const auto* product : {&*original, &*variant}) {
            const auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, RunKey{14, 1});
            REQUIRE(kernel);
            auto press = tapRecord(970000, "lane.one");
            press.domainToken = "domain.binding.one";
            const auto receipts = kernel->receiveCanonicalBatch(std::array{press});
            REQUIRE(receipts);
            REQUIRE(receipts->size() == 1);
            CHECK(receipts->front().accepted);
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(step);
            REQUIRE(step->events.size() == 1);
            checkEvent(*kernel, step->events.front(), Tick{970000}, Outcome::hit, "Good",
                       TimingDirection::early, -30000);
            CHECK(step->summary.j == 1);
            CHECK(step->summary.jMax == 2);
            CHECK(step->summary.c == 1);
            CHECK(step->summary.cMax == 1);
            CHECK(step->summary.score == 55);
        }
    }

    SECTION("source relations reject one defect at a time without publishing rows") {
        RowFixture fixture;
        auto& author = fixture.author;
        auto& doc = author.sources.front().document;
        SECTION("missing unused Pattern definition") {
            author.patterns.pop_back();
            checkRejected(author.compile(), "missing_pattern_definition",
                          "/gameplay/common/patternDefinitions");
        }
        SECTION("orphan Pattern definition") {
            doc.declarations.erase(doc.declarations.begin() + 4);
            checkRejected(author.compile(), "orphan_pattern_definition",
                          "/gameplay/common/patternDefinitions");
        }
        SECTION("duplicate Pattern definition") {
            author.patterns.push_back(author.patterns.front());
            checkRejected(author.compile(), "duplicate_pattern_definition",
                          "/gameplay/common/patternDefinitions");
        }
        SECTION("missing unused Measure definition") {
            author.measures.pop_back();
            checkRejected(author.compile(), "missing_measure_definition",
                          "/gameplay/common/measureDefinitions");
        }
        SECTION("orphan Measure definition") {
            doc.declarations.erase(doc.declarations.begin() + 5);
            checkRejected(author.compile(), "orphan_measure_definition",
                          "/gameplay/common/measureDefinitions");
        }
        SECTION("duplicate Measure definition") {
            author.measures.push_back(author.measures.front());
            checkRejected(author.compile(), "duplicate_measure_definition",
                          "/gameplay/common/measureDefinitions");
        }
        SECTION("retained Measure must have empty grade tokens") {
            author.measures.back().declaration.components.front().declaredGradeTokens.push_back(
                "G2");
            checkRejected(author.compile(), "invalid_relation", "/GPD0/measures");
        }
        SECTION("duplicate merged stable identity") {
            doc.declarations.push_back(doc.declarations.front());
            checkRejected(author.compile(), "duplicate_declaration", "/gameplay/declarations");
        }
        SECTION("requirement-to-Measure reference dangles") {
            doc.declarations.front().references.front().declarationOrdinal = 999;
            checkRejected(author.compile(), "dangling_declaration_reference",
                          "/gameplay/declarations");
        }
        SECTION("owner equal to entity count is outside the canonical entities") {
            author.rows.front().entityOrdinal = author.entityCount;
            checkRejected(author.compile(), "invalid_relation",
                          "/gameplay/requirements/0/entityOrdinal");
        }
        SECTION("tap/2 does not match the declared tap/1 even when another tap/1 succeeds") {
            author.rows.front().successWindows.front().phase.declarationOrdinal = 2;
            checkRejected(author.compile(), "invalid_relation",
                          "/gameplay/requirements/0/timing/successWindows/0/phase");
        }
    }

    SECTION("TT-01 negative and zero Stops return the exact two-sided boundary samples") {
        TimingFixture timing;
        timing.stops = {{beat(-1, 1), 10.0}, {beat(0, 1), 20.0}};
        auto map = TimingMap::compile(timing.view(), {});
        REQUIRE(map);
        REQUIRE(map->boundaries().stops.size() == 2);
        for (const auto [index, start, end, value] :
             {std::tuple{0U, -510000, -500000, -1.0}, std::tuple{1U, 0, 20000, 0.0}}) {
            CAPTURE(index);
            CHECK(map->boundaries().stops[index].start.value == start);
            CHECK(map->boundaries().stops[index].end.value == end);
            for (const int at : {start - 1, start, start + 1, end - 1, end, end + 1}) {
                CAPTURE(at);
                const auto sample = map->timeToBeat(cuexis::timing::TimeUs{at});
                REQUIRE(sample);
                const bool inside = at >= start && at < end;
                CHECK(sample->inStop == inside);
                const double expectedBeat = at < start ? value - 0.000002
                                            : at > end ? value + 0.000002
                                                       : value;
                CHECK(std::abs(sample->beat - expectedBeat) < 1e-12);
                const double progress =
                    inside ? static_cast<double>(at - start) / (end - start) : 0.0;
                CHECK(std::abs(sample->stopProgress - progress) < 1e-12);
            }
        }
        REQUIRE(map->beatToTime(beat(1, 1)));
        CHECK(map->beatToTime(beat(1, 1))->value == 520000);
    }
    SECTION("TT-02 separately rounded endpoints and both Stop diagnostics") {
        TimingFixture timing;
        timing.stops = {{beat(1, 2000000), 0.0005}};
        auto positive = TimingMap::compile(timing.view(), {});
        REQUIRE(positive);
        REQUIRE(positive->boundaries().stops.size() == 1);
        CHECK(positive->boundaries().stops.front().start.value == 0);
        CHECK(positive->boundaries().stops.front().end.value == 1);
        timing.stops.front().durationMs = 0.0001;
        auto empty = TimingMap::compile(timing.view(), {});
        REQUIRE_FALSE(empty);
        CHECK(empty.error().code() == "judgement.timebase.stop_quantized_interval_invalid");
        timing.stops = {{beat(0, 1), 0.0011}, {beat(1, 2500000), 0.003}};
        auto collision = TimingMap::compile(timing.view(), {});
        REQUIRE_FALSE(collision);
        CHECK(collision.error().code() == "judgement.timebase.stop_endpoint_collision");
        CHECK(fieldPathOf(collision.error()) == "/timing/stops/1");
        CHECK(fieldPathOf(collision.error(), "relatedFieldPath") == "/timing/stops/0");
    }
    SECTION("TT-03 signed limits and target-relative rounded endpoints") {
        using cuexis::timing::roundMicroseconds;
        for (const auto [input, expected] :
             {std::pair{0.5, 0}, std::pair{1.5, 2}, std::pair{2.5, 2}, std::pair{-0.5, 0},
              std::pair{-1.5, -2}, std::pair{-2.5, -2}}) {
            const auto rounded = roundMicroseconds(input);
            REQUIRE(rounded);
            CHECK(rounded->value == expected);
        }
        REQUIRE(roundMicroseconds(-0x1p63));
        CHECK(roundMicroseconds(-0x1p63)->value == std::numeric_limits<std::int64_t>::min());
        CHECK_FALSE(roundMicroseconds(0x1p63));
        CHECK_FALSE(roundMicroseconds(std::numeric_limits<double>::infinity()));
        for (const auto [target, low, high] :
             {std::tuple{100, 98, 102}, std::tuple{101, 99, 103}}) {
            CAPTURE(target);
            auto fixture = makeGp01Fixture(false, false, true, true, gp01Mode());
            auto& row = fixture.rows.front();
            row.beats.phaseTargets.front().second = fixture.tickBeat(target);
            fixture.anchor(target);
            row.successWindows.front().startMs = -0.0015;
            row.successWindows.front().endMs = 0.0025;
            const auto product = fixture.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            REQUIRE(product->requirements.size() == 1);
            const auto& timing = product->requirements.front().timing;
            REQUIRE(timing.phaseTargets.size() == 1);
            CHECK(timing.phaseTargets.front().chartTick.value() == target);
            REQUIRE(timing.successWindows.size() == 1);
            CHECK(timing.successWindows.front().start.value() == low);
            CHECK(timing.successWindows.front().end.value() == high);
        }
    }
    SECTION("TT-03 same-tick tempo order and phase identities are preserved") {
        TimingFixture timing;
        const auto laterBeat = beat(1, 2000000);
        timing.tempos = {{beat(0, 1), beat(0, 1), 120, 120, 0, 0},
                         {laterBeat, beat(0, 1), 60, 60, 0, 0}};
        const auto map = TimingMap::compile(timing.view(), {});
        REQUIRE(map);
        const auto boundaries = map->boundaries().tempos;
        REQUIRE(boundaries.size() == 2);
        CHECK(boundaries[0].beat == beat(0, 1));
        CHECK(boundaries[1].beat == laterBeat);
        CHECK(boundaries[0].at.value == 0);
        CHECK(boundaries[1].at.value == 0);
        const auto next = map->beatToTime(beat(1, 1));
        REQUIRE(next);
        CHECK(next->value == 1000000);
        const auto product = makeGp02Fixture(false).compile();
        REQUIRE(product);
        const auto& phases = product->requirements.at(0).timing.phaseTargets;
        REQUIRE(phases.size() == 3);
        CHECK(phases[1].phase == PhaseKind::body);
        CHECK(phases[2].phase == PhaseKind::tail);
        CHECK(phases[1].chartTick.value() == 1000);
        CHECK(phases[2].chartTick.value() == 1000);
    }
    SECTION("TT-03 absolute window end at INT64_MAX plus one rejects") {
        // With 1024 us/beat and beat 2^53-1, the anchor is exactly 2^63-1024
        // in binary64. This keeps timing-map validation in range and reserves only
        // the relative +1024 us endpoint to exercise checked addition.
        constexpr std::int64_t target = std::numeric_limits<std::int64_t>::max() - 1023;
        constexpr std::int64_t targetBeat = (std::int64_t{1} << 53) - 1;
        auto f = makeGp01Fixture(false, false, true, true, gp01Mode());
        f.timing.defaultBpm = 58593.75; // 60,000,000 / BPM == exactly 1024 us/beat.
        auto& row = f.rows.front();
        row.beats.end = row.beats.phaseTargets.front().second = beat(targetBeat, 1);
        f.anchors = {row.beats.end};
        row.successWindows.front().startMs = -1.0;
        row.successWindows.front().endMs = 1.024;
        const auto map = f.map();
        const auto mapDiagnostic =
            map ? std::string{"TimingMap::compile accepted the in-range 2^63-1024 anchor"}
                : std::string{map.error().code()} + " / " + reasonOf(map.error()) + " @ " +
                      fieldPathOf(map.error());
        INFO(mapDiagnostic);
        REQUIRE(map);
        const auto anchor = map->beatToTime(row.beats.end);
        const auto anchorDiagnostic =
            anchor ? std::string{"TimingMap::beatToTime returned the anchor"}
                   : std::string{anchor.error().code()} + " / " + reasonOf(anchor.error()) + " @ " +
                         fieldPathOf(anchor.error());
        INFO(anchorDiagnostic);
        REQUIRE(anchor);
        REQUIRE(anchor->value == target);
        const auto result = f.compile();
        INFO(compileDiagnostic(result));
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "judgement.timebase.tick_overflow");
        CHECK(fieldPathOf(result.error(), "category") == "budget_exceeded");
        CHECK(reasonOf(result.error()) == "tick_overflow");
        CHECK(fieldPathOf(result.error()) ==
              "/gameplay/requirements/0/timing/successWindows/0/endMs");

        // Move the target back exactly 128 beats. Keep the same +1024 us endpoint
        // and leave space for the GP fixture's grade bands and late-policy deadlines.
        row.beats.end = row.beats.phaseTargets.front().second = beat(targetBeat - 128, 1);
        f.anchors = {row.beats.end};
        const auto within = f.compile();
        INFO(compileDiagnostic(within));
        REQUIRE(within);
        REQUIRE(within->requirements.size() == 1);
        REQUIRE(within->requirements.front().timing.successWindows.size() == 1);
        CHECK(within->requirements.front().timing.successWindows.front().end.value() ==
              target - 128 * 1024 + 1024);
        ++row.successWindows.front().phase.declarationOrdinal;
        const auto wrongPhase = f.compile();
        checkRejected(wrongPhase, "invalid_relation",
                      "/gameplay/requirements/0/timing/successWindows/0/phase");
        CHECK(fieldPathOf(wrongPhase.error(), "category") == "invalid_relation");
    }
    SECTION("TT-04 legacy mapping preserves adjacent zero-connected Stops") {
        auto scale = cuexis::judgement::RationalDuration::create(1, 1);
        auto tempo = cuexis::judgement::RationalDuration::create(1, 1);
        REQUIRE(scale);
        REQUIRE(tempo);
        auto profile = cuexis::judgement::makeMicrosecondTimebase();
        profile.tickScale = *scale;
        profile.initialTempo = *tempo;
        profile.stopSections.push_back(cuexis::judgement::StopSection{
            .startBeat = *cuexis::judgement::RationalBeat::create(-1, 1),
            .endBeat = *cuexis::judgement::RationalBeat::create(0, 1),
            .duration = *cuexis::judgement::RationalDuration::create(4, 1)});
        profile.stopSections.push_back(cuexis::judgement::StopSection{
            .startBeat = *cuexis::judgement::RationalBeat::create(0, 1),
            .endBeat = *cuexis::judgement::RationalBeat::create(1, 1),
            .duration = *cuexis::judgement::RationalDuration::create(4, 1)});
        const std::array samples{std::tuple{-2, 1, -5}, std::tuple{-1, 1, -4},
                                 std::tuple{-1, 2, -4}, std::tuple{0, 1, 0},
                                 std::tuple{1, 2, 0},   std::tuple{1, 1, 4},
                                 std::tuple{2, 1, 5}};
        for (const auto& [n, d, expected] : samples) {
            const auto actual = cuexis::judgement::mapBeatToTick(
                profile, *cuexis::judgement::RationalBeat::create(n, d));
            REQUIRE(actual);
            CHECK(actual->tick().value() == expected);
        }
    }

    SECTION("TT-04 one Stop crossing the origin remains a legacy-profile rejection") {
        auto scale = cuexis::judgement::RationalDuration::create(1, 1);
        auto tempo = cuexis::judgement::RationalDuration::create(1, 1);
        auto stop = cuexis::judgement::RationalDuration::create(4, 1);
        REQUIRE(scale);
        REQUIRE(tempo);
        REQUIRE(stop);
        auto profile = cuexis::judgement::makeMicrosecondTimebase();
        profile.tickScale = *scale;
        profile.initialTempo = *tempo;
        profile.stopSections.push_back(cuexis::judgement::StopSection{
            .startBeat = *cuexis::judgement::RationalBeat::create(-1, 1),
            .endBeat = *cuexis::judgement::RationalBeat::create(1, 1),
            .duration = *stop});
        const auto result = cuexis::judgement::mapBeatToTick(
            profile, *cuexis::judgement::RationalBeat::create(1, 1));
        REQUIRE_FALSE(result);
        CHECK(result.error().code() != "judgement.timebase.stop_quantized_interval_invalid");
        CHECK(result.error().code() != "judgement.timebase.stop_endpoint_collision");
    }

    SECTION("TT-04 legacy Stop boundaries use the declared nonzero origin") {
        namespace j = cuexis::judgement;
        const auto at = [](int numerator, int denominator = 1) {
            return j::RationalBeat::create(numerator, denominator).value();
        };
        auto profile = j::makeMicrosecondTimebase();
        profile.originBeat = at(2);
        profile.tickScale = j::RationalDuration::create(1, 1).value();
        profile.initialTempo = profile.tickScale;
        const auto stop = [&](int start, int end) {
            return j::StopSection{at(start), at(end), j::RationalDuration::create(4, 1).value()};
        };
        const auto checkTick = [&](int n, int d, int expected) {
            CAPTURE(n, d, expected);
            const auto mapped = j::mapBeatToTick(profile, at(n, d));
            REQUIRE(mapped);
            CHECK(mapped->tick().value() == expected);
        };
        SECTION("strictly crossing beat two rejects even when querying the origin") {
            profile.stopSections = {stop(1, 3)};
            const auto mapped = j::mapBeatToTick(profile, profile.originBeat);
            REQUIRE_FALSE(mapped);
            CHECK(mapped.error().code() == "judgement.timebase.profile_invalid");
            CHECK(fieldPathOf(mapped.error(), "field.path") == "stopSections");
        }
        SECTION("two adjacent Stops can end and start at beat two") {
            profile.stopSections = {stop(1, 2), stop(2, 3)};
            checkTick(0, 1, -5);
            checkTick(1, 1, -4);
            checkTick(3, 2, -4);
            checkTick(2, 1, 0);
            checkTick(5, 2, 0);
            checkTick(3, 1, 4);
            checkTick(4, 1, 5);
        }
        SECTION("a Stop crossing absolute beat zero lies entirely before beat two") {
            profile.stopSections = {stop(-1, 1)};
            checkTick(-2, 1, -6);
            checkTick(-1, 1, -5);
            checkTick(0, 1, -5);
            checkTick(1, 1, -1);
            checkTick(2, 1, 0);
        }
    }

    SECTION("TT-05 a linear tempo ramp saves the same discrete anchor as the judgement target") {
        auto f = makeGp01Fixture(false, false, true, true, gp01Mode());
        f.timing.tempos = {{beat(0, 1), beat(4, 1), 120, 240, 1, 1}};
        const auto map = f.map();
        REQUIRE(map);
        const auto product = f.compile();
        REQUIRE(product);
        const auto presentationAnchor = map->beatToTime(beat(2, 1));
        REQUIRE(presentationAnchor);
        CHECK(presentationAnchor->value == 810930);
        REQUIRE(product->requirements.size() == 1);
        REQUIRE(product->requirements[0].timing.phaseTargets.size() == 1);
        CHECK(product->requirements[0].timing.phaseTargets[0].chartTick.value() == 810930);
        const auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        for (const auto tick : {810929, 810930}) {
            CAPTURE(tick);
            const auto sample = map->timeToBeat(cuexis::timing::TimeUs{tick});
            REQUIRE(sample);
            CHECK(sample->beat < 2.0);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{15, 1});
            REQUIRE(kernel);
            const auto receipt = kernel->receiveCanonicalBatch(std::array{tapRecord(tick)});
            REQUIRE(receipt);
            REQUIRE(receipt->size() == 1);
            REQUIRE(receipt->front().accepted);
            const auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{tick});
            REQUIRE(step);
            REQUIRE(step->events.size() == 1);
            checkEvent(*kernel, step->events.front(), Tick{tick}, Outcome::hit, "Great",
                       TimingDirection::exact, tick == 810929 ? -1 : 0);
        }
    }
    SECTION("TT-06 zero-duration tempo step keeps independent anchors across a Stop") {
        TimingFixture timing;
        timing.defaultBpm = 120.0;
        timing.tempos = {{beat(1, 1), beat(0, 1), 120, 120, 0, 0}};
        timing.stops = {{beat(2, 1), 20.0}};
        const std::vector<RationalBeat> anchors{beat(0, 1), beat(1, 1), beat(3, 2), beat(2, 1),
                                                beat(3, 1)};
        const auto map = TimingMap::compile(timing.view(), anchors);
        REQUIRE(map);
        const auto tempos = map->boundaries().tempos;
        REQUIRE(tempos.size() == 1);
        CHECK(tempos[0].beat == beat(1, 1));
        CHECK(tempos[0].at.value == 500000);
        REQUIRE(map->boundaries().stops.size() == 1);
        CHECK(map->boundaries().stops[0].start.value == 1000000);
        CHECK(map->boundaries().stops[0].end.value == 1020000);
        const auto checkAnchor = [&](std::int64_t numerator, std::int64_t denominator,
                                     std::int64_t at) {
            const auto resolved = map->beatToTime(beat(numerator, denominator));
            REQUIRE(resolved);
            CHECK(resolved->value == at);
        };
        checkAnchor(0, 1, 0);
        checkAnchor(1, 1, 500000);
        checkAnchor(3, 2, 750000);
        checkAnchor(2, 1, 1000000);
        checkAnchor(3, 1, 1520000);
        const auto inside = map->timeToBeat(cuexis::timing::TimeUs{1000000});
        REQUIRE(inside);
        CHECK(inside->inStop);
        CHECK(inside->beat == 2.0);
        const auto afterStop = map->timeToBeat(cuexis::timing::TimeUs{1020000});
        REQUIRE(afterStop);
        CHECK_FALSE(afterStop->inStop);

        // The authored offset is quantised once and does not move a discrete anchor.
        ChartTimingSource source;
        source.offsetMs = 20.001;
        source.defaultBpm = 120.0;
        source.tempoEvents = {{chartBeat(1, 1), chartBeat(0, 1), 120, 120, 0, 0}};
        source.stops = {{chartBeat(2, 1), 20.0}};
        const auto compiled = cuexis::chart::compileChartTiming(source, anchors);
        REQUIRE(compiled);
        CHECK(compiled->chartOffsetUs == 20001);
        CHECK(compiled->map.beatToTime(beat(1, 1))->value == 500000);
        CHECK(compiled->map.beatToTime(beat(3, 2))->value == 750000);
        CHECK(compiled->map.beatToTime(beat(3, 1))->value == 1520000);
        CHECK(compiled->map.timeToBeat(cuexis::timing::TimeUs{1020000})->beat == 2.0);
    }
    SECTION("TT-07 same zero anchor rejects both foreign source tempos") {
        CompileFixture f;
        f.authored.authored.beats.end = beat(0, 1);
        f.authored.authored.beats.phaseTargets.front().second = beat(0, 1);
        const auto map = f.map();
        REQUIRE(map);
        REQUIRE(map->boundaries().anchors.size() == 1);
        // Signed zero is legal in the tempo-curve slope fields and compares as the same
        // source value; exercise both signs through map compilation and the source gate.
        for (const auto slopes : {std::pair{0.0, -0.0}, std::pair{-0.0, 0.0}}) {
            CompileFixture zeroSlope;
            zeroSlope.timing.tempos = {
                {beat(0, 1), beat(4, 1), 120, 240, slopes.first, slopes.second}};
            zeroSlope.authored.authored.beats.end = beat(0, 1);
            zeroSlope.authored.authored.beats.phaseTargets.front().second = beat(0, 1);
            const auto zeroMap = zeroSlope.map();
            REQUIRE(zeroMap);
            zeroSlope.timing.tempos.front().startSlope = slopes.second;
            zeroSlope.timing.tempos.front().endSlope = slopes.first;
            REQUIRE(zeroMap->matchesSource(zeroSlope.timing.view()));
            const auto accepted = cuexis::judgement::compileBeatGameplay(
                zeroSlope.authored.view(zeroSlope.timing), *zeroMap,
                zeroSlope.authored.context(zeroSlope.capabilities, zeroSlope.contentLimits,
                                           zeroSlope.patternBudget, zeroSlope.prepareLimits));
            INFO(compileDiagnostic(accepted));
            CHECK(accepted);
        }
        for (double bpm : {120.0, 60.0, 121.0}) {
            f.timing.defaultBpm = bpm;
            auto local = f.map();
            REQUIRE(local);
            REQUIRE(local->boundaries().anchors.size() == 1);
            CHECK(local->boundaries().anchors.front().at.value == 0);
            auto result = cuexis::judgement::compileBeatGameplay(
                f.authored.view(f.timing), *map,
                f.authored.context(f.capabilities, f.contentLimits, f.patternBudget,
                                   f.prepareLimits));
            if (bpm == 120.0) {
                INFO(compileDiagnostic(result));
                REQUIRE(result);
            } else {
                checkRejected(result, "timing_source_mismatch", "/timing");
            }
        }
    }

    SECTION("zero-beat Stop keeps [S, E) and the E sample outside") {
        TimingFixture fixture;
        fixture.stops.push_back(cuexis::timing::Stop{RationalBeat::zero(), 20.0});
        auto map = TimingMap::compile(fixture.view(), {});
        REQUIRE(map);
        CHECK(map->beatToTime(RationalBeat::zero())->value == 0);
        const auto beginning = map->timeToBeat(cuexis::timing::TimeUs{0});
        REQUIRE(beginning);
        CHECK(beginning->inStop);
        REQUIRE(beginning->stopBeat.has_value());
        CHECK(*beginning->stopBeat == RationalBeat::zero());
        const auto end = map->timeToBeat(cuexis::timing::TimeUs{20000});
        REQUIRE(end);
        CHECK_FALSE(end->inStop);
        CHECK(end->beat == 0.0);
        CHECK(end->stopProgress == 0.0);
    }

    SECTION("half-tick boundary rounds to even and moves from 810929 to 810930") {
        TimingFixture fixture;
        fixture.defaultBpm = 60000.0;
        const auto exactBefore = RationalBeat::create(810929, 1000);
        const auto exactAfter = RationalBeat::create(810930, 1000);
        const auto halfBefore = RationalBeat::create(1621859, 2000); // 810929.5 us
        const auto halfEven = RationalBeat::create(1621857, 2000);   // 810928.5 us
        REQUIRE(exactBefore);
        REQUIRE(exactAfter);
        REQUIRE(halfBefore);
        REQUIRE(halfEven);
        const std::vector<RationalBeat> anchors{*exactBefore, *exactAfter, *halfBefore, *halfEven};
        auto map = TimingMap::compile(fixture.view(), anchors);
        REQUIRE(map);
        CHECK(map->beatToTime(*exactBefore)->value == 810929);
        CHECK(map->beatToTime(*exactAfter)->value == 810930);
        CHECK(map->beatToTime(*halfBefore)->value == 810930);
        CHECK(map->beatToTime(*halfEven)->value == 810928);
    }

    SECTION("T-11 Chart timing source compiles into the shared Chart timing") {
        ChartTimingSource source;
        source.offsetMs = 12.5;
        source.defaultBpm = 120.0;
        source.stops.push_back(cuexis::chart::ChartStopSource{chartBeat(0, 1), 20.0});
        const std::vector<RationalBeat> anchors{RationalBeat::zero()};
        auto compiled = cuexis::chart::compileChartTiming(source, anchors);
        REQUIRE(compiled);
        CHECK(compiled->chartOffsetUs == 12500);
        CHECK(compiled->map.beatToTime(RationalBeat::zero())->value == 0);
        CHECK(compiled->map.timeToBeat(cuexis::timing::TimeUs{10000})->inStop);
    }

    SECTION("author compiler produces runtime records, canonical score and basis") {
        CompileFixture fixture;
        auto map = fixture.map();
        REQUIRE(map);
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        auto product = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(fixture.timing), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->requirements.size() == 1);
        const auto& requirement = product->requirements.front();
        CHECK(requirement.timing.phaseTargets.size() == 1);
        CHECK(requirement.timing.phaseTargets.front().chartTick.value() == 500000);
        REQUIRE(requirement.timing.successWindows.size() == 1);
        CHECK(requirement.timing.successWindows.front().start.value() == 450000);
        CHECK(requirement.timing.successWindows.front().end.value() == 550000);
        CHECK(requirement.deadline.value() == 1000000);
        REQUIRE(requirement.measure.size() == 1);
        REQUIRE(requirement.measure.front().gradeTableIndex.has_value());
        CHECK(*requirement.measure.front().gradeTableIndex == 0);
        CHECK(requirement.expandedPatternNodes.has_value());
        REQUIRE(product->normalizedScore.units.size() == 1);
        CHECK(product->normalizedScore.units.front().phaseIndices == std::vector<std::uint32_t>{0});
        CHECK(product->normalizedScore.gradeTables.front().id == "main");
        CHECK(product->normalizedScore.basis.jMax == 10);
        CHECK(product->normalizedScore.basis.cMax == 0);
        CHECK(product->beatKeys.size() == 1);
    }

    SECTION("source selection duplication is rejected before any sorting can hide it") {
        CompileFixture fixture;
        fixture.authored.authored.gradeTables.clear();
        fixture.authored.authored.gradeTables.push_back(BeatGradeSelection{PhaseKind::tap, "main"});
        fixture.authored.authored.gradeTables.push_back(BeatGradeSelection{PhaseKind::tap, "main"});
        auto map = fixture.map();
        REQUIRE(map);
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        auto rejected = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(fixture.timing), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "judgement.execution.relation_invalid");
        CHECK(reasonOf(rejected.error()) == "duplicate_grade_selection");
    }

    SECTION("canonical ordering accepts reordered source values") {
        CompileFixture fixture;
        fixture.authored.gradeTables.clear();
        fixture.authored.gradeTables.push_back(cuexis::judgement::BeatGradeTable{
            "zeta", -2.0, 2.0, {{"B", -2.0, 0.0}, {"A", 0.0, 2.0}}});
        fixture.authored.gradeTables.push_back(
            cuexis::judgement::BeatGradeTable{"alpha", -1.0, 1.0, {{"D", -1.0, 1.0}}});
        fixture.authored.authored.gradeTables.clear();
        fixture.authored.authored.gradeTables.push_back(
            BeatGradeSelection{PhaseKind::tap, "alpha"});
        fixture.authored.mode.rules.clear();
        fixture.authored.mode.rules.push_back(
            ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::hit, std::string{"D"}, true, 7,
                         cuexis::judgement::ComboAction::increment});
        fixture.authored.mode.rules.push_back(
            ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::hit, std::string{"A"}, true, 6,
                         cuexis::judgement::ComboAction::keep});
        fixture.authored.mode.rules.push_back(
            ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::hit, std::string{"B"}, true, 4,
                         cuexis::judgement::ComboAction::keep});
        fixture.authored.mode.rules.push_back(
            ScoreRuleRow{PhaseKind::tap, cuexis::judgement::Outcome::miss, std::nullopt, true, 0,
                         cuexis::judgement::ComboAction::keep});
        auto map = fixture.map();
        REQUIRE(map);
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        auto product = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(fixture.timing), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->normalizedScore.gradeTables.size() == 2);
        CHECK(product->normalizedScore.gradeTables[0].id == "alpha");
        CHECK(product->normalizedScore.gradeTables[1].id == "zeta");
        REQUIRE(product->normalizedScore.gradeTables[1].intervals.size() == 2);
        CHECK(product->normalizedScore.gradeTables[1].intervals[0].grade == "B");
        CHECK(product->normalizedScore.gradeTables[1].intervals[1].grade == "A");
        REQUIRE(product->normalizedScore.mode.rules.size() == 4);
        const auto& rules = product->normalizedScore.mode.rules;
        const std::array grades{std::optional<std::string>{"A"}, std::optional<std::string>{"B"},
                                std::optional<std::string>{"D"}, std::optional<std::string>{}};
        for (std::size_t i = 0; i < rules.size(); ++i) {
            CHECK(rules[i].phase == PhaseKind::tap);
            CHECK(rules[i].outcome == (i == 3 ? Outcome::miss : Outcome::hit));
            CHECK(rules[i].grade == grades[i]);
        }
    }

    SECTION("GP-01 instance grade override requires a matching Measure component") {
        auto f = makeGp02Fixture(false);
        auto& selected = f.rows.front().gradeTables.front();
        selected.phase = PhaseKind::head;
        checkRejected(f.compile(), "invalid_grade_selection",
                      "/gameplay/requirements/0/gradeTables");
    }

    SECTION("GP-01 scoring selections preserve canonical units after reversal") {
        auto f = makeGp02Fixture(false);
        auto& selections = f.rows.front().scoring;
        selections = {
            {PhaseKind::head, "pair"}, {PhaseKind::body, "solo"}, {PhaseKind::tail, "pair"}};
        for (int order = 0; order < 2; ++order) {
            const auto result = f.compile();
            INFO(compileDiagnostic(result));
            REQUIRE(result);
            const auto& units = result->normalizedScore.units;
            REQUIRE(units.size() == 2);
            CHECK(units[0].phaseIndices == std::vector<std::uint32_t>{0, 2});
            CHECK(units[1].phaseIndices == std::vector<std::uint32_t>{1});
            std::reverse(selections.begin(), selections.end());
        }
    }

    SECTION("window phase ordinal mismatch is rejected with the source field path") {
        CompileFixture fixture;
        auto authored = fixture.authored.authored;
        REQUIRE(authored.successWindows.size() == 1);
        authored.successWindows.front().phase.declarationOrdinal = 1;
        auto map = fixture.map();
        REQUIRE(map);
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        std::vector<GameplaySource> sources{fixture.authored.source};
        auto& phases = sources.front().document.requirements.front().phases;
        REQUIRE(phases.size() == 1);
        phases.front().declarationOrdinal = 1;
        std::vector<BeatRequirementSource> authoredRows{std::move(authored)};
        cuexis::judgement::DeclaredCapabilitySet declaredCapabilities;
        cuexis::judgement::FeatureClosure declaredFeatures;
        cuexis::judgement::ClosureContributions closureContributions;
        const auto view = BeatGameplaySourceView{fixture.timing.view(),
                                                 sources,
                                                 {},
                                                 {},
                                                 authoredRows,
                                                 1,
                                                 fixture.authored.gradeTables,
                                                 {},
                                                 fixture.authored.mode,
                                                 fixture.authored.latePolicy,
                                                 declaredCapabilities,
                                                 declaredFeatures,
                                                 closureContributions,
                                                 "gameplay.execution.beat-us.v1",
                                                 "gameplay.normalization.beat-us.v1",
                                                 "coordinator.policy.greedy_v1"};
        const auto context =
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits);
        const auto baseline = cuexis::judgement::compileBeatGameplay(view, *map, context);
        INFO(compileDiagnostic(baseline));
        REQUIRE(baseline);
        REQUIRE(baseline->rows.gpr0.size() == 1);
        REQUIRE(baseline->requirements.size() == 1);
        REQUIRE(baseline->requirements.front().timing.successWindows.size() == 1);
        CHECK(baseline->requirements.front().timing.successWindows.front().phase ==
              PhaseDeclaration{PhaseKind::tap, 1});
        authoredRows.front().successWindows.front().phase.declarationOrdinal = 2;
        checkRejected(cuexis::judgement::compileBeatGameplay(view, *map, context),
                      "invalid_relation", "/gameplay/requirements/0/timing/successWindows/0/phase");
    }

    SECTION("a mismatched timing source is rejected before any row is produced") {
        CompileFixture fixture;
        auto map = fixture.map();
        REQUIRE(map);
        auto changed = fixture.timing;
        changed.defaultBpm = 60.0;
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        auto rejected = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(changed), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "judgement.execution.relation_invalid");
        CHECK(reasonOf(rejected.error()) == "timing_source_mismatch");
        CHECK(fieldPathOf(rejected.error()) == "/timing");
    }

    SECTION("quantized interval collapse and exact-band loss are rejected") {
        CompileFixture fixture;
        fixture.authored.gradeTables.clear();
        fixture.authored.gradeTables.push_back(
            BeatGradeTable{"main", -0.0001, 0.0001, {{"A", 0.0001, 0.0004}}});
        auto map = fixture.map();
        REQUIRE(map);
        const auto capabilities = fixture.capabilities;
        const auto contentLimits = fixture.contentLimits;
        const auto patternBudget = fixture.patternBudget;
        const auto prepareLimits = fixture.prepareLimits;
        auto rejected = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(fixture.timing), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "judgement.execution.relation_invalid");
        CHECK(reasonOf(rejected.error()) == "exact_band");

        fixture.authored.gradeTables.clear();
        fixture.authored.gradeTables.push_back(
            BeatGradeTable{"main", -1.0, 1.0, {{"A", 0.0001, 0.0004}}});
        auto collapsed = cuexis::judgement::compileBeatGameplay(
            fixture.authored.view(fixture.timing), *map,
            fixture.authored.context(capabilities, contentLimits, patternBudget, prepareLimits));
        REQUIRE_FALSE(collapsed);
        CHECK(reasonOf(collapsed.error()) == "interval_collapsed");
    }

    SECTION("the product to Prepared bridge keeps the compiled records and the score basis") {
        auto fixture = makeGp01Fixture(false, false, true, true, gp01Mode());
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        CHECK_FALSE(product->rows.gph0.empty());
        CHECK_FALSE(product->rows.gpd0Patterns.empty());
        CHECK_FALSE(product->rows.gpd0Measures.empty());
        REQUIRE(product->normalizedScore.units.size() == 1);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        CHECK(prepared->requirements().size() == product->requirements.size());
        CHECK(prepared->timers().size() == product->timers.size());
        CHECK(prepared->settlementCapacity() == 1);
        CHECK(prepared->identity() == "prepared.t12");
        REQUIRE(prepared->records().normalizedScore != nullptr);
        CHECK(prepared->records().normalizedScore->basis.jMax == 2);
        CHECK(prepared->records().normalizedScore->basis.cMax == 1);
        CHECK(prepared->records().timebase.identity == "engine.tick.us.v1");
        CHECK(prepared->identityDeclarations().ruleset.interfaceProjectionToken == "ruleset.t12");
    }

    SECTION("GP-01 two grades settle Error/Exact/Late with real errors and 55/100") {
        auto fixture = makeGp01Fixture(false, false, true, true, gp01Mode());
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        const std::vector<std::int64_t> errors{-50000, -10001, -10000, 0,     8000,
                                               9999,   10000,  14999,  15000, 49999};
        const std::vector<std::string> grades{"Good",  "Good", "Great", "Great", "Great",
                                              "Great", "Good", "Good",  "Good",  "Good"};
        const std::vector<TimingDirection> directions{
            TimingDirection::early, TimingDirection::early, TimingDirection::exact,
            TimingDirection::exact, TimingDirection::exact, TimingDirection::exact,
            TimingDirection::exact, TimingDirection::exact, TimingDirection::late,
            TimingDirection::late};
        for (std::size_t index = 0; index < errors.size(); ++index) {
            auto kernel = rt::AdvanceKernel::prepare(
                *prepared, cuexis::judgement::RunKey{1, static_cast<std::uint64_t>(index + 1)});
            REQUIRE(kernel);
            auto receipt = kernel->receiveCanonicalBatch(
                std::vector<rt::TickRecord>{tapRecord(1000000 + errors[index])});
            REQUIRE(receipt);
            REQUIRE(receipt->size() == 1);
            CHECK(receipt->front().accepted);
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(step);
            REQUIRE(step->events.size() == 1);
            checkEvent(*kernel, step->events.front(), Tick{1000000 + errors[index]}, Outcome::hit,
                       grades[index], directions[index], errors[index]);
            const bool great = grades[index] == "Great";
            CHECK(step->summary.j == (great ? 2 : 1));
            CHECK(step->summary.c == 1);
            CHECK(step->summary.jMax == 2);
            CHECK(step->summary.cMax == 1);
            CHECK(step->summary.score == (great ? 100U : 55U));
        }
    }

    SECTION("GP-01 five tables score 28/46/64/82/100 and keep the previous grade at left-1") {
        auto fixture = makeGp01Fixture(true, true, false, true, gp01FiveMode());
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->normalizedScore.basis.jMax == 5);
        REQUIRE(product->normalizedScore.basis.cMax == 1);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        const std::vector<std::int64_t> lefts{-50000, -30000, -10000, 10000, 30000};
        const std::vector<std::string> names{"G1", "G2", "G3", "G4", "G5"};
        const std::vector<std::uint32_t> scores{28, 46, 64, 82, 100};
        for (std::size_t index = 0; index < lefts.size(); ++index) {
            auto kernel = rt::AdvanceKernel::prepare(
                *prepared, cuexis::judgement::RunKey{2, static_cast<std::uint64_t>(index + 1)});
            REQUIRE(kernel);
            REQUIRE(kernel->receiveCanonicalBatch(
                std::vector<rt::TickRecord>{tapRecord(1000000 + lefts[index])}));
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(step);
            REQUIRE(step->events.size() == 1);
            checkEventCore(*kernel, step->events.front(), Tick{1000000 + lefts[index]},
                           Outcome::hit, names[index], lefts[index]);
            CHECK(step->summary.j == static_cast<std::int64_t>(index + 1));
            CHECK(step->summary.score == scores[index]);
        }
        for (std::size_t index = 1; index < lefts.size(); ++index) {
            auto kernel = rt::AdvanceKernel::prepare(
                *prepared, cuexis::judgement::RunKey{3, static_cast<std::uint64_t>(index)});
            REQUIRE(kernel);
            REQUIRE(kernel->receiveCanonicalBatch(
                std::vector<rt::TickRecord>{tapRecord(1000000 + lefts[index] - 1)}));
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(step);
            REQUIRE(step->events.size() == 1);
            CHECK(gradeName(*kernel, step->events.front()) == names[index - 1]);
            REQUIRE(step->events.front().error.has_value());
            CHECK(step->events.front().error->value() == lefts[index] - 1);
        }
    }

    SECTION("GP-01 the note type defaults to main and an instance selection overrides five") {
        auto defaultFixture = makeGp01Fixture(false, false, true, true, gp01Mode());
        auto defaultProduct = defaultFixture.compile();
        INFO(compileDiagnostic(defaultProduct));
        REQUIRE(defaultProduct);
        auto defaultPrepared = prepareProduct(*defaultProduct);
        REQUIRE(defaultPrepared);
        auto defaultKernel =
            rt::AdvanceKernel::prepare(*defaultPrepared, cuexis::judgement::RunKey{4, 1});
        REQUIRE(defaultKernel);
        REQUIRE(
            defaultKernel->receiveCanonicalBatch(std::vector<rt::TickRecord>{tapRecord(970000)}));
        auto defaultStep =
            advanceStep(*defaultKernel, defaultPrepared->settlementCapacity(), Tick{1050003});
        REQUIRE(defaultStep);
        REQUIRE(defaultStep->events.size() == 1);
        checkEvent(*defaultKernel, defaultStep->events.front(), Tick{970000}, Outcome::hit, "Good",
                   TimingDirection::early, -30000);
        CHECK(defaultStep->summary.score == 55U);

        auto overrideFixture = makeGp01Fixture(true, true, true, true, gp01FiveMode());
        overrideFixture.gradeTables.push_back(gp01MainTable());
        auto overrideProduct = overrideFixture.compile();
        INFO(compileDiagnostic(overrideProduct));
        REQUIRE(overrideProduct);
        auto overridePrepared = prepareProduct(*overrideProduct);
        REQUIRE(overridePrepared);
        auto overrideKernel =
            rt::AdvanceKernel::prepare(*overridePrepared, cuexis::judgement::RunKey{4, 2});
        REQUIRE(overrideKernel);
        REQUIRE(
            overrideKernel->receiveCanonicalBatch(std::vector<rt::TickRecord>{tapRecord(970000)}));
        auto overrideStep =
            advanceStep(*overrideKernel, overridePrepared->settlementCapacity(), Tick{1050003});
        REQUIRE(overrideStep);
        REQUIRE(overrideStep->events.size() == 1);
        checkEvent(*overrideKernel, overrideStep->events.front(), Tick{970000}, Outcome::hit, "G2",
                   TimingDirection::early, -30000);
        CHECK(overrideStep->summary.score == 46U);
    }

    SECTION("GP-01 an unselected table keeps the real error but no grade or direction") {
        auto fixture = makeGp01Fixture(false, false, false, true, gp01UnselectedMode());
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->normalizedScore.units.empty());
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{5, 1});
        REQUIRE(kernel);
        REQUIRE(kernel->receiveCanonicalBatch(std::vector<rt::TickRecord>{tapRecord(970000)}));
        auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
        REQUIRE(step);
        REQUIRE(step->events.size() == 1);
        const auto& event = step->events.front();
        CHECK(event.tick == Tick{970000});
        CHECK(event.outcome == Outcome::hit);
        REQUIRE(event.error.has_value());
        CHECK(event.error->value() == -30000);
        CHECK(event.gradeIndex == kUngraded);
        CHECK(directionName(event.direction) == "none");
        CHECK(step->summary.j == 0);
        CHECK(step->summary.c == 0);
        CHECK(step->summary.score == 0U);
    }

    SECTION("GP-01 the deadline Miss waits for the close threshold and never repeats") {
        auto run = [](bool withPress) {
            auto fixture = makeGp01Fixture(false, false, true, true, gp01Mode());
            auto product = fixture.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(
                *prepared, cuexis::judgement::RunKey{6, withPress ? 1U : 2U});
            REQUIRE(kernel);
            if (withPress) {
                auto receipt =
                    kernel->receiveCanonicalBatch(std::vector<rt::TickRecord>{tapRecord(1050000)});
                REQUIRE(receipt);
                CHECK(receipt->front().accepted);
            }
            auto before = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050002});
            REQUIRE(before);
            CHECK(before->events.empty());
            CHECK(before->summary.score == 0U);
            auto at = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050003});
            REQUIRE(at);
            REQUIRE(at->events.size() == 1);
            checkEvent(*kernel, at->events.front(), Tick{1050000}, Outcome::miss, "", std::nullopt,
                       std::nullopt);
            CHECK(at->events.front().gradeIndex == kUngraded);
            CHECK(at->summary.j == 0);
            CHECK(at->summary.c == 0);
            CHECK(at->summary.score == 0U);
            auto again = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050004});
            REQUIRE(again);
            CHECK(again->events.empty());
        };
        run(false);
        run(true);
    }

    SECTION("phase target source order is canonical and the declared set is closed") {
        auto fixture = makeGp02Fixture(false);
        auto& targets = fixture.rows.front().beats.phaseTargets;
        SECTION("reversed targets preserve canonical beat keys and runtime targets") {
            const auto baseline = fixture.compile();
            INFO(compileDiagnostic(baseline));
            REQUIRE(baseline);
            std::ranges::reverse(targets);
            const auto reversed = fixture.compile();
            INFO(compileDiagnostic(reversed));
            REQUIRE(reversed);
            const std::vector expectedBeats{
                std::pair{PhaseKind::head, fixture.tickBeat(900)},
                std::pair{PhaseKind::body, fixture.tickBeat(1000)},
                std::pair{PhaseKind::tail, fixture.tickBeat(1000)},
            };
            const std::vector expectedTicks{
                rt::PhaseTarget{PhaseKind::head, Tick{900}},
                rt::PhaseTarget{PhaseKind::body, Tick{1000}},
                rt::PhaseTarget{PhaseKind::tail, Tick{1000}},
            };
            for (const auto* product : {&*baseline, &*reversed}) {
                REQUIRE(product->beatKeys.size() == 1);
                REQUIRE(product->requirements.size() == 1);
                CHECK(product->beatKeys.front().phaseTargets == expectedBeats);
                CHECK(product->requirements.front().timing.phaseTargets == expectedTicks);
            }
        }
        SECTION("an extra target for an undeclared phase is rejected") {
            targets.emplace_back(PhaseKind::tap, fixture.rows.front().beats.end);
            checkRejected(fixture.compile(), "phase_target",
                          "/gameplay/requirements/0/timing/phaseTargets");
        }
        SECTION("a missing target is rejected") {
            targets.pop_back();
            checkRejected(fixture.compile(), "phase_target",
                          "/gameplay/requirements/0/timing/phaseTargets");
        }
        SECTION("a duplicate target cannot substitute for another phase") {
            targets.back() = targets.front();
            checkRejected(fixture.compile(), "phase_target",
                          "/gameplay/requirements/0/timing/phaseTargets");
        }
    }

    SECTION("GP-02 the compiled Hold settles the four release branches") {
        auto fixture = makeGp02Fixture(false);
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->requirements.size() == 1);
        REQUIRE(product->normalizedScore.basis.jMax == 10);
        REQUIRE(product->normalizedScore.basis.cMax == 6);
        REQUIRE(product->normalizedScore.units.size() == 3);
        REQUIRE(product->requirements.front().measure.size() == 2);
        REQUIRE(product->requirements.front().measure.front().gradeTableIndex.has_value());
        CHECK(product->requirements.front().deadline == Tick{1040});
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        REQUIRE(prepared->settlementCapacity() == 3);

        const auto settle = [&prepared](std::optional<std::int64_t> release, std::uint64_t epoch) {
            auto kernel =
                rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{7, epoch});
            REQUIRE(kernel);
            std::vector<rt::TickRecord> batch{tapRecord(900)};
            if (release) {
                batch.push_back(tapRecord(*release, "channel.zero", rt::InputAction::release));
            }
            REQUIRE(kernel->receiveCanonicalBatch(batch));
            auto step = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1103});
            REQUIRE(step);
            return std::pair<rt::AdvanceKernel, TraceStep>{std::move(*kernel), std::move(*step)};
        };

        auto first = settle(950, 1);
        REQUIRE(first.second.events.size() == 3);
        checkEvent(first.first, first.second.events[0], Tick{900}, Outcome::hit, "", std::nullopt,
                   std::nullopt);
        checkEvent(first.first, first.second.events[1], Tick{950}, Outcome::miss, "break",
                   TimingDirection::early, -50);
        checkEvent(first.first, first.second.events[2], Tick{950}, Outcome::miss, "", std::nullopt,
                   std::nullopt);
        CHECK(first.second.summary.j == 3);
        CHECK(first.second.summary.c == 1);
        CHECK(first.second.summary.score == 29U);

        auto second = settle(1011, 2);
        REQUIRE(second.second.events.size() == 3);
        checkEvent(second.first, second.second.events[0], Tick{900}, Outcome::hit, "", std::nullopt,
                   std::nullopt);
        checkEvent(second.first, second.second.events[1], Tick{1000}, Outcome::hit, "",
                   std::nullopt, std::nullopt);
        checkEvent(second.first, second.second.events[2], Tick{1011}, Outcome::miss, "release",
                   TimingDirection::exact, 11);
        CHECK(second.second.summary.j == 5);
        CHECK(second.second.summary.c == 3);
        CHECK(second.second.summary.score == 50U);
        CHECK(second.second.summary.jMax == 10);
        CHECK(second.second.summary.cMax == 6);

        for (const auto release :
             {std::optional<std::int64_t>{}, std::optional<std::int64_t>{1020}}) {
            auto third = settle(release, release ? 4 : 3);
            REQUIRE(third.second.events.size() == 3);
            checkEvent(third.first, third.second.events[0], Tick{900}, Outcome::hit, "",
                       std::nullopt, std::nullopt);
            checkEvent(third.first, third.second.events[1], Tick{1000}, Outcome::hit, "",
                       std::nullopt, std::nullopt);
            checkEvent(third.first, third.second.events[2], Tick{1020}, Outcome::miss, "",
                       std::nullopt, std::nullopt);
            CHECK(third.second.events[2].gradeIndex == kUngraded);
            CHECK(third.second.summary.j == 4);
            CHECK(third.second.summary.c == 3);
            CHECK(third.second.summary.score == 41U);
        }

        auto fourth = settle(1019, 5);
        REQUIRE(fourth.second.events.size() == 3);
        checkEvent(fourth.first, fourth.second.events[0], Tick{900}, Outcome::hit, "", std::nullopt,
                   std::nullopt);
        checkEvent(fourth.first, fourth.second.events[1], Tick{1000}, Outcome::hit, "",
                   std::nullopt, std::nullopt);
        checkEvent(fourth.first, fourth.second.events[2], Tick{1019}, Outcome::hit, "release",
                   TimingDirection::late, 19);
        CHECK(fourth.second.summary.j == 10);
        CHECK(fourth.second.summary.c == 6);
        CHECK(fourth.second.summary.score == 100U);
    }

    SECTION("GP-02 a release observed one tick before the frontier forwards to dispatch 851") {
        auto fixture = makeGp02Fixture(false);
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{8, 1});
        REQUIRE(kernel);
        std::vector<rt::TickRecord> press{tapRecord(850)};
        REQUIRE(kernel->receiveCanonicalBatch(press));
        auto head = advanceStep(*kernel, prepared->settlementCapacity(), Tick{853});
        REQUIRE(head);
        REQUIRE(head->events.size() == 1);
        checkEvent(*kernel, head->events.front(), Tick{850}, Outcome::hit, "", std::nullopt,
                   std::nullopt);

        std::vector<rt::TickRecord> release{
            tapRecord(849, "channel.zero", rt::InputAction::release)};
        auto receipt = kernel->receiveCanonicalBatch(release);
        REQUIRE(receipt);
        REQUIRE(receipt->size() == 1);
        CHECK(receipt->front().accepted);
        CHECK(receipt->front().forwarded);
        CHECK(receipt->front().dispatchTick == Tick{851});
        auto late = advanceStep(*kernel, prepared->settlementCapacity(), Tick{854});
        REQUIRE(late);
        REQUIRE(late->events.size() == 2);
        checkEvent(*kernel, late->events.front(), Tick{851}, Outcome::miss, "break",
                   TimingDirection::early, -151);
        checkEvent(*kernel, late->events[1], Tick{851}, Outcome::miss, "", std::nullopt,
                   std::nullopt);
    }

    SECTION("GP-02 the short Hold settles Tail Miss with the observation error") {
        auto fixture = makeGp02Fixture(true);
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        REQUIRE(prepared->settlementCapacity() == 3);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{9, 1});
        REQUIRE(kernel);
        std::vector<rt::TickRecord> press{tapRecord(850)};
        REQUIRE(kernel->receiveCanonicalBatch(press));
        auto head = advanceStep(*kernel, prepared->settlementCapacity(), Tick{854});
        REQUIRE(head);
        REQUIRE(head->events.size() == 2);
        checkEvent(*kernel, head->events[0], Tick{850}, Outcome::hit, "", std::nullopt,
                   std::nullopt);
        checkEvent(*kernel, head->events[1], Tick{851}, Outcome::hit, "", std::nullopt,
                   std::nullopt);

        std::vector<rt::TickRecord> release{
            tapRecord(849, "channel.zero", rt::InputAction::release)};
        auto receipt = kernel->receiveCanonicalBatch(release);
        REQUIRE(receipt);
        REQUIRE(receipt->size() == 1);
        CHECK(receipt->front().forwarded);
        CHECK(receipt->front().dispatchTick == Tick{852});
        auto late = advanceStep(*kernel, prepared->settlementCapacity(), Tick{854});
        REQUIRE(late);
        REQUIRE(late->events.size() == 1);
        checkEvent(*kernel, late->events.front(), Tick{852}, Outcome::miss, "break",
                   TimingDirection::early, -151);
    }

    SECTION("GP-02 BodyEnd timer distinguishes earlier observation from exact release") {
        const auto product = makeGp02Fixture(false).compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        const auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{8, 3});
        REQUIRE(kernel);
        const auto capacity = prepared->settlementCapacity();
        REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(900)}));
        // At horizon 1002 timers have sealed through 999, but late routing uses 1002.
        const auto head = advanceStep(*kernel, capacity, Tick{1002});
        REQUIRE(head);
        REQUIRE(head->events.size() == 1);
        checkPhase(*kernel, head->events.front(), PhaseKind::head, "gp02.hold");
        CHECK(kernel->frontier() == Tick{1002});
        const auto checkRelease = [&](std::int64_t observation, bool interrupted,
                                      bool repeatHorizon) {
            const auto receipt = kernel->receiveCanonicalBatch(
                std::array{tapRecord(observation, "channel.zero", rt::InputAction::release)});
            REQUIRE(receipt);
            REQUIRE(receipt->size() == 1);
            CHECK(receipt->front().accepted);
            CHECK(receipt->front().forwarded == interrupted);
            CHECK(receipt->front().dispatchTick == Tick{1000});
            std::size_t processed = 0;
            if (repeatHorizon) {
                const auto repeated = advanceStep(*kernel, capacity, Tick{1002});
                REQUIRE(repeated);
                CHECK(repeated->events.empty());
                processed = repeated->summary.processedRecords;
            }
            const auto result = advanceStep(*kernel, capacity, Tick{1003});
            REQUIRE(result);
            REQUIRE(result->events.size() == 2);
            CHECK(result->summary.processedRecords + processed == 1);
            checkPhase(*kernel, result->events[0], PhaseKind::body, "gp02.hold");
            checkEvent(*kernel, result->events[0], Tick{1000},
                       interrupted ? Outcome::miss : Outcome::hit, "", std::nullopt, std::nullopt);
            checkPhase(*kernel, result->events[1], PhaseKind::tail, "gp02.hold");
            if (interrupted) {
                checkEvent(*kernel, result->events[1], Tick{1000}, Outcome::miss, "", std::nullopt,
                           std::nullopt);
            } else {
                checkEvent(*kernel, result->events[1], Tick{1000}, Outcome::hit, "release",
                           TimingDirection::exact, 0);
            }
            REQUIRE(kernel->receiveCanonicalBatch(
                std::array{tapRecord(1019, "channel.zero", rt::InputAction::release)}));
            const auto rest = advanceStep(*kernel, capacity, Tick{1043});
            REQUIRE(rest);
            CHECK(rest->events.empty());
            CHECK(kernel->replay().events.size() == 3);
            const auto repeat = advanceStep(*kernel, capacity, Tick{1043});
            REQUIRE(repeat);
            CHECK(repeat->events.empty());
            CHECK_FALSE(repeat->summary.normalized);
        };
        SECTION("earlier observation interrupts Body without a grade and closes Tail") {
            checkRelease(998, true, false);
        }
        SECTION("repeated horizon cannot change the forwarded BodyEnd settlement") {
            checkRelease(998, true, true);
        }
        SECTION("observation at BodyEnd completes Body and can hit Tail") {
            checkRelease(1000, false, false);
        }
    }

    SECTION(
        "GP-02 an active Hold keeps the acquiring channel across foreign release and recovery") {
        auto fixture = makeGp02Fixture(false);
        auto& bindings = fixture.sources.front().document.requirements.front().atomBindings;
        REQUIRE(bindings.size() == 2);
        REQUIRE(bindings.back().action == cuexis::judgement::InputAction::release);
        auto foreign = bindings.back();
        foreign.channelToken = "channel.one";
        bindings.push_back(std::move(foreign));
        const auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        const auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        const auto capacity = prepared->settlementCapacity();
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{8, 4});
        REQUIRE(kernel);
        const auto foreignRelease = tapRecord(950, "channel.one", rt::InputAction::release);
        REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(900), foreignRelease}));
        const auto head = advanceStep(*kernel, capacity, Tick{953});
        REQUIRE(head);
        REQUIRE(head->events.size() == 1);
        CHECK(head->summary.processedRecords == 2);
        checkPhase(*kernel, head->events.front(), PhaseKind::head, "gp02.hold");
        CHECK(kernel->replay().pending.empty());

        SECTION("only the owner release settles Body and Tail") {
            REQUIRE(kernel->receiveCanonicalBatch(
                std::array{tapRecord(953, "channel.zero", rt::InputAction::release)}));
            const auto released = advanceStep(*kernel, capacity, Tick{956});
            REQUIRE(released);
            REQUIRE(released->events.size() == 2);
            checkPhase(*kernel, released->events[0], PhaseKind::body, "gp02.hold");
            checkEvent(*kernel, released->events[0], Tick{953}, Outcome::miss, "break",
                       TimingDirection::early, -47);
            checkPhase(*kernel, released->events[1], PhaseKind::tail, "gp02.hold");
            checkEvent(*kernel, released->events[1], Tick{953}, Outcome::miss, "", std::nullopt,
                       std::nullopt);
        }
        SECTION("a pre-seal fault retains the archived owner release and last sealed prefix") {
            const auto ownerRelease = tapRecord(953, "channel.zero", rt::InputAction::release);
            REQUIRE(kernel->receiveCanonicalBatch(std::array{ownerRelease}));
            const auto before = kernel->replay();
            REQUIRE(before.frontier == Tick{953});
            REQUIRE(before.pending.size() == 1);
            CHECK(before.pending.front().record == ownerRelease);
            const auto saved = kernel->captureSnapshot();
            REQUIRE(saved);
            rt::detail::AdvanceTestAccess::inject(*kernel,
                                                  {rt::detail::AdvanceFaultPoint::beforeSeal});
            const auto failure = advanceStep(*kernel, capacity, Tick{956});
            REQUIRE(failure);
            CHECK(failure->summary.status == cuexis::judgement::AdvanceStatus::faulted);
            CHECK(failure->summary.fault.stage == cuexis::judgement::AdvanceFaultStage::kernel);
            CHECK(failure->summary.processedRecords == 0);
            CHECK(failure->events.empty());
            const auto after = kernel->replay();
            CHECK(after.frontier == before.frontier);
            CHECK(after.pending == before.pending);
            CHECK(after.records == before.records);
            CHECK(after.events == before.events);
            CHECK(after.acceptedThrough == before.acceptedThrough);
            CHECK(after.nextSequence == before.nextSequence);
            CHECK(after.factCursor == before.factCursor);
            CHECK(after.remainingPerUnit == before.remainingPerUnit);
            CHECK(after.settledPerUnit == before.settledPerUnit);
            REQUIRE_FALSE(kernel->captureSnapshot());

            auto recovered = (*saved)->cloneForRecovery();
            REQUIRE(recovered);
            const auto released = advanceStep(*recovered, capacity, Tick{956});
            REQUIRE(released);
            CHECK(released->summary.processedRecords == 1);
            REQUIRE(released->events.size() == 2);
            checkPhase(*recovered, released->events[0], PhaseKind::body, "gp02.hold");
            checkEvent(*recovered, released->events[0], Tick{953}, Outcome::miss, "break",
                       TimingDirection::early, -47);
            checkPhase(*recovered, released->events[1], PhaseKind::tail, "gp02.hold");
            CHECK(released->events[1].outcome == Outcome::miss);
            CHECK(recovered->replay().pending.empty());
        }
    }

    SECTION("GP-02 a Hold without Tail only settles its declared Head and Body") {
        auto spec = gp02Requirement(false);
        spec.phases.pop_back();
        spec.targets.pop_back();
        spec.windows.resize(2);
        spec.measuredPhases.pop_back();
        spec.gradeSelections.pop_back();
        RuntimeAuthorFixture fixture;
        fixture.mode = gp02Mode();
        fixture.gradeTables.push_back(gp02Table());
        fixture.addRequirement(std::move(spec));
        const auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        const auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        REQUIRE(prepared->settlementCapacity() == 2);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{8, 5});
        REQUIRE(kernel);
        REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(900)}));
        bool early = false;
        SECTION("natural completion") {}
        SECTION("early release") {
            early = true;
            REQUIRE(kernel->receiveCanonicalBatch(
                std::array{tapRecord(950, "channel.zero", rt::InputAction::release)}));
        }
        const auto result = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1043});
        REQUIRE(result);
        CHECK(result->summary.status == cuexis::judgement::AdvanceStatus::completed);
        REQUIRE(result->events.size() == 2);
        checkPhase(*kernel, result->events[0], PhaseKind::head, "gp02.hold");
        checkEvent(*kernel, result->events[0], Tick{900}, Outcome::hit, "", std::nullopt,
                   std::nullopt);
        checkPhase(*kernel, result->events[1], PhaseKind::body, "gp02.hold");
        if (early) {
            checkEvent(*kernel, result->events[1], Tick{950}, Outcome::miss, "break",
                       TimingDirection::early, -50);
        } else {
            checkEvent(*kernel, result->events[1], Tick{1000}, Outcome::hit, "", std::nullopt,
                       std::nullopt);
        }
        const auto again = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1044});
        REQUIRE(again);
        CHECK(again->events.empty());
        CHECK(kernel->replay().events.size() == 2);
    }

    SECTION("explicit contention rejects a Held or Terminal slot and admits a Free slot") {
        using namespace cuexis::judgement;
        auto fixture = makeGp02Fixture(false);
        auto contender = gp02Requirement(false);
        contender.name = "gp02.contender";
        contender.channel = "channel.one";
        contender.targets.front().second = 980;
        contender.bodyTicks->first = 980;
        contender.windows[0] = {PhaseDeclaration{PhaseKind::head, 0}, 920, 981};
        contender.windows[1].startTick = 980;
        fixture.addRequirement(std::move(contender));
        const auto exercise = [&](bool terminal) {
            addSharedResource(fixture, terminal, {-3, 0}, {-3, 1});
            const auto product = fixture.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            REQUIRE(product->resources.size() == 1);
            CHECK(product->resources.front().requirementIndices.size() == 2);
            CHECK(product->resources.front().terminalAfterTermination == terminal);
            CHECK(product->normalizedScore.basis.jMax == 20);
            CHECK(product->normalizedScore.basis.cMax == 21);
            const auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            const auto capacity = prepared->settlementCapacity();
            auto kernel = rt::AdvanceKernel::prepare(*prepared, RunKey{8, 6});
            REQUIRE(kernel);
            REQUIRE(kernel->receiveCanonicalBatch(
                std::array{tapRecord(900), tapRecord(940, "channel.one")}));
            const auto held = advanceStep(*kernel, capacity, Tick{943});
            REQUIRE(held);
            CHECK(held->summary.processedRecords == 2);
            REQUIRE(held->events.size() == 1);
            checkPhase(*kernel, held->events.front(), PhaseKind::head, "gp02.hold");
            CHECK(held->events.front().outcome == Outcome::hit);

            REQUIRE(kernel->receiveCanonicalBatch(
                std::array{tapRecord(950, "channel.zero", rt::InputAction::release),
                           tapRecord(970, "channel.one")}));
            const auto ended = advanceStep(*kernel, capacity, Tick{973});
            REQUIRE(ended);
            CHECK(ended->summary.processedRecords == 2);
            REQUIRE(ended->events.size() == (terminal ? 2 : 3));
            checkPhase(*kernel, ended->events[0], PhaseKind::body, "gp02.hold");
            CHECK(ended->events[0].outcome == Outcome::miss);
            checkPhase(*kernel, ended->events[1], PhaseKind::tail, "gp02.hold");
            CHECK(ended->events[1].outcome == Outcome::miss);
            if (!terminal) {
                checkPhase(*kernel, ended->events[2], PhaseKind::head, "gp02.contender");
                CHECK(ended->events[2].outcome == Outcome::hit);
                CHECK(ended->events[2].tick == Tick{970});
                return;
            }

            const auto waiting = advanceStep(*kernel, capacity, Tick{1042});
            REQUIRE(waiting);
            CHECK(waiting->events.empty());
            CHECK(waiting->summary.status == AdvanceStatus::ongoing);
            CHECK_FALSE(waiting->summary.normalized);
            const auto deadline = advanceStep(*kernel, capacity, Tick{1043});
            REQUIRE(deadline);
            CHECK(deadline->summary.status == AdvanceStatus::completed);
            REQUIRE(deadline->events.size() == 3);
            const std::array phases{PhaseKind::head, PhaseKind::body, PhaseKind::tail};
            for (std::size_t i = 0; i < phases.size(); ++i) {
                checkPhase(*kernel, deadline->events[i], phases[i], "gp02.contender");
                checkEvent(*kernel, deadline->events[i], Tick{1040}, Outcome::miss, "",
                           std::nullopt, std::nullopt);
            }
            REQUIRE(deadline->summary.normalized);
            const auto& total = *deadline->summary.normalized;
            CHECK(total.j == 3);
            CHECK(total.jMax == 20);
            CHECK(total.c == 1);
            CHECK(total.cMax == 21);
            CHECK(total.score == 14);
            const auto repeat = advanceStep(*kernel, capacity, Tick{1043});
            REQUIRE(repeat);
            CHECK(repeat->summary.status == AdvanceStatus::completed);
            CHECK(repeat->events.empty());
            CHECK_FALSE(repeat->summary.normalized);
            CHECK(kernel->replay().events.size() == 6);
        };
        SECTION("reusable resource") {
            exercise(false);
        }
        SECTION("terminal-after-termination resource") {
            exercise(true);
        }
    }

    SECTION("same-input explicit contention orders eligible Holds by priority then tieRank") {
        using Key = cuexis::judgement::ClaimPolicyDeclaration::CompetitionKey;
        auto fixture = makeGp02Fixture(false);
        auto contender = gp02Requirement(false);
        contender.name = "gp02.contender";
        fixture.addRequirement(std::move(contender));
        const auto exercise = [&](Key second, std::string_view winner) {
            addSharedResource(fixture, false, Key{-3, 10}, second);
            const auto product = fixture.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            REQUIRE(product->requirements.size() == 2);
            CHECK(product->requirements[0].identity.requirementLocalId == "gp02.contender");
            CHECK(product->requirements[1].identity.requirementLocalId == "gp02.hold");
            const auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{8, 7});
            REQUIRE(kernel);
            REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(900)}));
            const auto result = advanceStep(*kernel, prepared->settlementCapacity(), Tick{903});
            REQUIRE(result);
            CHECK(result->summary.processedRecords == 1);
            REQUIRE(result->events.size() == 1);
            checkPhase(*kernel, result->events.front(), PhaseKind::head, winner);
            checkEvent(*kernel, result->events.front(), Tick{900}, Outcome::hit, "", std::nullopt,
                       std::nullopt);
        };
        SECTION("smaller priority wins despite larger tieRank") {
            exercise(Key{-4, 11}, "gp02.contender");
        }
        SECTION("equal priority selects the smaller tieRank") {
            exercise(Key{-3, 9}, "gp02.contender");
        }
        SECTION("larger priority loses despite smaller tieRank") {
            exercise(Key{-2, 9}, "gp02.hold");
        }
        SECTION("equal priority allows the later canonical row with smaller tieRank to win") {
            exercise(Key{-3, 11}, "gp02.hold");
        }
    }

    SECTION("GP-04 200 and 1000 single-A units keep (400,20100) and (2000,500500)") {
        for (const std::size_t count : {std::size_t{200}, std::size_t{1000}}) {
            auto fixture = makeGp04SingletonFixture(count);
            auto product = fixture.compile();
            INFO(compileDiagnostic(product));
            REQUIRE(product);
            REQUIRE(product->normalizedScore.units.size() == count);
            REQUIRE(product->normalizedScore.basis.jMax == 2 * count);
            REQUIRE(product->normalizedScore.basis.cMax == count * (count + 1) / 2);
            auto prepared = prepareProduct(*product);
            REQUIRE(prepared);
            REQUIRE(prepared->settlementCapacity() == count);
            auto kernel = rt::AdvanceKernel::prepare(
                *prepared, cuexis::judgement::RunKey{10, static_cast<std::uint64_t>(count)});
            REQUIRE(kernel);
            std::vector<rt::TickRecord> batch;
            batch.reserve(count);
            for (std::size_t index = 0; index < count; ++index) {
                batch.push_back(tapRecord(1000, "channel." + std::to_string(index)));
            }
            auto receipt = kernel->receiveCanonicalBatch(batch);
            REQUIRE(receipt);
            REQUIRE(receipt->size() == count);
            REQUIRE(std::all_of(receipt->begin(), receipt->end(),
                                [](const auto& entry) { return entry.accepted; }));

            //  The 200-requirement run uses the Stop entry; the 1000-requirement run uses advance.
            std::optional<TraceStep> step;
            if (count == 200) {
                rt::StopCut cut;
                cut.run = kernel->run();
                cut.acceptedThrough = receipt->back().sequence;
                cut.cutoff = Tick{1050};
                auto stopped = stopCutStep(*kernel, prepared->settlementCapacity(), cut);
                REQUIRE(stopped);
                step = std::move(*stopped);
            } else {
                auto advanced = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050});
                REQUIRE(advanced);
                step = std::move(*advanced);
            }
            REQUIRE(step->events.size() == count);
            checkEvent(*kernel, step->events.front(), Tick{1000}, Outcome::hit, "A",
                       TimingDirection::exact, 0);
            checkEvent(*kernel, step->events.back(), Tick{1000}, Outcome::hit, "A",
                       TimingDirection::exact, 0);
            CHECK(step->summary.j == static_cast<std::int64_t>(2 * count));
            CHECK(step->summary.c == static_cast<std::int64_t>(count * (count + 1) / 2));
            CHECK(step->summary.jMax == 2 * count);
            CHECK(step->summary.cMax == count * (count + 1) / 2);
            CHECK(step->summary.mj == 900000U);
            CHECK(step->summary.mc == 100000U);
            CHECK(step->summary.score == 1000000U);
            CHECK(step->summary.combo == count);
            CHECK(step->summary.maxCombo == count);
            if (count == 200) {
                CHECK(step->summary.status == cuexis::judgement::AdvanceStatus::completed);
                CHECK(step->summary.normalized.has_value());
            }
        }
    }

    SECTION("GP-04 the explicit A/B unit and solo settle 662500 and B first settles 1000000") {
        auto fixture = makeGp04GroupFixture(false);
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->normalizedScore.units.size() == 2);
        REQUIRE(product->normalizedScore.units[0].phaseIndices == std::vector<std::uint32_t>{0, 1});
        REQUIRE(product->normalizedScore.units[1].phaseIndices == std::vector<std::uint32_t>{2});
        REQUIRE(product->normalizedScore.basis.jMax == 8);
        REQUIRE(product->normalizedScore.basis.cMax == 3);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        REQUIRE(prepared->settlementCapacity() == 3);

        const auto settle = [&prepared](const std::vector<std::size_t>& order, std::uint64_t epoch,
                                        bool stop) {
            auto kernel =
                rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{11, epoch});
            REQUIRE(kernel);
            std::vector<rt::TickRecord> batch;
            batch.reserve(order.size());
            for (const auto index : order) {
                batch.push_back(tapRecord(1000, "channel." + std::to_string(index)));
            }
            auto receipt = kernel->receiveCanonicalBatch(batch);
            REQUIRE(receipt);
            std::optional<TraceStep> step;
            if (stop) {
                rt::StopCut cut;
                cut.run = kernel->run();
                cut.acceptedThrough = receipt->back().sequence;
                cut.cutoff = Tick{1050};
                auto stopped = stopCutStep(*kernel, prepared->settlementCapacity(), cut);
                REQUIRE(stopped);
                step = std::move(*stopped);
            } else {
                auto advanced = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1050});
                REQUIRE(advanced);
                step = std::move(*advanced);
            }
            return std::pair<rt::AdvanceKernel, TraceStep>{std::move(*kernel), std::move(*step)};
        };

        auto aFirst = settle({0, 1, 2}, 1, true);
        REQUIRE(aFirst.second.events.size() == 3);
        CHECK(gradeName(aFirst.first, aFirst.second.events[0]) == "A");
        CHECK(gradeName(aFirst.first, aFirst.second.events[1]) == "B");
        CHECK(gradeName(aFirst.first, aFirst.second.events[2]) == "solo");
        CHECK(aFirst.second.summary.j == 5);
        CHECK(aFirst.second.summary.c == 3);
        CHECK(aFirst.second.summary.score == 662500U);
        CHECK(aFirst.second.summary.jMax == 8);
        CHECK(aFirst.second.summary.cMax == 3);
        CHECK(aFirst.second.summary.combo == 2);
        CHECK(aFirst.second.summary.maxCombo == 2);
        CHECK(aFirst.second.summary.status == cuexis::judgement::AdvanceStatus::completed);

        auto bFirst = settle({1, 0, 2}, 2, false);
        REQUIRE(bFirst.second.events.size() == 3);
        CHECK(bFirst.second.summary.j == 8);
        CHECK(bFirst.second.summary.c == 3);
        CHECK(bFirst.second.summary.score == 1000000U);
    }

    SECTION("GP-04 an A Miss does not reset early and B still scores the unit") {
        auto fixture = makeGp04GroupFixture(true);
        auto product = fixture.compile();
        INFO(compileDiagnostic(product));
        REQUIRE(product);
        REQUIRE(product->normalizedScore.basis.jMax == 8);
        auto prepared = prepareProduct(*product);
        REQUIRE(prepared);
        auto kernel = rt::AdvanceKernel::prepare(*prepared, cuexis::judgement::RunKey{12, 1});
        REQUIRE(kernel);

        //  W=3: the ordinary advance seals through horizon-3, so the 1050 Miss first becomes
        //  final at 1053 while its event tick stays the 1050 deadline.
        REQUIRE(kernel->receiveCanonicalBatch(std::array{tapRecord(900, "channel.2")}));
        auto before = advanceStep(*kernel, prepared->settlementCapacity(), Tick{903});
        REQUIRE(before);
        REQUIRE(before->events.size() == 1);
        CHECK(gradeName(*kernel, before->events.front()) == "solo");
        REQUIRE(before->summary.combo == 1);
        const auto beforeMiss = kernel->replay();
        auto missed = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1053});
        REQUIRE(missed);
        REQUIRE(missed->events.size() == 1);
        checkEvent(*kernel, missed->events.front(), Tick{1050}, Outcome::miss, "", std::nullopt,
                   std::nullopt);
        const auto afterMiss = kernel->replay();
        REQUIRE(beforeMiss.remainingPerUnit.size() == 2);
        REQUIRE(afterMiss.remainingPerUnit.size() == 2);
        CHECK(beforeMiss.remainingPerUnit[0] == 2);
        CHECK(afterMiss.remainingPerUnit[0] == 1);
        CHECK(afterMiss.remainingPerUnit[1] == beforeMiss.remainingPerUnit[1]);
        CHECK(afterMiss.settledPerUnit == beforeMiss.settledPerUnit);
        CHECK(missed->summary.j == before->summary.j);
        CHECK(missed->summary.c == before->summary.c);
        CHECK(missed->summary.combo == before->summary.combo);

        const std::array batch{tapRecord(1100, "channel.1")};
        REQUIRE(kernel->receiveCanonicalBatch(batch));
        auto later = advanceStep(*kernel, prepared->settlementCapacity(), Tick{1100});
        REQUIRE(later);
        REQUIRE(later->events.size() == 1);
        CHECK(gradeName(*kernel, later->events[0]) == "B");
        CHECK(later->summary.combo == 2);
        CHECK(later->summary.j == 8);
        CHECK(later->summary.c == 3);
        CHECK(later->summary.score == 1000000U);
    }
}
