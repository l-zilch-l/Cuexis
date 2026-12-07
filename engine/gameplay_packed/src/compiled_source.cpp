#include <cuexis/chart/execution_identity.hpp>
#include <cuexis/gameplay_packed/compiled_chart_graph.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <cuexis/judgement/phase_types.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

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

//  Stable textual key of the six-field RequirementIdentity. The fields are identifier tokens, so
//  unit separators cannot collide with a real field value.
auto requirementKey(std::span<const std::string> fields,
                    std::span<const std::pair<std::string, std::uint64_t>> emissionPath)
    -> std::string {
    std::string key;
    for (const auto& field : fields) {
        key += field;
        key.push_back('\x1f');
    }
    for (const auto& step : emissionPath) {
        key += step.first;
        key.push_back('\x1e');
        key += std::to_string(step.second);
        key.push_back('\x1f');
    }
    return key;
}

auto ownerKey(const judgement::RequirementIdentity& identity) -> std::string {
    std::vector<std::string> values;
    values.reserve(5);
    for (const auto* field : {&identity.chartEntryId, &identity.invocationId, &identity.moduleId,
                              &identity.exportId, &identity.requirementLocalId}) {
        values.push_back(*field);
    }
    std::vector<std::pair<std::string, std::uint64_t>> path;
    path.reserve(identity.emissionPath.size());
    for (const auto& step : identity.emissionPath) {
        path.emplace_back(step.nodeId, step.repeatIndex);
    }
    return requirementKey(values, path);
}

auto sourceKey(const chart::RequirementIdentitySource& identity) -> std::string {
    std::vector<std::string> values{identity.chartEntryId, identity.invocationId, identity.moduleId,
                                    identity.exportId, identity.requirementLocalId};
    std::vector<std::pair<std::string, std::uint64_t>> path;
    path.reserve(identity.emissionPath.size());
    for (const auto& step : identity.emissionPath) {
        path.emplace_back(step.nodeId, step.repeatIndex);
    }
    return requirementKey(values, path);
}

auto bindingSourceKey(const chart::BindingSourceIdentitySource& identity) -> std::string {
    std::vector<std::string> values{identity.chartEntryId, identity.invocationId, identity.moduleId,
                                    identity.exportId, identity.requirementLocalId};
    std::vector<std::pair<std::string, std::uint64_t>> path;
    path.reserve(identity.emissionPath.size());
    for (const auto& step : identity.emissionPath) {
        path.emplace_back(step.nodeId, step.repeatIndex);
    }
    return requirementKey(values, path);
}

auto phaseIndex(chart::BeatPhaseKind phase) -> std::uint8_t {
    switch (phase) {
    case chart::BeatPhaseKind::tap:
        return 0;
    case chart::BeatPhaseKind::head:
        return 1;
    case chart::BeatPhaseKind::body:
        return 2;
    case chart::BeatPhaseKind::tail:
        return 3;
    }
    return 0;
}

auto outcomeIndex(chart::BindingOutcomeKind outcome) -> std::uint8_t {
    return outcome == chart::BindingOutcomeKind::hit ? 0 : 1;
}

auto timingIndex(chart::BindingTimingClass timing) -> std::uint8_t {
    switch (timing) {
    case chart::BindingTimingClass::any:
        return 0;
    case chart::BindingTimingClass::early:
        return 1;
    case chart::BindingTimingClass::exact:
        return 2;
    case chart::BindingTimingClass::late:
        return 3;
    }
    return 0;
}

auto aggregationIndex(chart::BindingAggregationKind aggregation) -> std::uint8_t {
    switch (aggregation) {
    case chart::BindingAggregationKind::any:
        return 0;
    case chart::BindingAggregationKind::all:
        return 1;
    case chart::BindingAggregationKind::groupCommit:
        return 2;
    }
    return 0;
}

struct RequirementMeta final {
    const chart::BeatRequirementSource* source{};
    std::string key;
};

//  Rows plus the L221 source-side demand tables: per-GPR0 phase masks, graded masks and binding
//  refs, with owning backing storage for the borrowed spans.
struct LoweredSourceBindings final {
    std::vector<PreparedBindingRow> rows;
    std::vector<std::vector<std::string>> bindingRefStorage;
    std::vector<PreparedBindingSource> sources;
    std::vector<std::string> factBindingIds;
};

