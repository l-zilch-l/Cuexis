#include "compiled_sections.hpp"
#include "compiled_wire_read_internal.hpp"
#include <cuexis/chart/timing_source_adapter.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <cuexis/judgement/runtime_input.hpp>
#include <cuexis/judgement/timebase_tick.hpp>
#include <numeric>
namespace cuexis::gameplay_packed::compiled_detail {
using namespace capsule_detail;
namespace {
#include "compiled_projection.inc"
namespace runtime = judgement::runtime;
#include "compiled_runtime_projection.inc"
} // namespace
auto finishWire(Model& m, detail::GraphWireRows& wire, const CompiledDecodeContext& ctx,
                CompiledArtifactLimits limits) -> CompiledCapsule {
    auto get = [&](const char* key) { return std::span<const std::byte>{wire.payloads.at(key)}; };
    PresentationRows presentation{
        checked(detail::decodeScenePayload(get("scenePayload"), limits)),
        checked(detail::decodeBehaviorPayload(get("behaviorPayload"), limits)),
        checked(detail::decodeAnimationPayload(get("animationPayload"), limits))};
    auto timingData = checked(detail::decodeTimingPayload(get("timingPayload"), limits));
    auto resources = checked(detail::decodeResourcePayload(get("resourcePayload"), limits));
    size_t phases = 0;
    for (auto& r : m.graph.requirements)
        phases += r.phases.size();
    auto ceiling = [](const auto& p) { return p.isMeasured() ? *p.measuredValue() : UINT64_MAX; };
    auto prepared = checked(detail::decodePreparedPayload(
        get("preparedPayload"), limits,
        {m.indices.size(), phases, ceiling(ctx.prepareLimits.maxExpandedPatternNodes),
         ceiling(ctx.prepareLimits.maxAutomatonStates)}));
    std::vector<timing::RationalBeat> anchors;
    for (const auto& r : prepared.requirements) {
        anchors.push_back(r.beats.end);
        if (r.beats.body) {
            anchors.push_back(r.beats.body->first);
            anchors.push_back(r.beats.body->second);
        }
        for (auto& t : r.beats.phaseTargets)
            anchors.push_back(t.second);
    }
    for (const auto& e : presentation.scene.entities)
        if (e.noteBeat)
            anchors.push_back(*e.noteBeat);
    for (const auto& b : presentation.behavior.definitions)
        for (const auto& track : b.stepTracks)
            for (const auto& step : track.steps)
                anchors.push_back(step.beat);
    auto source = checked(chart::makeTimingSource(wire.chart.timing));
    auto map = checked(timing::TimingMap::fromCompiled(
        source.view(), {timingData.tempos, timingData.stops, timingData.anchors}, anchors));
    judgement::BeatGameplayProduct product{};
    product.latePolicy = convertLatePolicy(m.latePolicy);
    product.normalizedScore = std::move(prepared.score);
    std::vector<RequirementOwner> owners;
    for (size_t i = 0; i < m.indices.size(); ++i) {
        auto& s = m.graph.requirements[i];
        auto& ix = m.indices[i];
        auto& j = prepared.requirements.at(i);
        require(ix.entity < m.entities.size() && ix.pattern < m.patterns.size() &&
                    ix.measure < m.measures.size() && ix.domain < m.graph.judgementDomains.size() &&
                    ix.solver < m.graph.solverProfiles.size(),
                "GPR0.indices", "invalid table index");
        if (i && s.identity.chartEntryId != m.graph.requirements.front().identity.chartEntryId)
            throw Failure{relationError("binding_conflict",
                                        "/GPR0/" + std::to_string(i) + "/identity/chartEntryId",
                                        "multiple chart entry IDs")};
        require(s.timing.has_value(), "GPR0.timing", "missing timing");
        runtime::PreparedRequirement r{};
        r.identity = s.identity;
        r.stableId = s.stableId;
        r.phases = s.phases;
        r.timing.end = s.timing->end;
        for (auto& w : s.timing->successWindows)
            r.timing.successWindows.push_back({w.start, w.end, w.phase});
        for (auto& t : s.timing->phaseTargets)
            r.timing.phaseTargets.push_back({t.phase, t.chartTick});
        r.timing.body = s.timing->body;
        r.deadline = Tick{j.deadline};
        r.executionProgram = std::move(j.program);
        r.expandedPatternNodes = j.expandedPatternNodes;
        const auto& comps = m.measures[ix.measure].declaration.components;
        require(comps.size() == j.measureTables.size(), "JPR1.measure", "measure count mismatch");
        for (size_t k = 0; k < comps.size(); ++k) {
            require(comps[k].phase == j.measureTables[k].phase &&
                        comps[k].declaredGradeTokens.empty(),
                    "JPR1.measure", "measure phase mismatch");
            runtime::CompiledMeasureComponent c{};
            c.phase = comps[k].phase;
            c.category = factCategoryOfPhase(c.phase);
            c.gradeTableIndex = j.measureTables[k].gradeTable;
            r.measure.push_back(std::move(c));
        }
        for (const auto& b : s.atomBindings)
            r.atomBindings.push_back(convertAtomBinding(b));
        for (auto k : ix.claims) {
            require(k < m.claims.size() && m.claims[k].requirement == i, "GPR0.claims",
                    "bad claim owner");
            auto c = m.claims[k].declaration;
            c.resourceRef = m.graph.resources.at(m.claims[k].resource).ref;
            r.resourceClaims.push_back(checked(convertClaim(c)));
        }
        if (s.independentCompetition)
            r.independentCompetition = runtime::ClaimPolicyDeclaration::CompetitionKey{
                s.independentCompetition->priority, s.independentCompetition->tieRank};
        owners.push_back({s.identity, m.entities[ix.entity]});
        product.requirements.push_back(std::move(r));
        product.beatKeys.push_back(std::move(j.beats));
    }
    for (const auto& r : m.graph.resources)
        product.resources.push_back(
            {r.ref.resourceId, r.slotToken, {}, r.terminalAfterTermination});
    for (const auto& c : m.claims)
        product.resources.at(c.resource).requirementIndices.push_back(c.requirement);
    std::vector<size_t> indices(m.indices.size());
    std::iota(indices.begin(), indices.end(), 0);
    product.timers = checked(buildTimers(product.requirements, indices));
    product.rows = std::move(wire.rows);
    return checked(detail::finalizeCompiledArtifact({std::move(wire.chart),
                                                     std::move(presentation),
                                                     {std::move(map), timingData.offsetUs},
                                                     std::move(product),
                                                     std::move(owners),
                                                     std::move(resources)},
                                                    ctx, limits, wire.carrier));
}
auto readGraph(std::string_view text, const CompiledDecodeContext& ctx, GraphReaderLimits gl,
               CompiledArtifactLimits limits) -> core::Result<CompiledCapsule> {
    auto wire = detail::readGraphWire(text, gl, limits.packed);
    if (!wire)
        return core::unexpected(std::move(wire.error()));
    auto result = boundary<CompiledCapsule>([&] {
        Model model;
        projectRows(model, wire->chart, wire->rows);
        return finishWire(model, *wire, ctx, limits);
    });
    if (!result && result.error().code() == "packed.identity.mismatch") {
        auto error = core::Error{"graph.identity.mismatch", std::string(result.error().message())};
        error
            .withContext("fieldPath",
                         ctx.expectedCompiledDigest && *ctx.expectedCompiledDigest != wire->carrier
                             ? "/entry/compiledSemanticIdentity"
                             : "/semanticIdentity")
            .withContext("reason", "compiled_digest_mismatch");
        return core::unexpected(std::move(error));
    }
    return result;
}
} // namespace cuexis::gameplay_packed::compiled_detail
namespace cuexis::gameplay_packed_read {
auto decodeCompiledGraph(std::string_view text, const gameplay_packed::CompiledDecodeContext& ctx,
                         gameplay_packed::GraphReaderLimits gl,
                         gameplay_packed::CompiledArtifactLimits limits)
    -> core::Result<gameplay_packed::CompiledCapsule> {
    return gameplay_packed::compiled_detail::readGraph(text, ctx, gl, limits);
}
} // namespace cuexis::gameplay_packed_read
