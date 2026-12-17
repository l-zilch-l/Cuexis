#pragma once

//  Beat-us compile side - canonical graph value collection.
//
//  Build-only helper of `cuexis_judgement_compile`. It merges the pre-merge source documents into
//  the canonical tables the row groups report:
//
//    * the declaration namespace is merged locally with the old `mergeNamespace` rules (stable ids,
//      unique names, resolved references, canonical required sets);
//    * Pattern/Measure definitions are matched against the named declarations in both directions
//      and then ordered by the old `patternLess`/`measureLess` keys, keeping unused definitions;
//    * resources, relations, solver profiles, fact bindings and judgement domains are ordered by
//      the old `canonicalCompare` keys; duplicate keys are rejected instead of deduplicated;
//    * source document ids and the three closure tables are canonical sets.
//
//  The tables are values, not a second graph model: the row writer consumes them, and the runtime
//  arrays stay the only execution input.

#include "compiled_gameplay_row_writer.hpp"

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace cuexis::judgement::compile_detail {

struct CanonicalClaimLink final {
    std::uint32_t requirement;
    std::uint32_t resource;
};

//  Author indices retain original diagnostic positions. The requirement and relation links are
//  parallel to their canonical tables; claim links are independently sorted by resource and E.
struct CanonicalGraphTables final {
    std::vector<RequirementRecord> requirements;
    std::vector<PatternDeclaration> patterns;
    std::vector<BeatMeasureDefinition> measures;
    std::vector<JudgementDomainRecord> domains;
    std::vector<MergedDeclaration> declarations;
    std::vector<ResourceRecord> resources;
    std::vector<RelationDeclaration> relations;
    std::vector<SolverProfileDeclaration> solverProfiles;
    std::vector<FactBindingRef> factBindings;
    std::vector<std::string> namedMeasureIds;
    std::vector<std::size_t> authoredIndices;
    std::vector<RequirementRowIndices> requirementLinks;
    std::vector<std::uint32_t> relationResources;
    std::vector<CanonicalClaimLink> claims;
    std::vector<std::string> sourceDocumentIds;
};

//  Builds and validates the canonical tables. Every check is decidable from the borrowed view; a
//  rejected view yields no table and no row.
[[nodiscard]] auto buildCanonicalGraphTables(const BeatGameplaySourceView& view)
    -> core::Result<CanonicalGraphTables>;

//  Emits all row groups. The runtime requirements were built in the same canonical order.
[[nodiscard]] auto buildCanonicalRows(const BeatGameplaySourceView& view,
                                      const CanonicalGraphTables& tables,
                                      std::span<const runtime::PreparedRequirement> prepared)
    -> core::Result<CanonicalGameplayRows>;

} // namespace cuexis::judgement::compile_detail
