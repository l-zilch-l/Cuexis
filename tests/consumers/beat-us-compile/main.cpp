//  Independent source compile consumer.
//
//  This standalone project authors a non-empty typed gameplay input, calls the real
//  compileBeatGameplay entry, and checks the owned rows, runtime records, beat keys and exact score
//  basis. It intentionally has no Chart or compiled-artifact Reader dependency.

#include <cuexis/judgement/beat_us_compile.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>
#include <cuexis/judgement/gameplay_graph.hpp>
#include <cuexis/timing/timing_map.hpp>

#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

using namespace cuexis::judgement;

[[nodiscard]] auto makeRequirement(const RequiredActionRef& action, const DomainBindingRef& domain)
    -> RequirementRecord {
    RequirementRecord requirement{};
    requirement.stableId = StableDeclarationId{"consumer.doc", 0};
    requirement.identity = RequirementIdentity{
        "consumer.chart", "consumer.invocation", "consumer.module", "consumer.export", {},
        "tap.local"};
    requirement.judgementDomainId = "consumer.domain";
    requirement.phases = {PhaseDeclaration{PhaseKind::tap, 0}};
    requirement.requiresReleaseTailSemantics = false;
    requirement.pattern = PatternDeclaration{
        "", MatchPolicy::leftmostFirst, PatternNodeDeclaration{PatternPrimitive::instant, {}}, {}};
    requirement.measure.components.push_back(
        MeasureComponentDeclaration{PhaseKind::tap, "", {}, std::nullopt});
    requirement.localClosePolicyToken = "local.close.t4.v1";
    requirement.grace = {GraceResolutionPolicy::explicitDeclaration, "", false};

    requirement.requiredActions = {action};
    requirement.domainBinding = domain;
    requirement.solverProfileRef = "consumer.solver";
    return requirement;
}

} // namespace

