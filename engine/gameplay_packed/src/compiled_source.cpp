#include <cuexis/gameplay_packed/compiled_chart_graph.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <map>
#include <set>
namespace cuexis::gameplay_packed {
namespace {
struct Reject {
    core::Error error;
};
auto invalid(std::string_view path, std::string_view msg) -> core::Error {
    return core::Error{"judgement.execution.relation_invalid", std::string{msg}}.withContext(
        "fieldPath", std::string{path});
}
void require(bool ok, std::string_view path, std::string_view msg) {
    if (!ok)
        throw Reject{invalid(path, msg)};
}
} // namespace
auto compilePreparedArtifact(std::string_view text, const CompiledSourceContext& ctx,
                             CompiledArtifactLimits limits) -> core::Result<CompiledCapsule> try {
    auto resolved = compileChartScene(text, ctx.documents, limits.chart);
    if (!resolved.value) {
        for (const auto& d : resolved.diagnostics.items())
            if (d.severity() == core::DiagnosticSeverity::Error)
                return core::unexpected(
                    core::Error{std::string(d.code()), std::string(d.message())}.withContext(
                        "fieldPath", std::string(d.fieldPath())));
        return core::unexpected(invalid("/", "invalid chart"));
    }
    auto& scene = *resolved.value;
    const auto& a = ctx.admission;
    auto bound = bindChartGraph(scene);
    if (!bound)
        return core::unexpected(std::move(bound.error()));
    auto game = std::move(*bound).compile(
        {a.capabilities, a.contentLimits, ctx.patternBudget, a.prepareLimits});
    if (!game)
        return core::unexpected(std::move(game.error()));
    ResourceRows resources;
    resources.uses = std::move(scene.resourceUses);
    std::set<std::string> needed;
    for (auto& use : resources.uses)
        needed.insert(use.assetId);
    for (auto& m : scene.importedMaterials)
        needed.insert(m.id.value);
    std::map<std::string, const CompiledAssetInput*> assets;
    for (auto& asset : ctx.assets)
        require(assets.emplace(asset.id, &asset).second, "/assets", "duplicate asset");
    std::set<std::string> visited, active;
    auto collect = [&](auto& self, const std::string& id, size_t depth) -> void {
        require(depth <= limits.resources.maxDependencyDepth && !active.contains(id), "/assets",
                "invalid dependency depth or cycle");
        if (visited.contains(id))
            return;
        require(assets.contains(id), "/assets", "missing asset " + id);
        active.insert(id);
        for (auto& dep : assets.at(id)->dependencies)
            self(self, dep, depth + 1);
        active.erase(id);
        visited.insert(id);
    };
    for (auto& id : needed)
        collect(collect, id, 0);
    for (auto& id : visited)
        resources.assets.push_back(*assets.at(id));
    auto result = detail::finalizeCompiledArtifact(
        {std::move(scene.chart), std::move(scene.presentation), std::move(game->timing),
         std::move(game->gameplay), std::move(game->owners), std::move(resources)},
        a, limits);
    if (result)
        result->sourceCapabilityRequirements = std::move(scene.source.capabilityRequirements);
    return result;
} catch (Reject& r) {
    return core::unexpected(std::move(r.error));
} catch (const std::exception& r) {
    return core::unexpected(invalid("/gameplay", r.what()));
}
} // namespace cuexis::gameplay_packed
