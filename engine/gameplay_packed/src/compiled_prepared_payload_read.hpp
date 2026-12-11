#pragma once

#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>

namespace cuexis::gameplay_packed::detail {

// Shared Reader checks structure and allocation bounds before evaluating liveness.
[[nodiscard]] auto decodePreparedPayloadWithoutLiveness(std::span<const std::byte>,
                                                        const CompiledArtifactLimits&,
                                                        PreparedPayloadBounds)
    -> core::Result<PreparedPayloadRows>;

// Call only on bounded rows returned by decodePreparedPayloadWithoutLiveness.
[[nodiscard]] auto validatePreparedProgramLiveness(const PreparedPayloadRows&)
    -> core::Result<void>;

} // namespace cuexis::gameplay_packed::detail
