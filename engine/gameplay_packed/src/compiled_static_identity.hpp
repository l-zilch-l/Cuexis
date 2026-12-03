#pragma once
#include <cuexis/chart/canonical_semantic_chart.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>
#include <span>
namespace cuexis::gameplay_packed::compiled_detail {
struct StaticIdentityInput {
    std::vector<std::byte> staticGraph;
    std::string compilerProfile;
    std::vector<std::string> sourceDocumentIds;
};
auto staticIdentityInput(const chart::CanonicalSemanticChart&,
                         const judgement::CanonicalGameplayRows&,
                         std::span<const chart::CanonicalEntityIdentity>, chart::PackedChartLimits)
    -> core::Result<StaticIdentityInput>;
} // namespace cuexis::gameplay_packed::compiled_detail
