#pragma once

#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>
#include <cuexis/judgement/gameplay_assembler_compiled.hpp>

#include <span>
#include <string_view>

namespace cuexis::gameplay_packed {

struct CompiledSourceContext final {
    const CompiledDecodeContext& admission;
    std::span<const chart::ProjectDocument> documents;
    std::span<const CompiledAssetInput> assets;
    judgement::PatternCompileBudget patternBudget;
};

[[nodiscard]] auto compilePreparedArtifact(std::string_view chartJson,
                                           const CompiledSourceContext& context,
                                           CompiledArtifactLimits limits)
    -> core::Result<CompiledCapsule>;

} // namespace cuexis::gameplay_packed
