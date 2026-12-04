#pragma once

// Build-only, non-installed intermediate rows shared by the Reader and Source. Both paths must
// converge on this exact type before finalization.

#include <cuexis/chart/compiled_chart_timing.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>
#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>

#include <optional>
#include <string>
#include <vector>

namespace cuexis::gameplay_packed::detail {

struct CompiledArtifactRows final {
    chart::CanonicalSemanticChart chart;
    PresentationRows presentation;
    chart::CompiledChartTiming timing;
    judgement::BeatGameplayProduct gameplay;
    std::vector<RequirementOwner> owners;
    ResourceRows resources;
    //  Owning backing for `PreparedBindingSource::bindingRefs`. One inner vector per GPR0 row, in
    //  the same order as `gameplay.requirements`; both are moved together with this struct so the
    //  borrowed spans stay valid until finalization returns.
    std::vector<std::vector<std::string>> bindingRefStorage;
    //  Source-side binding demand parallel to GPR0. Reader reconstructs it from the decoded GPR0
    //  rows; Source takes it from the author requirements. Empty is only the legal no-binding
    //  state when every requirement declares no fact bindings.
    std::vector<PreparedBindingSource> bindingSources;
    //  GRC0 FactBinding IDs in canonical order. The union of `bindingSources[].bindingRefs` must
    //  equal this set; the finalizer checks that caller-side obligation.
    std::vector<std::string> factBindingIds;
};

[[nodiscard]] auto finalizeCompiledArtifact(CompiledArtifactRows&& rows,
                                            const CompiledDecodeContext& context,
                                            CompiledArtifactLimits limits,
                                            std::optional<Digest> carrierDigest = std::nullopt)
    -> core::Result<CompiledCapsule>;

} // namespace cuexis::gameplay_packed::detail
