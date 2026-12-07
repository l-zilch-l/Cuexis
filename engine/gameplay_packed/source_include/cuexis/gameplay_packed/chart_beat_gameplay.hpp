#pragma once

#include <cuexis/chart/chart_runtime.hpp>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/compiled_chart_timing.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace cuexis::gameplay_packed {

// One placement per typed requirement, in authored order. Indices refer to the already-expanded
// graph declarations and the canonical staticChart entity table supplied by the caller.
struct ChartBeatRequirementPlacement final {
    std::size_t sourceIndex;
    std::size_t requirementIndex;
    std::uint32_t entityOrdinal;
};

// Resolved graph context. The source binder provides full identities, definitions and owners.
// This adapter owns the timing/scoring projection from the typed Chart values.
struct ResolvedChartBeatGameplay final {
    std::vector<judgement::GameplaySource> sources;
    std::span<const ChartBeatRequirementPlacement> placements;
    std::uint32_t entityCount;
    std::span<const judgement::PatternDeclaration> patternDefinitions;
    std::span<const judgement::BeatMeasureDefinition> measureDefinitions;
    const judgement::LatePolicyParameters& latePolicy;
    const judgement::DeclaredCapabilitySet& declaredCapabilities;
    const judgement::FeatureClosure& declaredFeatures;
    const judgement::ClosureContributions& closureContributions;
    std::span<const timing::RationalBeat> additionalAnchors{};
    // Profile declarations are compile inputs, not post-hoc rewrites: the rows, prepared identity
    // and carrier digest are all produced from these exact tokens.
    std::string executionProfile{"gameplay.execution.beat-us.v1"};
    std::string normalizationProfileToken{"gameplay.normalization.beat-us.v1"};
    std::string coordinatorPolicyToken{"coordinator.policy.greedy_v1"};
};

struct ChartBeatGameplayProduct final {
    chart::CompiledChartTiming timing;
    judgement::BeatGameplayProduct gameplay;
    std::vector<chart::RuntimeBehavior> stepBehaviors{};
};

// Accepts T-11 typed source values. Expanded requirements must already be on absolute chart beats.
// The same compiled timing map is returned with the unterminated result for artifact assembly.
[[nodiscard]] auto compileChartBeatGameplay(const chart::ChartTimingSource& timing,
                                            const chart::GameplayAuthorSource& author,
                                            ResolvedChartBeatGameplay graph,
                                            const judgement::GameplayCompileContext& context)
    -> core::Result<ChartBeatGameplayProduct>;

[[nodiscard]] auto compileChartBeatGameplay(const chart::ChartV5SourceDocument& document,
                                            ResolvedChartBeatGameplay graph,
                                            const judgement::GameplayCompileContext& context)
    -> core::Result<ChartBeatGameplayProduct>;

} // namespace cuexis::gameplay_packed
