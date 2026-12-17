#include "packed_chart_tables_decoder_internal.hpp"
#include <cstring>
#include <set>
namespace cuexis::chart::packed::decoder_detail {
namespace {
auto classify5(std::string_view name, uint8_t flags, bool gameplay) -> core::Result<SectionRole> {
    for (auto tag : {"ANI1", "BHV1", "SCN1", "TIM1", "RES1", "JPR1"}) {
        if (name == tag && flags == 0)
            return SectionRole::semantic;
        if (name == tag)
            return core::unexpected(fail("packed.directory.flags", "expected semantic section"));
    }
    return classifySection(name, flags, gameplay);
}
#include "compiled_static_decoder.inc"
} // namespace
auto readStatic5(std::span<const std::byte> bytes, PackedChartLimits limits)
    -> core::Result<gameplay_detail::DecodedStatic> {
    auto checked = inspect5(bytes, limits, true);
    if (!checked)
        return core::unexpected(std::move(checked.error()));
    gameplay_detail::DecodedStatic base;
    Decoder decoder{bytes, true, &base};
    auto chart = run5(decoder);
    if (!chart)
        return core::unexpected(std::move(chart.error()));
    base.chart = std::move(*chart);
    return base;
}
} // namespace cuexis::chart::packed::decoder_detail