//  Source bindings live only in the Chart-level common. Core module payloads must not declare
//  them (contract: presentationBindings only under Chart common).
auto lowerSourceBindings(const CompiledChartScene& scene, const CompiledChartGraph& graph)
    -> core::Result<LoweredSourceBindings> try {
    const auto& common = scene.source.gameplay.common;
    for (const auto& module : scene.source.coreGameplay) {
        require(module.gameplay.common.presentationBindings.empty(),
                "/gameplay/common/presentationBindings",
                "Core module gameplay payload cannot declare presentation bindings");
    }

    std::map<std::string, RequirementMeta> requirements;
    const auto addRequirements = [&](const chart::GameplayAuthorSource& author) {
        for (const auto& requirement : author.requirements) {
            const auto key = sourceKey(requirement.identity);
            require(requirements.emplace(key, RequirementMeta{&requirement, key}).second,
                    "/gameplay/requirements",
                    "duplicate source requirement identity while lowering bindings");
        }
    };
    addRequirements(scene.source.gameplay);
    for (const auto& module : scene.source.coreGameplay) {
        addRequirements(module.gameplay);
    }

    // The requirement-to-table demand union must equal the GRC0 FactBinding IDs.
    std::set<std::string> declared(common.factBindings.begin(), common.factBindings.end());
    std::set<std::string> demanded;
    for (const auto& [key, meta] : requirements) {
        static_cast<void>(key);
        for (const auto& ref : meta.source->factBindingRefs) {
            demanded.insert(ref);
        }
    }
    require(demanded == declared, "/gameplay/common/factBindings",
            "requirement factBindingRefs union differs from the declared FactBinding IDs");

    // Target -> EIx. The execution id helper is the same one runtime metadata and CXT metadata
    // use, so explicit object ids and v5g1: generated projections both resolve here.
    std::map<std::string, std::uint32_t> targetByExecutionId;
    for (std::uint32_t index = 0; index < scene.chart.entities.size(); ++index) {
        const auto executionId = chart::candidateExecutionId(scene.chart.entities[index].identity);
        if (executionId.empty()) {
            continue;
        }
        require(targetByExecutionId.emplace(executionId, index).second, "/objects",
                "duplicate scene execution identity while lowering bindings");
    }

    std::vector<PreparedBindingRow> rows;
    rows.reserve(common.presentationBindings.size());
    for (const auto& binding : common.presentationBindings) {
        const std::string path = binding.fieldPath;
        const auto key = bindingSourceKey(binding.source);
        std::optional<std::uint32_t> requirementOrdinal;
        for (std::uint32_t index = 0; index < graph.owners.size(); ++index) {
            if (ownerKey(graph.owners[index].requirement) != key) {
                continue;
            }
            require(!requirementOrdinal.has_value(), path + "/source",
                    "binding source identity matches more than one requirement");
            requirementOrdinal = index;
        }
        require(requirementOrdinal.has_value(), path + "/source",
                "binding source identity does not match a compiled GPR0 requirement");
        const auto requirement = requirements.find(key);
        require(requirement != requirements.end(), path + "/source",
                "binding source identity has no source requirement row");
        const auto& meta = *requirement->second.source;

        const auto phase = phaseIndex(binding.phase);
        const bool phaseDeclared =
            std::ranges::any_of(meta.phases, [&](const chart::BeatPhaseSource& declared) {
                return declared.kind == binding.phase;
            });
        require(phaseDeclared, path + "/phase", "binding phase is not declared by its requirement");
        if (binding.timing != chart::BindingTimingClass::any) {
            const bool graded = std::ranges::any_of(meta.gradeTables,
                                                    [&](const chart::GradeSelectionSource& table) {
                                                        return table.phase == binding.phase;
                                                    });
            require(graded, path + "/timing",
                    "non-Any binding timing requires a graded phase on its requirement");
        }
        require(std::ranges::find(meta.factBindingRefs, binding.bindingId) !=
                    meta.factBindingRefs.end(),
                path + "/bindingId",
                "binding id is not referenced by its requirement factBindingRefs");
        if (binding.end.has_value()) {
            require(binding.start < *binding.end, path + "/end",
                    "binding end must be strictly after start");
        }
        auto groupMembers = binding.groupMembers;
        std::ranges::sort(groupMembers);
        groupMembers.erase(std::unique(groupMembers.begin(), groupMembers.end()),
                           groupMembers.end());
        if (binding.aggregation == chart::BindingAggregationKind::any) {
            if (!groupMembers.empty()) {
                require(std::ranges::find(groupMembers, binding.bindingId) != groupMembers.end(),
                        path + "/groupMembers",
                        "binding group members must contain the binding itself");
            }
        } else {
            require(!groupMembers.empty(), path + "/groupMembers",
                    "non-Any aggregation requires a non-empty group");
            require(std::ranges::find(groupMembers, binding.bindingId) != groupMembers.end(),
                    path + "/groupMembers",
                    "binding group members must contain the binding itself");
        }
        const auto target = targetByExecutionId.find(binding.target);
        require(target != targetByExecutionId.end(), path + "/target",
                "binding target does not resolve to a scene entity execution identity");
        PreparedBindingRow row;
        row.id = binding.bindingId;
        row.requirement = *requirementOrdinal;
        row.phase = phase;
        row.outcome = outcomeIndex(binding.outcome);
        row.timing = timingIndex(binding.timing);
        row.target = target->second;
        row.visible = binding.visible;
        row.start = binding.start;
        row.end = binding.end;
        row.aggregation = aggregationIndex(binding.aggregation);
        row.groupMembers = std::move(groupMembers);
        rows.push_back(std::move(row));
    }

    // Contract row order: id first, then the remaining wire tuple. Alias rows share the id and
    // stay adjacent; the full ordering keeps the compile deterministic.
    std::ranges::sort(rows, [](const PreparedBindingRow& left, const PreparedBindingRow& right) {
        return std::tie(left.id, left.requirement, left.phase, left.outcome, left.timing,
                        left.target, left.visible, left.start, left.end, left.aggregation,
                        left.groupMembers) < std::tie(right.id, right.requirement, right.phase,
                                                      right.outcome, right.timing, right.target,
                                                      right.visible, right.start, right.end,
                                                      right.aggregation, right.groupMembers);
    });
    // Group form: every referenced member must exist, share the aggregation and point back.
    std::map<std::string, const PreparedBindingRow*> byId;
    for (const auto& row : rows) {
        byId.emplace(row.id, &row);
    }
    for (const auto& row : rows) {
        for (const auto& member : row.groupMembers) {
            const auto found = byId.find(member);
            require(found != byId.end(), "/RES1/bindings", "binding group member is dangling");
            require(found->second->aggregation == row.aggregation, "/RES1/bindings",
                    "binding group members disagree on aggregation");
            require(std::ranges::find(found->second->groupMembers, row.id) !=
                        found->second->groupMembers.end(),
                    "/RES1/bindings", "binding group member does not point back");
        }
    }
    LoweredSourceBindings result;
    result.rows = std::move(rows);
    result.factBindingIds = common.factBindings;
    //  Authors may list the IDs in any order; GRC0 is canonical, so the finalizer's internal table
    //  must be sorted. Duplicates stay and are rejected by the finalizer's uniqueness check.
    std::ranges::sort(result.factBindingIds);
    result.bindingRefStorage.resize(graph.owners.size());
    result.sources.resize(graph.owners.size());
    for (std::size_t index = 0; index < graph.owners.size(); ++index) {
        const auto meta = requirements.find(ownerKey(graph.owners[index].requirement));
        require(meta != requirements.end(), "/gameplay/requirements",
                "compiled GPR0 row has no source requirement metadata");
        const auto& source = *meta->second.source;
        auto& storage = result.bindingRefStorage[index];
        storage = source.factBindingRefs;
        std::uint8_t phaseMask = 0;
        std::uint8_t gradedMask = 0;
        for (const auto& phase : source.phases) {
            phaseMask = static_cast<std::uint8_t>(phaseMask | (1U << phaseIndex(phase.kind)));
        }
        for (const auto& table : source.gradeTables) {
            gradedMask = static_cast<std::uint8_t>(gradedMask | (1U << phaseIndex(table.phase)));
        }
        result.sources[index] = PreparedBindingSource{phaseMask, gradedMask, storage};
    }
    return result;
} catch (Reject& rejection) {
    return core::unexpected(std::move(rejection.error));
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
    // Profiles are compile inputs. Take the admitted identity declarations before any row is
    // written so the GPH0 profile, prepared identity and compiled digest all describe the same
    // execution profile.
    if (const auto& executionProfile = a.identities.engine.executionProfileToken)
        bound->executionProfile = *executionProfile;
    if (!a.identities.session.normalizationProfileToken.empty())
        bound->normalizationProfileToken = a.identities.session.normalizationProfileToken;
    auto game = std::move(*bound).compile(
        {a.capabilities, a.contentLimits, ctx.patternBudget, a.prepareLimits});
    if (!game)
        return core::unexpected(std::move(game.error()));
    auto sourceBindings = lowerSourceBindings(scene, *game);
    if (!sourceBindings)
        return core::unexpected(std::move(sourceBindings.error()));
    ResourceRows resources;
    resources.bindings = std::move(sourceBindings->rows);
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
    detail::CompiledArtifactRows artifactRows{
        std::move(scene.chart),    std::move(scene.presentation), std::move(game->timing),
        std::move(game->gameplay), std::move(game->owners),       std::move(resources)};
    artifactRows.bindingRefStorage = std::move(sourceBindings->bindingRefStorage);
    artifactRows.bindingSources = std::move(sourceBindings->sources);
    artifactRows.factBindingIds = std::move(sourceBindings->factBindingIds);
    auto result = detail::finalizeCompiledArtifact(std::move(artifactRows), a, limits);
    if (result)
        result->sourceCapabilityRequirements = std::move(scene.source.capabilityRequirements);
    return result;
} catch (Reject& r) {
    return core::unexpected(std::move(r.error));
} catch (const std::exception& r) {
    return core::unexpected(invalid("/gameplay", r.what()));
}
} // namespace cuexis::gameplay_packed
