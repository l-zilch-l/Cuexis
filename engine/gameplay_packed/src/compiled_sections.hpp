#pragma once
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
namespace cuexis::gameplay_packed::detail {
struct EncodedSection {
    std::string_view tag;
    std::vector<std::byte> bytes;
    unsigned records;
};
auto encodeArtifactPayloads(const PresentationRows& presentation, const ResourceRows& resources,
                            const chart::CompiledChartTiming& timingMap,
                            std::span<const judgement::runtime::PreparedRequirement> requirements,
                            std::span<const judgement::CompiledBeatKeys> beatKeys,
                            const judgement::PreparedNormalizedScore& score,
                            const CompiledArtifactLimits& limits,
                            const judgement::runtime::PrepareGameplayLimits& prepareLimits)
    -> core::Result<std::vector<EncodedSection>>;
} // namespace cuexis::gameplay_packed::detail
