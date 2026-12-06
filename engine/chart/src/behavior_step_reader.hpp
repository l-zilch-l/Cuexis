#pragma once

#include <cuexis/chart/chart_document.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/json/reader.hpp>

namespace cuexis::chart {

[[nodiscard]] auto readBehaviorStep(const json::Reader& reader, const ChartLimits& limits,
                                    core::Diagnostics& diagnostics)
    -> std::optional<BehaviorStepEvent>;

} // namespace cuexis::chart
