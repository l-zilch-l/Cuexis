#pragma once

#include <cuexis/gameplay_packed/compiled_capsule.hpp>

namespace cuexis::gameplay_packed::detail {

struct TimingPayloadRows final {
    std::int64_t offsetUs{};
    std::vector<timing::TempoBoundary> tempos;
    std::vector<timing::StopBoundary> stops;
    std::vector<timing::AnchoredBeat> anchors;
};

struct PreparedMeasureIndex final {
    judgement::PhaseKind phase{};
    std::optional<std::uint32_t> gradeTable;
};

struct PreparedPayloadRow final {
    judgement::CompiledBeatKeys beats;
    std::int64_t deadline{};
    std::vector<PreparedMeasureIndex> measureTables;
    std::uint64_t expandedPatternNodes{};
    judgement::runtime::PatternExecutionProgram program{};
};

struct PreparedPayloadRows final {
    judgement::PreparedNormalizedScore score{};
    std::vector<PreparedPayloadRow> requirements;
};

// Same visitor as the beginning of JPR1, without the requirement frame.
[[nodiscard]] auto encodeScorePayload(const judgement::PreparedNormalizedScore&,
                                      const CompiledArtifactLimits&)
    -> core::Result<std::vector<std::byte>>;

// Expanded phase count comes from the already decoded canonical GPR0 table. It is not a wire value.
struct PreparedPayloadBounds final {
    std::size_t requirements{};
    std::size_t phases{};
    std::uint64_t expandedNodes{};
    std::uint64_t states{};
};

[[nodiscard]] auto encodePreparedPayload(const PreparedPayloadRows&, const CompiledArtifactLimits&,
                                         PreparedPayloadBounds)
    -> core::Result<std::vector<std::byte>>;
[[nodiscard]] auto decodePreparedPayload(std::span<const std::byte>, const CompiledArtifactLimits&,
                                         PreparedPayloadBounds)
    -> core::Result<PreparedPayloadRows>;

#define CUEXIS_PAYLOAD_ENTRY(Name, Type)                                                           \
    [[nodiscard]] auto encode##Name(const Type&, const CompiledArtifactLimits&)                    \
        -> core::Result<std::vector<std::byte>>;                                                   \
    [[nodiscard]] auto decode##Name(std::span<const std::byte>, const CompiledArtifactLimits&)     \
        -> core::Result<Type>;
CUEXIS_PAYLOAD_ENTRY(ScenePayload, SceneRows)
CUEXIS_PAYLOAD_ENTRY(BehaviorPayload, BehaviorRows)
CUEXIS_PAYLOAD_ENTRY(AnimationPayload, AnimationRows)
CUEXIS_PAYLOAD_ENTRY(TimingPayload, TimingPayloadRows)
CUEXIS_PAYLOAD_ENTRY(ResourcePayload, ResourceRows)
#undef CUEXIS_PAYLOAD_ENTRY

} // namespace cuexis::gameplay_packed::detail
