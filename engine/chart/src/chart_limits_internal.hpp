#pragma once

// Ordinary Chart budget resolution. The default ChartLimits values are the frozen format budgets;
// callers may tighten them, but cannot relax them. PackedChartLimits has a separate resolver.

#include <cuexis/chart/limits.hpp>

#include <algorithm>

namespace cuexis::chart::limits_detail {

[[nodiscard]] inline auto frozenLimits() noexcept -> ChartLimits {
    return ChartLimits{};
}

[[nodiscard]] inline auto effectiveLimits(const ChartLimits& requested) noexcept -> ChartLimits {
    const ChartLimits frozen = frozenLimits();
    auto result = requested;
    result.maxInputBytes = std::min(result.maxInputBytes, frozen.maxInputBytes);
    result.maxNestingDepth = std::min(result.maxNestingDepth, frozen.maxNestingDepth);
    result.maxStringBytes = std::min(result.maxStringBytes, frozen.maxStringBytes);
    result.maxMetadataMembers = std::min(result.maxMetadataMembers, frozen.maxMetadataMembers);
    result.maxTemplates = std::min(result.maxTemplates, frozen.maxTemplates);
    result.maxBehaviors = std::min(result.maxBehaviors, frozen.maxBehaviors);
    result.maxObjects = std::min(result.maxObjects, frozen.maxObjects);
    result.maxPatchesPerTemplate =
        std::min(result.maxPatchesPerTemplate, frozen.maxPatchesPerTemplate);
    result.maxTracksPerBehavior =
        std::min(result.maxTracksPerBehavior, frozen.maxTracksPerBehavior);
    result.maxKeysPerTrack = std::min(result.maxKeysPerTrack, frozen.maxKeysPerTrack);
    result.maxTotalBehaviorKeys =
        std::min(result.maxTotalBehaviorKeys, frozen.maxTotalBehaviorKeys);
    result.maxTempoEvents = std::min(result.maxTempoEvents, frozen.maxTempoEvents);
    result.maxStops = std::min(result.maxStops, frozen.maxStops);
    result.maxEventsPerBehavior =
        std::min(result.maxEventsPerBehavior, frozen.maxEventsPerBehavior);
    result.maxTotalBehaviorEvents =
        std::min(result.maxTotalBehaviorEvents, frozen.maxTotalBehaviorEvents);
    result.maxExtensions = std::min(result.maxExtensions, frozen.maxExtensions);
    result.maxDiagnostics = std::min(result.maxDiagnostics, frozen.maxDiagnostics);
    result.maxIdentifierBytes = std::min(result.maxIdentifierBytes, frozen.maxIdentifierBytes);
    result.maxChartParameters = std::min(result.maxChartParameters, frozen.maxChartParameters);
    result.maxAnimationImports = std::min(result.maxAnimationImports, frozen.maxAnimationImports);
    result.maxAnimationClips = std::min(result.maxAnimationClips, frozen.maxAnimationClips);
    result.maxAnimationTracksPerClip =
        std::min(result.maxAnimationTracksPerClip, frozen.maxAnimationTracksPerClip);
    result.maxAnimationSegmentsOrStepsPerTrack = std::min(
        result.maxAnimationSegmentsOrStepsPerTrack, frozen.maxAnimationSegmentsOrStepsPerTrack);
    result.maxTemplateBindingsPerAnimator =
        std::min(result.maxTemplateBindingsPerAnimator, frozen.maxTemplateBindingsPerAnimator);
    result.maxAnimationLayersPerAnimator =
        std::min(result.maxAnimationLayersPerAnimator, frozen.maxAnimationLayersPerAnimator);
    result.maxBlendGroupsPerLayer =
        std::min(result.maxBlendGroupsPerLayer, frozen.maxBlendGroupsPerLayer);
    result.maxClipInstancesPerBlendGroup =
        std::min(result.maxClipInstancesPerBlendGroup, frozen.maxClipInstancesPerBlendGroup);
    result.maxAnimationMaskEntries =
        std::min(result.maxAnimationMaskEntries, frozen.maxAnimationMaskEntries);
    result.maxAnimationTemplateNameBytes =
        std::min(result.maxAnimationTemplateNameBytes, frozen.maxAnimationTemplateNameBytes);
    result.maxAnimationTracks = std::min(result.maxAnimationTracks, frozen.maxAnimationTracks);
    result.maxAnimationSegmentsAndSteps =
        std::min(result.maxAnimationSegmentsAndSteps, frozen.maxAnimationSegmentsAndSteps);
    result.maxGeneratedAnimationRecords =
        std::min(result.maxGeneratedAnimationRecords, frozen.maxGeneratedAnimationRecords);
    result.maxAnimationTemplateBytes =
        std::min(result.maxAnimationTemplateBytes, frozen.maxAnimationTemplateBytes);
    result.maxCxtV2Modules = std::min(result.maxCxtV2Modules, frozen.maxCxtV2Modules);
    result.maxCxtV2Parameters = std::min(result.maxCxtV2Parameters, frozen.maxCxtV2Parameters);
    result.maxCxtV2SlotsPerPrototype =
        std::min(result.maxCxtV2SlotsPerPrototype, frozen.maxCxtV2SlotsPerPrototype);
    result.maxCxtV2Prototypes = std::min(result.maxCxtV2Prototypes, frozen.maxCxtV2Prototypes);
    result.maxCxtV2Patterns = std::min(result.maxCxtV2Patterns, frozen.maxCxtV2Patterns);
    result.maxCxtV2RepeatDepth = std::min(result.maxCxtV2RepeatDepth, frozen.maxCxtV2RepeatDepth);
    result.maxCxtV2Nodes = std::min(result.maxCxtV2Nodes, frozen.maxCxtV2Nodes);
    result.maxCxtV2ExpansionEntities =
        std::min(result.maxCxtV2ExpansionEntities, frozen.maxCxtV2ExpansionEntities);
    result.maxCxtV2ExpansionRequirements =
        std::min(result.maxCxtV2ExpansionRequirements, frozen.maxCxtV2ExpansionRequirements);
    result.maxBeatNumeratorMagnitude =
        std::min(result.maxBeatNumeratorMagnitude, frozen.maxBeatNumeratorMagnitude);
    result.maxBeatDenominator = std::min(result.maxBeatDenominator, frozen.maxBeatDenominator);
    return result;
}

} // namespace cuexis::chart::limits_detail
