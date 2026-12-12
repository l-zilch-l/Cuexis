#pragma once

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/json/reader.hpp>

#include <cstddef>

namespace cuexis::chart::detail {

struct AnimationSourceBudget final {
    std::size_t clips{};
    std::size_t tracks{};
    std::size_t segmentsAndSteps{};

    [[nodiscard]] auto consumeClips(std::size_t count, const ChartLimits& limits) -> bool;
    [[nodiscard]] auto consumeTypedClip(const AnimationClip& clip, const ChartLimits& limits)
        -> bool;
    [[nodiscard]] auto preflightClip(const json::Reader& clip, const ChartLimits& limits) -> bool;
};

} // namespace cuexis::chart::detail
