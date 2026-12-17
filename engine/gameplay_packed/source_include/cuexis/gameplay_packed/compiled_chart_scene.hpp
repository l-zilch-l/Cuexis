#pragma once

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>

namespace cuexis::gameplay_packed {
// Owning Chart contribution for compilePreparedArtifact. Entity ordinals are shared by
// scene flags, behavior bindings and all generated animation identities.
struct CompiledChartScene final {
    chart::ChartV5SourceDocument source;
    chart::CanonicalSemanticChart chart;
    PresentationRows presentation;
    std::vector<ResourceUseRow> resourceUses;
    std::vector<chart::ChartV5ImportedMaterial> importedMaterials;
};
struct CompiledChartSceneResult final {
    std::optional<CompiledChartScene> value;
    core::Diagnostics diagnostics;
};
[[nodiscard]] auto compileChartScene(std::string_view text,
                                     std::span<const chart::ProjectDocument> documents,
                                     const chart::ChartLimits& limits) -> CompiledChartSceneResult;
} // namespace cuexis::gameplay_packed
