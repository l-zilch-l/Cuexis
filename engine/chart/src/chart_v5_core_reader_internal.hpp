#pragma once
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/json/value.hpp>
namespace cuexis::chart {
void readCoreInvocations(const json::Value& root, ChartV5SourceDocument& source,
                         const ChartLimits& limits, core::Diagnostics& diagnostics);
[[nodiscard]] auto readCoreGameplayPayload(const json::Value&, const json::Value&,
                                           core::Diagnostics&)
    -> std::optional<GameplayAuthorSource>;
[[nodiscard]] auto resolveCoreScene(ChartV5SourceDocument&, std::span<const ProjectDocument>,
                                    const ChartLimits&, core::Diagnostics&)
    -> std::vector<CanonicalEntity>;
} // namespace cuexis::chart
