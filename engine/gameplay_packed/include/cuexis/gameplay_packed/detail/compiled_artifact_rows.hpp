#pragma once

// Build-only, non-installed intermediate rows shared by the Reader and Source. Both paths must
// converge on this exact type before finalization.

#include <cuexis/chart/compiled_chart_timing.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>

#include <optional>
#include <vector>

namespace cuexis::gameplay_packed::detail {

struct CompiledArtifactRows final {
    chart::CanonicalSemanticChart chart;
    PresentationRows presentation;
    chart::CompiledChartTiming timing;
    judgement::BeatGameplayProduct gameplay;
    std::vector<RequirementOwner> owners;
    ResourceRows resources;
};

[[nodiscard]] auto finalizeCompiledArtifact(CompiledArtifactRows&& rows,
                                            const CompiledDecodeContext& context,
                                            CompiledArtifactLimits limits,
                                            std::optional<Digest> carrierDigest = std::nullopt)
    -> core::Result<CompiledCapsule>;

} // namespace cuexis::gameplay_packed::detail
