#pragma once

#include <cstdint>
#include <optional>

namespace cuexis::runtime {

struct RuntimeFrame final {
    double chartTimeMs{};
    double simulationDeltaTimeMs{};
    std::uint64_t timeDiscontinuityId{};
    std::optional<std::int64_t> chartTick{};
};

enum class ReloadPolicy {
    KeepChartTime,
    RestartAtZero,
};

} // namespace cuexis::runtime
