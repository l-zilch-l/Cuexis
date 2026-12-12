#pragma once

#include <cuexis/gameplay_packed/compiled_capsule.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace cuexis::gameplay_packed {

[[nodiscard]] auto encodeCompiledCapsule(const CompiledCapsule& capsule,
                                         CompiledArtifactLimits limits)
    -> core::Result<std::vector<std::byte>>;

[[nodiscard]] auto encodeCompiledGraph(const CompiledCapsule& capsule,
                                       GraphWriterLimits graphLimits, CompiledArtifactLimits limits)
    -> core::Result<std::string>;

} // namespace cuexis::gameplay_packed
