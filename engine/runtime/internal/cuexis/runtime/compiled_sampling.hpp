#pragma once

// Build-only timing supplement for the owning compiled presentation path.
#include <cuexis/core/result.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace cuexis::runtime {
class PreparedRuntimeSession;
namespace detail {
struct CompiledBehaviorTiming final {
    // Definition order, then event-track order; each pair is the saved start/end tick.
    std::vector<std::vector<std::pair<std::int64_t, std::int64_t>>> eventTracks;
};
struct CompiledSamplingAccess final {
    // Inspect only the bound prepared program. An unbounded writer has no finite endpoint.
    [[nodiscard]] static auto presentationEndMs(const PreparedRuntimeSession&)
        -> core::Result<std::optional<double>>;
    [[nodiscard]] static auto bind(PreparedRuntimeSession&, std::span<const CompiledBehaviorTiming>)
        -> core::Result<void>;
};
} // namespace detail
} // namespace cuexis::runtime