int main() {
    const auto target = cuexis::timing::RationalBeat::create(2, 1);
    const auto end = cuexis::timing::RationalBeat::create(21, 10);
    const auto action = RequiredActionRef::fromToken("consumer.action");
    const auto domain = DomainBindingRef::fromToken("consumer.domain");
    if (!target || !end || !action || !domain) {
        std::cerr << "failed to construct typed fixture keys\n";
        return 1;
    }

    GameplaySource source{};
    source.form = SourceForm::memory;
    source.provenanceToken = "independent-beat-us-consumer";
    source.document.sourceDocumentId = "consumer.doc";
    source.document.chartVersion = 5;
    source.document.gameplayVersion = 3;
    source.document.judgementDomains.push_back(
        JudgementDomainRecord{"consumer.domain",
                              "consumer.xy",
                              {{"x", -5, 5}},
                              FrameResolution::staticDeclaration,
                              "",
                              {}});
    source.document.solverProfiles.push_back(
        SolverProfileDeclaration{"consumer.solver",
                                 "revision.one",
                                 "coordinator.policy.greedy_v1",
                                 {"first-eligible"},
                                 {"priority.asc", "tieRank.asc"},
                                 true,
                                 {}});
    source.document.requirements.push_back(makeRequirement(*action, *domain));

    BeatRequirementSource authored{};
    authored.identity = source.document.requirements.front().identity;
    authored.entityOrdinal = 0;
    authored.beats.end = *end;
    authored.beats.phaseTargets = {{PhaseKind::tap, *target}};
    authored.successWindows = {BeatWindow{PhaseDeclaration{PhaseKind::tap, 0}, -50.0, 50.0}};
    authored.gradeTables = {{PhaseKind::tap, "main"}};

    const std::vector<BeatGradeTable> gradeTables{BeatGradeTable{
        "main", -1.0, 1.0, {{"Good", -50.0, -1.0}, {"Great", -1.0, 1.0}, {"Good", 1.0, 50.0}}}};

    ScoreMode scoreMode{};
    scoreMode.id = "consumer.score";
    scoreMode.total = 100;
    scoreMode.mj = 90;
    scoreMode.mc = 10;
    scoreMode.onExhausted = ComboAction::reset;
    scoreMode.comboRewards = {ComboRewardSegment{1, 1, 1}};
    scoreMode.rules = {
        ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::string{"Good"}, true, 1,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::string{"Great"}, true, 2,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tap, Outcome::miss, std::nullopt, false, 0, ComboAction::keep}};

    const auto measured = [](std::int64_t value) {
        return MeasuredParameter<TickSpan>::measured(TickSpan{value});
    };
    LatePolicyParameters latePolicy{};
    latePolicy.finalizationWatermark = measured(0);
    latePolicy.maxQueueHop = measured(0);
    latePolicy.windowCloseThreshold = measured(0);
    latePolicy.windowOpenThreshold = measured(0);
    latePolicy.policy = LateEventPolicy::rejectLate;

    const DeclaredCapabilitySet capabilities;
    const FeatureClosure features;
    const ClosureContributions contributions;
    const BeatGameplaySourceView view{cuexis::timing::TimingSourceView{120.0, {}, {}},
                                      {&source, 1},
                                      {},
                                      {},
                                      {&authored, 1},
                                      1,
                                      gradeTables,
                                      {},
                                      scoreMode,
                                      latePolicy,
                                      capabilities,
                                      features,
                                      contributions,
                                      "gameplay.execution.beat-us.v1",
                                      "gameplay.normalization.beat-us.v1",
                                      "coordinator.policy.greedy_v1"};

    const std::array anchors{*target, *end};
    auto map = cuexis::timing::TimingMap::compile(view.timing, anchors);
    if (!map) {
        std::cerr << "timing map compile failed: " << map.error().code() << '\n';
        return 1;
    }

    const CompileCapabilityContext capabilityContext;
    const ContentProfileLimits contentLimits;
    const PatternCompileBudget patternBudget;
    const cuexis::judgement::runtime::PrepareGameplayLimits prepareLimits;
    const GameplayCompileContext context{capabilityContext, contentLimits, patternBudget,
                                         prepareLimits};
    auto product = compileBeatGameplay(view, *map, context);
    if (!product) {
        std::cerr << "typed gameplay compile failed: " << product.error().code() << '\n';
        for (const auto& entry : product.error().context()) {
            std::cerr << entry.key << "=" << entry.value << '\n';
        }
        return 1;
    }

    if (product->rows.gph0.empty() || product->rows.gpr0.size() != 1 ||
        product->rows.gpd0Patterns.size() != 1 || product->rows.gpd0Patterns.front().empty() ||
        product->rows.gpd0Measures.size() != 1 || product->rows.gpd0Measures.front().empty() ||
        product->rows.gpr0.front().empty() || product->beatKeys.size() != 1 ||
        product->requirements.size() != 1 || product->timers.size() != 4 ||
        product->normalizedScore.units.size() != 1 ||
        product->normalizedScore.units.front().phaseIndices != std::vector<std::uint32_t>{0} ||
        product->normalizedScore.basis.jMax != 2 || product->normalizedScore.basis.cMax != 1 ||
        product->requirements.front().phases != source.document.requirements.front().phases ||
        product->beatKeys.front().phaseTargets != authored.beats.phaseTargets ||
        product->beatKeys.front().end != *end ||
        product->requirements.front().identity != authored.identity ||
        product->requirements.front().timing.end.value() != 1'050'000 ||
        product->requirements.front().timing.phaseTargets.size() != 1 ||
        product->requirements.front().timing.phaseTargets.front().chartTick.value() != 1'000'000) {
        std::cerr << "typed gameplay product rows/counts/timing/score basis mismatch\n";
        return 2;
    }

    std::cout << "typed consumer passed: GPH0=nonempty GPR0=1 GPD0Patterns=1 GPD0Measures=1 "
                 "requirements=1 timers=4 phaseTargets=1 Jmax=2 Cmax=1 targetTick=1000000\n";
    return 0;
}
