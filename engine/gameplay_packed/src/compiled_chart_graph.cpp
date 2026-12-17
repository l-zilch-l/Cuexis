#include "author_graph_lowering_internal.hpp"
#include "compiled_anchor_beats.hpp"
#include <cuexis/gameplay_packed/compiled_chart_graph.hpp>
#include <cuexis/judgement/gameplay_assembler.hpp>
#include <limits>
#include <tuple>

namespace cuexis::gameplay_packed {
namespace {
namespace g = gameplay_graph_detail;
namespace j = judgement;
namespace dto = json::gameplay;
void verify(bool ok, std::string_view reason, std::string_view field) {
    if (!ok)
        throw g::Reject{core::Error{"judgement.execution.relation_invalid", std::string{reason}}
                            .withContext("category", "invalid_relation")
                            .withContext("reason", std::string{reason})
                            .withContext("fieldPath", std::string{field})};
}
using EntityKey =
    std::tuple<std::string, std::string, std::string, std::vector<j::EmissionPathStep>>;
auto entityKey(const chart::CanonicalEntityIdentity& id, const chart::ChartId& chartId)
    -> EntityKey {
    if (const auto* e = std::get_if<chart::ExplicitEntityIdentity>(&id))
        return {e->objectId.value, "__chart__", "__object__", {{"__direct__", 0}}};
    const auto& e = std::get<chart::GeneratedEntityIdentity>(id);
    verify(e.chartId == chartId && e.moduleId != "__chart__", "binding_conflict", "/cxtInstances");
    std::vector<j::EmissionPathStep> steps;
    for (const auto& s : e.path)
        steps.push_back({s.nodeId, s.iterationIndexPlusOne});
    return {e.bindingId, e.moduleId, e.exportId, std::move(steps)};
}
void shift(chart::BeatTimingSource& t, chart::RationalBeat start) {
    const auto add = [&](chart::BeatSource& beat) {
        auto v = g::checked(chart::addRationalBeats(
            g::checked(chart::RationalBeat::create(beat.numerator, beat.denominator)), start));
        beat = {v.numerator(), v.denominator()};
    };
    add(t.endBeat);
    for (auto& p : t.phaseTargets)
        add(p.beat);
    if (t.body) {
        add(t.body->startBeat);
        add(t.body->endBeat);
    }
}
auto lateKey(const dto::Late& l) {
    return std::tie(l.mode, l.finalizationWatermark, l.maxQueueHop, l.windowCloseThreshold,
                    l.windowOpenThreshold);
}
auto commonKey(const dto::Common& c) {
    return std::tie(c.chartEntryId, c.graphRevision, c.normalizationProfileToken,
                    c.executionProfile, c.coordinatorPolicy);
}
// Chart normalizes these keyed tables. Diagnostic source paths are not part of a graph value.
auto sameScore(const chart::GameplayCommonSource& a, const chart::GameplayCommonSource& b) -> bool {
    auto grades = [](const auto& x, const auto& y) {
        return std::tie(x.phase, x.gradeTable) == std::tie(y.phase, y.gradeTable);
    };
    if (!std::ranges::equal(a.noteTypes, b.noteTypes, [&](const auto& x, const auto& y) {
            return x.id == y.id && std::ranges::equal(x.gradeTables, y.gradeTables, grades);
        }))
        return false;
    if (!std::ranges::equal(a.gradeTables, b.gradeTables, [](const auto& x, const auto& y) {
            return std::tie(x.id, x.exactStartMs, x.exactEndMs) ==
                       std::tie(y.id, y.exactStartMs, y.exactEndMs) &&
                   std::ranges::equal(x.intervals, y.intervals, [](const auto& l, const auto& r) {
                       return std::tie(l.grade, l.startMs, l.endMs) ==
                              std::tie(r.grade, r.startMs, r.endMs);
                   });
        }))
        return false;
    if (!a.scoreMode || !b.scoreMode)
        return a.scoreMode.has_value() == b.scoreMode.has_value();
    const auto& x = *a.scoreMode;
    const auto& y = *b.scoreMode;
    return std::tie(x.id, x.total, x.mj, x.mc, x.resetOnExhausted) ==
               std::tie(y.id, y.total, y.mj, y.mc, y.resetOnExhausted) &&
           std::ranges::equal(x.comboRewards, y.comboRewards,
                              [](const auto& l, const auto& r) {
                                  return std::tie(l.from, l.rewardAtFrom, l.slope) ==
                                         std::tie(r.from, r.rewardAtFrom, r.slope);
                              }) &&
           std::ranges::equal(x.rules, y.rules, [](const auto& l, const auto& r) {
               return std::tie(l.phase, l.hit, l.grade, l.qualifies, l.judgePoints, l.combo) ==
                      std::tie(r.phase, r.hit, r.grade, r.qualifies, r.judgePoints, r.combo);
           });
}
} // namespace

auto bindChartGraph(const CompiledChartScene& scene) -> core::Result<BoundChartGraph> try {
    BoundChartGraph out{};
    out.timing = scene.source.timing;
    if (auto anchors =
            compiled_detail::appendPresentationAnchorBeats(scene.presentation, out.anchors);
        !anchors) {
        throw g::Reject{std::move(anchors.error())};
    }
    const auto& root = scene.source.gameplay;
    verify(root.graphFields != nullptr, "dangling_reference", "/gameplay");
    const auto& common = root.graphFields->common;
    out.author.common = root.common;
    out.author.sourceDocumentId = root.sourceDocumentId;
    verify(scene.chart.entities.size() <= UINT32_MAX, "binding_conflict", "/objects");
    out.entityCount = static_cast<std::uint32_t>(scene.chart.entities.size());
    std::map<EntityKey, std::uint32_t> ordinals;
    for (std::uint32_t i = 0; i < out.entityCount; ++i)
        verify(ordinals.emplace(entityKey(scene.chart.entities[i].identity, scene.chart.chartId), i)
                   .second,
               "binding_conflict", "/objects");
    std::map<std::string, const chart::CxtV2Invocation*, std::less<>> instances;
    for (const auto& record : scene.source.coreInstances)
        instances.emplace(record.invocation.bindingId, &record.invocation);
    const auto invocation = [&](const auto& id) {
        auto i = instances.find(id);
        return i == instances.end() ? nullptr : i->second;
    };
    const auto measured = [](auto n) {
        return j::MeasuredParameter<j::TickSpan>::measured(j::TickSpan{n});
    };
    const auto& l = common.latePolicy;
    out.late = {measured(l.finalizationWatermark), measured(l.maxQueueHop),
                measured(l.windowCloseThreshold), measured(l.windowOpenThreshold),
                l.mode == "reject_late" ? j::LateEventPolicy::rejectLate
                                        : j::LateEventPolicy::queueNextTick};
    std::set<j::RequirementIdentity> ids;
    std::set<j::StableDeclarationId> stableIds;
    std::set<std::string> docs, defNames;
    std::map<j::StableDeclarationId, j::GraceResolutionInputs> graceById;
    std::map<std::string, j::RationalDuration> named;
    const auto collectGrace = [&](const chart::GameplayAuthorSource& author) {
        verify(author.graphFields != nullptr, "dangling_reference", "/gameplay");
        for (const auto& v : author.graphFields->common.graceInputs)
            verify(graceById.emplace(g::stable(v.requirement), g::graceInputs(v.inputs)).second,
                   "binding_conflict", "/gameplay/common/graceInputs");
        for (const auto& v : author.graphFields->common.namedGraceDurations)
            verify(named.emplace(v.declarationId, g::duration(v.duration)).second,
                   "binding_conflict", "/gameplay/common/namedGraceDurations");
    };
    collectGrace(root);
    for (const auto& m : scene.source.coreGameplay)
        collectGrace(m.gameplay);
    const auto bind = [&](const chart::GameplayAuthorSource& author, const std::string* module) {
        const auto& src = *author.graphFields;
        const auto& c = src.common;
        verify(docs.insert(src.sourceDocumentId).second, "binding_conflict",
               "/gameplay/sourceDocumentId");
        verify(commonKey(common) == commonKey(c) &&
                   lateKey(common.latePolicy) == lateKey(c.latePolicy) &&
                   sameScore(root.common, author.common),
               "binding_conflict", "/gameplay/common");
        auto doc = g::lowerCommon(src);
        doc.gameplayVersion = 3;
        verify(author.requirements.size() == src.requirements.size(), "binding_conflict",
               "/gameplay/requirements");
        for (const auto& v : c.declaredFeatures)
            out.features.features.push_back({v});
        for (const auto& v : c.declaredCapabilities)
            out.capabilities.capabilities.push_back({v.capabilityId, v.revision.value_or("")});
        std::set<std::pair<std::string, std::string>> declaredDefs;
        for (const auto& d : c.declarations)
            if (d.kind == "patternDefinition" || d.kind == "measureDefinition")
                verify(declaredDefs.emplace(d.kind, d.localName).second, "binding_conflict",
                       "/gameplay/common/declarations");
        for (const auto& v : c.patternDefinitions) {
            if (v.patternId)
                verify(defNames.insert(*v.patternId).second &&
                           declaredDefs.erase({"patternDefinition", *v.patternId}),
                       "binding_conflict", "/gameplay/common/patternDefinitions");
            out.patterns.push_back(g::pattern(v));
        }
        for (const auto& v : c.measureDefinitions) {
            if (v.id)
                verify(defNames.insert(*v.id).second &&
                           declaredDefs.erase({"measureDefinition", *v.id}),
                       "binding_conflict", "/gameplay/common/measureDefinitions");
            out.measures.push_back({v.id, g::measure(v.declaration)});
        }
        verify(declaredDefs.empty(), "dangling_reference", "/gameplay/common/declarations");
        for (std::size_t i = 0; i < src.requirements.size(); ++i) {
            const auto& r = src.requirements[i];
            auto typed = author.requirements[i];
            const auto id = g::identity(r.identity);
            const auto stable = g::stable(r.stableId);
            const auto field = typed.fieldPath + "/identity";
            verify(id.chartEntryId == common.chartEntryId, "dangling_reference",
                   field + "/chartEntryId");
            verify(stable.sourceDocumentId == src.sourceDocumentId, "dangling_reference",
                   typed.fieldPath + "/stableId/sourceDocumentId");
            verify(ids.insert(id).second && stableIds.insert(stable).second, "binding_conflict",
                   field);
            verify(module ? id.moduleId == *module : id.moduleId == "__chart__", "binding_conflict",
                   field + "/moduleId");
            const auto owner =
                ordinals.find({id.invocationId, id.moduleId, id.exportId, id.emissionPath});
            verify(owner != ordinals.end(), "dangling_reference", field);
            if (module) {
                const auto* inv = invocation(id.invocationId);
                verify(inv && inv->moduleId == *module, "dangling_reference", field);
                shift(typed.timing, inv->startBeat);
            }
            auto grace = graceById.extract(stable);
            verify(!grace.empty(), "dangling_reference", typed.fieldPath + "/grace");
            auto& inputs = grace.mapped();
            auto decl = g::grace(r.grace);
            if (decl.policy == j::GraceResolutionPolicy::inheritedDeclaration) {
                auto it = named.find(decl.inheritedFromDeclarationId);
                verify(it != named.end(), "dangling_reference", typed.fieldPath + "/grace");
                verify(!inputs.inheritedDuration || *inputs.inheritedDuration == it->second,
                       "binding_conflict", typed.fieldPath + "/grace");
                inputs.inheritedDuration = it->second;
            }
            doc.requirements.push_back(
                g::requirement(r, g::checked(j::resolvePreparedGrace(decl, inputs)), false));
            out.author.requirements.push_back(std::move(typed));
            out.placements.push_back({out.sources.size(), i, owner->second});
            out.owners.push_back({id, scene.chart.entities[owner->second].identity});
        }
        verify(module || src.rankAssignment.mode == "explicit", "binding_conflict",
               "/gameplay/rankAssignment");
        g::ranks(doc, src, invocation);
        out.sources.push_back({j::SourceForm::memory, src.sourceDocumentId, std::move(doc)});
    };
    bind(root, nullptr);
    for (const auto& m : scene.source.coreGameplay)
        bind(m.gameplay, &m.moduleId);
    verify(graceById.empty(), "dangling_reference", "/gameplay/common/graceInputs");
    out.executionProfile = common.executionProfile == "gameplay.execution.t4-k4.v1"
                               ? "gameplay.execution.beat-us.v1"
                               : common.executionProfile;
    out.normalizationProfileToken = common.normalizationProfileToken;
    out.coordinatorPolicyToken = common.coordinatorPolicy;
    return out;
} catch (const g::Reject& e) {
    return core::unexpected(e.error);
} catch (const std::exception& e) {
    return core::unexpected(core::Error{"judgement.execution.relation_invalid", e.what()});
}

auto BoundChartGraph::compile(
    const judgement::GameplayCompileContext& limits,
    const judgement::ClosureContributions& contributions) && -> core::Result<CompiledChartGraph> {
    auto product = compileChartBeatGameplay(timing, author,
                                            {std::move(sources), placements, entityCount, patterns,
                                             measures, late, capabilities, features, contributions,
                                             anchors, executionProfile, normalizationProfileToken,
                                             coordinatorPolicyToken},
                                            limits);
    if (!product)
        return core::unexpected(std::move(product.error()));
    std::map<j::RequirementIdentity, chart::CanonicalEntityIdentity> byId;
    for (auto& o : owners)
        byId.emplace(std::move(o.requirement), std::move(o.entity));
    std::vector<RequirementOwner> ordered;
    for (const auto& requirement : product->gameplay.requirements) {
        auto node = byId.extract(requirement.identity);
        if (node.empty())
            return core::unexpected(core::Error{"judgement.execution.relation_invalid",
                                                "Missing compiled requirement owner"});
        ordered.push_back({std::move(node.key()), std::move(node.mapped())});
    }
    if (!byId.empty())
        return core::unexpected(
            core::Error{"judgement.execution.relation_invalid", "Unconsumed requirement owner"});
    return CompiledChartGraph{std::move(product->timing), std::move(product->gameplay),
                              std::move(ordered)};
}
} // namespace cuexis::gameplay_packed
