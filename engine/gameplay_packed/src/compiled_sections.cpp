#include "compiled_sections.hpp"
namespace cuexis::gameplay_packed::detail {
auto encodeArtifactPayloads(const PresentationRows& presentation, const ResourceRows& resources,
                            const chart::CompiledChartTiming& timingMap,
                            std::span<const judgement::runtime::PreparedRequirement> requirements,
                            std::span<const judgement::CompiledBeatKeys> beatKeys,
                            const judgement::PreparedNormalizedScore& score,
                            const CompiledArtifactLimits& limits,
                            const judgement::runtime::PrepareGameplayLimits& prepareLimits)
    -> core::Result<std::vector<EncodedSection>> {
    if (requirements.size() != beatKeys.size())
        return core::unexpected(
            core::Error{"packed.requirements.invalid", "inconsistent JPR1 requirement count"});
    const auto bounds = timingMap.map.boundaries();
    const TimingPayloadRows timing{timingMap.chartOffsetUs,
                                   {bounds.tempos.begin(), bounds.tempos.end()},
                                   {bounds.stops.begin(), bounds.stops.end()},
                                   {bounds.anchors.begin(), bounds.anchors.end()}};
    PreparedPayloadRows prepared{score, {}};
    size_t phases = 0;
    for (size_t i = 0; i < requirements.size(); ++i) {
        const auto& r = requirements[i];
        if (!r.expandedPatternNodes || !r.executionProgram)
            return core::unexpected(
                core::Error{"packed.requirements.invalid", "missing compiled pattern"});
        PreparedPayloadRow item{
            beatKeys[i], r.deadline.value(), {}, *r.expandedPatternNodes, *r.executionProgram};
        for (const auto& m : r.measure)
            item.measureTables.push_back({m.phase, m.gradeTableIndex});
        phases += r.phases.size();
        prepared.requirements.push_back(std::move(item));
    }
    const PreparedPayloadBounds jbounds{prepared.requirements.size(), phases,
                                        prepareLimits.maxExpandedPatternNodes.isMeasured()
                                            ? *prepareLimits.maxExpandedPatternNodes.measuredValue()
                                            : UINT64_MAX,
                                        prepareLimits.maxAutomatonStates.isMeasured()
                                            ? *prepareLimits.maxAutomatonStates.measuredValue()
                                            : UINT64_MAX};
    std::vector<EncodedSection> sections;
    auto frame = [&](std::string_view tag, size_t records,
                     core::Result<std::vector<std::byte>> bytes) -> core::Result<void> {
        if (!bytes)
            return core::unexpected(std::move(bytes.error()));
        if (records > UINT32_MAX)
            return core::unexpected(
                core::Error{"capability.budget_insufficient", "section records overflow"});
        sections.push_back({tag, std::move(*bytes), static_cast<unsigned>(records)});
        return {};
    };
    if (auto result = frame("ANI1", presentation.animation.clips.size(),
                            encodeAnimationPayload(presentation.animation, limits));
        !result)
        return core::unexpected(result.error());
    if (auto result = frame("BHV1", presentation.behavior.definitions.size(),
                            encodeBehaviorPayload(presentation.behavior, limits));
        !result)
        return core::unexpected(result.error());
    if (auto result =
            frame("JPR1", requirements.size(), encodePreparedPayload(prepared, limits, jbounds));
        !result)
        return core::unexpected(result.error());
    if (auto result =
            frame("RES1", resources.assets.size(), encodeResourcePayload(resources, limits));
        !result)
        return core::unexpected(result.error());
    if (auto result = frame("SCN1", presentation.scene.entities.size(),
                            encodeScenePayload(presentation.scene, limits));
        !result)
        return core::unexpected(result.error());
    if (auto result = frame("TIM1", 1, encodeTimingPayload(timing, limits)); !result)
        return core::unexpected(result.error());
    return sections;
}
} // namespace cuexis::gameplay_packed::detail
