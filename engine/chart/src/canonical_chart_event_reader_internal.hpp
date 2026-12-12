#pragma once

#include <cuexis/chart/chart_document.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/json/reader.hpp>

#include <vector>

namespace cuexis::chart {

[[nodiscard]] auto parseEventBehaviors(const json::Reader& reader, const ChartLimits& limits,
                                       core::Diagnostics& diagnostics, bool useV5Syntax = false)
    -> std::vector<ChartBehavior>;

// Check group boundaries, exact event overlap and total budgets with the runtime compiler
// predicates.
void validateEventBehaviorSources(const std::vector<ChartBehavior>& behaviors,
                                  const ChartLimits& limits, core::Diagnostics& diagnostics);

} // namespace cuexis::chart
