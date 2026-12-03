#include "beat_us_internal.hpp"
#include "gameplay_capsule_operations_internal.hpp"
#include "packed_identity_internal.hpp"
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis_internal/sha256.hpp>

namespace cuexis::tools {
namespace {
using namespace gameplay_packed::capsule_detail;
[[noreturn]] void graphInvalid(std::string_view what) {
    fail("packed.requirements.invalid", what);
}
#include "compiled_global.inc"
#include "compiled_graph_input.inc"
using V = json::Value;
using O = V::Object;
using A = V::Array;
V number(auto n) {
    return V{static_cast<std::uint64_t>(n)};
}
V list(const auto& rows, auto project) {
    A values;
    for (const auto& row : rows)
        values.push_back(project(row));
    return V{std::move(values)};
}
V strings(const auto& rows) {
    return list(rows, [](const auto& s) { return V{s}; });
}
V caps(const auto& rows) {
    return list(rows, [](const auto& c) { return V{A{V{c.capabilityId}, V{c.revision}}}; });
}
std::string targetId(const chart::CanonicalEntityIdentity& id) {
    if (const auto* explicitId = std::get_if<chart::ExplicitEntityIdentity>(&id))
        return explicitId->objectId.value;
    const auto identity = checked(chart::packed::identity_detail::canonicalIdentityBytes(id));
    constexpr char domain[] = "cuexis.entity.execution-id.v5.candidate.1";
    const auto prefix = std::as_bytes(std::span{domain});
    std::vector<std::byte> preimage(prefix.begin(), prefix.end());
    preimage.insert(preimage.end(), identity.begin(), identity.end());
    return "v5g1:" + core::detail::sha256Hex(preimage);
}
V binding(const gameplay_packed::CompiledCapsule& c, const gameplay_packed::PreparedBindingRow& b) {
    const auto& id = c.owners.at(b.requirement).requirement;
    V source{O{{"chartEntryId", V{id.chartEntryId}},
               {"invocationId", V{id.invocationId}},
               {"moduleId", V{id.moduleId}},
               {"exportId", V{id.exportId}},
               {"requirementLocalId", V{id.requirementLocalId}},
               {"emissionPath", list(id.emissionPath, [](const auto& step) {
                    return V{
                        O{{"nodeId", V{step.nodeId}}, {"repeatIndex", number(step.repeatIndex)}}};
                })}}};
    return V{O{{"bindingId", V{b.id}},
               {"source", std::move(source)},
               {"phase", V{std::array{"tap", "head", "body", "tail"}.at(b.phase)}},
               {"outcome", V{std::array{"hit", "miss"}.at(b.outcome)}},
               {"timing", V{std::array{"any", "early", "exact", "late"}.at(b.timing)}},
               {"target", V{targetId(c.chart.entities.at(b.target).identity)}},
               {"visible", V{b.visible}},
               {"start", V{b.start}},
               {"end", b.end ? V{*b.end} : V{}},
               {"aggregation", V{std::array{"any", "all", "groupCommit"}.at(b.aggregation)}},
               {"groupMembers", strings(b.groupMembers)}}};
}
} // namespace
auto compiledDirectoryRow(const gameplay_packed::CompiledCapsule& c,
                          const gameplay_packed::CompiledArtifactLimits& limits, std::string path,
                          bool graph, std::span<const std::byte> bytes)
    -> core::Result<json::Value> {
    return boundary<V>([&] {
        Model model;
        model.candidateRevision = 3;
        GraphInput input{c.rows.gph0};
        compiledGlobal(input, model);
        const auto& g = model.graph;
        const auto* score = c.gameplay.records().normalizedScore;
        require(input.position == c.rows.gph0.size() && score && score->mode.id == g.rulesetRef,
                "rulesetBinding", "invalid compiled ruleset");
        const auto payload = checked(gameplay_packed::detail::encodeScorePayload(*score, limits));
        V cap{O{{"declared", caps(g.declaredCapabilities.capabilities)},
                {"derived", caps(g.derivedCapabilities.capabilities)},
                {"requiredFeatures",
                 list(g.derivedFeatures.features, [](const auto& f) { return V{f.featureId}; })}}};
        V res{O{{"gameplayResources",
                 list(g.resourceClosure.resources, [](const auto& r) { return V{r.resourceId}; })},
                {"chartResources",
                 list(c.resources.uses,
                      [](const auto& u) { return V{A{V{u.assetId}, number(u.use)}}; })},
                {"assets", list(c.resources.assets,
                                [](const auto& a) {
                                    return V{O{{"id", V{a.id}},
                                               {"type", number(a.type)},
                                               {"rootId", V{a.rootId}},
                                               {"logicalSource", V{a.logicalSource}},
                                               {"dependencies", strings(a.dependencies)},
                                               {"byteCount", number(a.byteCount)},
                                               {"sha256", V{core::detail::sha256Hex(a.sha256)}}}};
                                })},
                {"bindings",
                 list(c.resources.bindings, [&](const auto& b) { return binding(c, b); })}}};
        return V{
            O{{"format", V{"cuexis.gameplay-entry"}},
              {"version", number(2)},
              {"path", V{std::move(path)}},
              {"playback", V{true}},
              {"encoding", V{graph ? "graph.2" : "capsule.5"}},
              {"entryKind", V{graph ? "gameplay-graph" : "packed-chart"}},
              {"compilerProfile", V{g.sourceClosure.compilerProfileToken}},
              {"artifactIdentity", V{core::detail::sha256Hex(bytes)}},
              {"expandedEntityCount", number(c.chart.entities.size())},
              {"expandedRequirementCount", number(c.rows.gpr0.size())},
              {"compiledSemanticIdentity", V{core::detail::sha256Hex(c.compiledDigest)}},
              {"capabilityClosure", std::move(cap)},
              {"rulesetBinding", V{O{{"modeId", V{score->mode.id}},
                                     {"scoreDigest", V{core::detail::sha256Hex(payload)}}}}},
              {"resourcePresentationClosure", std::move(res)},
              {"sourceOf", V{O{{"kind", V{"not-packaged"}},
                               {"documentIds", strings(g.sourceClosure.sourceDocumentIds)}}}}}};
    });
}
} // namespace cuexis::tools
