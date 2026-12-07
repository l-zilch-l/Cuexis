#pragma once
#include <cuexis/gameplay_packed/chart_beat_gameplay.hpp>
#include <cuexis/gameplay_packed/compiled_chart_scene.hpp>

namespace cuexis::gameplay_packed {
struct CompiledChartGraph final {
    chart::CompiledChartTiming timing;
    judgement::BeatGameplayProduct gameplay;
    std::vector<RequirementOwner> owners; // Parallel to compiled GPR0, independent of author order.
};

// Owns the resolved matrix and the translated beat rows. All spans stay valid until compile
// returns.
struct BoundChartGraph final {
    chart::ChartTimingSource timing;
    std::vector<timing::RationalBeat> anchors;
    chart::GameplayAuthorSource author;
    std::vector<judgement::GameplaySource> sources;
    std::vector<ChartBeatRequirementPlacement> placements;
    std::uint32_t entityCount{};
    std::vector<RequirementOwner> owners;
    std::vector<judgement::PatternDeclaration> patterns;
    std::vector<judgement::BeatMeasureDefinition> measures;
    judgement::LatePolicyParameters late;
    judgement::DeclaredCapabilitySet capabilities;
    judgement::FeatureClosure features;
    std::string executionProfile{"gameplay.execution.beat-us.v1"};
    std::string normalizationProfileToken{"gameplay.normalization.beat-us.v1"};
    std::string coordinatorPolicyToken{"coordinator.policy.greedy_v1"};

    [[nodiscard]] auto compile(const judgement::GameplayCompileContext& limits,
                               const judgement::ClosureContributions& contributions =
                                   {}) && -> core::Result<CompiledChartGraph>;
};
[[nodiscard]] auto bindChartGraph(const CompiledChartScene& scene) -> core::Result<BoundChartGraph>;
} // namespace cuexis::gameplay_packed
