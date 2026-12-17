using namespace capsule_detail;
[[noreturn]] void graphInvalid(std::string_view what) {
    fail("packed.requirements.invalid", what);
}
#include "compiled_global.inc"

#include "compiled_graph_input.inc"

template <class Values, class Read>
void readTable(const std::vector<judgement::GraphRow>& rows, Values& values, Read read) {
    values.reserve(rows.size());
    for (const auto& row : rows) {
        GraphInput in{row};
        read(in, values.emplace_back());
        require(in.position == row.size(), "graph.row", "trailing typed atoms");
    }
}
void projectRows(Model& m, const chart::CanonicalSemanticChart& chart,
                 const judgement::CanonicalGameplayRows& rows) {
    m.candidateRevision = 3; // Graph atoms carry explicit full projections.
    for (const auto& entity : chart.entities)
        m.entities.push_back(entity.identity);
    GraphInput global{rows.gph0};
    compiledGlobal(global, m);
    require(global.position == rows.gph0.size(), "GPH0", "trailing typed atoms");
    readTable(rows.gpr0, m.graph.requirements,
              [&](auto& in, auto& r) { requirementRow(in, r, m.indices.emplace_back(), m); });
    readTable(rows.gpd0Patterns, m.patterns, [](auto& a, auto& v) { patternRow(a, v); });
    readTable(rows.gpd0Measures, m.measures, [](auto& a, auto& v) { measureRow(a, v); });
    readTable(rows.gpd0JudgementDomains, m.graph.judgementDomains,
              [](auto& a, auto& v) { domainRow(a, v); });
    readTable(rows.gpd0MergedDeclarations, m.graph.mergedNamespace.declarations,
              [](auto& a, auto& v) { mergedRow(a, v); });
    readTable(rows.grc0Resources, m.graph.resources, [](auto& a, auto& v) { resourceRow(a, v); });
    readTable(rows.grc0Relations, m.graph.relations,
              [&](auto& a, auto& v) { relationRow(a, v, m); });
    readTable(rows.grc0SolverProfiles, m.graph.solverProfiles,
              [](auto& a, auto& v) { solverRow(a, v); });
    readTable(rows.grc0FactBindings, m.graph.factBindings,
              [](auto& a, auto& v) { bindingRow(a, v); });
    readTable(rows.grc0Claims, m.claims, [&](auto& a, auto& v) { claimRow(a, v, m); });
    for (size_t i = 0; i < m.graph.relations.size(); ++i) {
        const auto ix = m.deferredRelationResources.at(i);
        require(ix < m.graph.resources.size(), "GRC0.relations", "invalid resource index");
        m.graph.relations[i].resourceRef = m.graph.resources[ix].ref;
    }
    for (const auto& c : m.claims) {
        require(c.requirement < m.indices.size() && c.resource < m.graph.resources.size(),
                "GRC0.claims", "invalid claim index");
        if (c.deferredClaimKey)
            require(*c.deferredClaimKey == judgement::detail::structuralClaimKey(
                                               c.declaration.claimPolicy.claimKeyToken,
                                               m.graph.requirements[c.requirement].identity),
                    "GRC0.claims", "invalid claim projection");
    }
}
