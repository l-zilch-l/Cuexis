#pragma once

#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>

namespace cuexis::gameplay_packed::detail {

// Shared Reader checks structure and allocation bounds before evaluating relations.
[[nodiscard]] auto decodePreparedPayloadStructure(std::span<const std::byte>,
                                                  const CompiledArtifactLimits&,
                                                  PreparedPayloadBounds)
    -> core::Result<PreparedPayloadRows>;

// Use the bounded rows and the same projected phase count as in the structure decode.
[[nodiscard]] auto validatePreparedPayloadRelations(const PreparedPayloadRows&,
                                                    std::size_t phaseCount) -> core::Result<void>;

} // namespace cuexis::gameplay_packed::detail
