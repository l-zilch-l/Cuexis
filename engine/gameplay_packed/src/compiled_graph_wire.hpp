#pragma once
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <map>
namespace cuexis::gameplay_packed::detail {
struct GraphWireRows {
    chart::CanonicalSemanticChart chart;
    judgement::CanonicalGameplayRows rows;
    std::map<std::string, std::vector<std::byte>> payloads;
    Digest carrier{};
};
auto readGraphWire(std::string_view text, GraphReaderLimits limits,
                   chart::PackedChartLimits physical) -> core::Result<GraphWireRows>;
} // namespace cuexis::gameplay_packed::detail
