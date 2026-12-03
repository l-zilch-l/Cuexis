#pragma once

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/json/reader.hpp>

namespace cuexis::chart::detail {

void readV5StaticRenderables(const json::Reader& root, const ChartLimits& limits,
                             core::Diagnostics& diagnostics, ChartV5SourceDocument& source);

} // namespace cuexis::chart::detail
