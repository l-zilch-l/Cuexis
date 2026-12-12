#include "compiled_anchor_beats.hpp"
#include "compiled_prepared_payload_read.hpp"
#include "compiled_profile_validation.hpp"
#include "compiled_sections.hpp"
#include "compiled_wire_read_internal.hpp"
#include <algorithm>
#include <cuexis/chart/timing_source_adapter.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <cuexis/judgement/runtime_input.hpp>
#include <cuexis/judgement/timebase_tick.hpp>
#include <numeric>
#include <tuple>
namespace cuexis::gameplay_packed::compiled_detail {
using namespace capsule_detail;
namespace {
#include "compiled_projection.inc"
namespace runtime = judgement::runtime;
#include "compiled_runtime_projection.inc"

[[noreturn]] void rejectPayloadStructure(std::string_view reason, std::string_view message,
                                         std::string path) {
    throw Failure{core::Error{"packed.requirements.invalid", std::string{message}}
                      .withContext("reason", std::string{reason})
                      .withContext("fieldPath", std::move(path))};
}

void checkAnimationObjectOrder(const AnimationRows& animation) {
    const auto& objects = animation.objects;
    const auto prior = std::ranges::adjacent_find(objects, std::ranges::greater_equal{},
                                                  &AnimationObjectProgramRow::owner);
    if (prior != objects.end()) {
        const auto index = prior - objects.begin() + 1;
        rejectPayloadStructure("row_order", "ANI1 object programs are not strictly sorted by owner",
                               "/ANI1/objects/" + std::to_string(index) + "/owner");
    }
}

void checkResourceRowOrder(const ResourceRows& resources) {
    const auto& uses = resources.uses;
    const auto previous = std::ranges::adjacent_find(uses, [](const auto& left, const auto& right) {
        return !(std::tie(left.assetId, left.use) < std::tie(right.assetId, right.use));
    });
    if (previous != uses.end()) {
        const auto index = previous - uses.begin() + 1;
        const auto field = previous->assetId == (previous + 1)->assetId ? "/use" : "/assetId";
        rejectPayloadStructure("row_order", "RES1 uses are not strictly sorted by (assetId,use)",
                               "/RES1/uses/" + std::to_string(index) + field);
    }
    for (std::size_t i = 0; i < resources.assets.size(); ++i) {
        const auto& asset = resources.assets[i];
        if (i > 0 && !(resources.assets[i - 1].id < asset.id)) {
            rejectPayloadStructure("row_order", "RES1 asset ids are not strictly sorted",
                                   "/RES1/assets/" + std::to_string(i) + "/id");
        }
        const auto& dependencies = asset.dependencies;
        const auto outOfOrder =
            std::ranges::adjacent_find(dependencies, std::ranges::greater_equal{});
        if (outOfOrder != dependencies.end()) {
            const auto index = outOfOrder - dependencies.begin() + 1;
            rejectPayloadStructure("row_order", "RES1 asset dependencies are not strictly sorted",
                                   "/RES1/assets/" + std::to_string(i) + "/dependencies/" +
                                       std::to_string(index));
        }
    }
}
} // namespace
auto finishWire(Model& m, detail::GraphWireRows& wire, const CompiledDecodeContext& ctx,
                CompiledArtifactLimits limits,
                std::optional<CapsuleDirectoryRecords> directoryRecords) -> CompiledCapsule {
    auto get = [&](const char* key) { return std::span<const std::byte>{wire.payloads.at(key)}; };
    // The contract fixes the legacy GPH0 timebase frame to initialTempo absent with empty
    // tempo/stop sections. This decoder has no future-profile marker to distinguish another
    // timebase shape, so the check is unconditional for every decoded artifact. The field
    // visitors decode whatever the wire carries; reject any non-canonical frame here so both
    // carriers share one check.
    require(!m.timebase.initialTempo.has_value(), "/GPH0/timebase/initialTempo",
            "legacy timebase initialTempo presence must be false");
    require(m.timebase.tempoSections.empty(), "/GPH0/timebase/tempoSections",
            "legacy timebase tempo sections must be empty");
    require(m.timebase.stopSections.empty(), "/GPH0/timebase/stopSections",
            "legacy timebase stop sections must be empty");
    auto scene = checked(detail::decodeScenePayload(get("scenePayload"), limits));
    if (scene.entities.size() != wire.chart.entities.size()) {
        rejectPayloadStructure("length_invalid",
                               "SCN1 entity flag count differs from the canonical chart entities",
                               "/SCN1/entities");
    }
    PresentationRows presentation{
        std::move(scene), checked(detail::decodeBehaviorPayload(get("behaviorPayload"), limits)),
        checked(detail::decodeAnimationPayload(get("animationPayload"), limits))};
    checkAnimationObjectOrder(presentation.animation);
    auto timingData = checked(detail::decodeTimingPayload(get("timingPayload"), limits));
    // Both carriers have projected GPH0 by this point. Reject invalid profile scalars before
    // relations.
    checked(detail::validateCompiledProfileTokens(wire.rows.gph0, "packed.requirements.invalid"));
    size_t phases = 0;
    for (auto& r : m.graph.requirements)
        phases += r.phases.size();
    auto ceiling = [](const auto& p) { return p.isMeasured() ? *p.measuredValue() : UINT64_MAX; };
    auto prepared = checked(detail::decodePreparedPayloadStructure(
        get("preparedPayload"), limits,
        {m.indices.size(), phases, ceiling(ctx.prepareLimits.maxExpandedPatternNodes),
         ceiling(ctx.prepareLimits.maxAutomatonStates)}));
    auto resources = checked(detail::decodeResourcePayload(get("resourcePayload"), limits));
    checkResourceRowOrder(resources);
    if (directoryRecords) {
        require(directoryRecords->sceneEntities == presentation.scene.entities.size() &&
                    directoryRecords->behaviorDefinitions ==
                        presentation.behavior.definitions.size() &&
                    directoryRecords->animationClips == presentation.animation.clips.size() &&
                    directoryRecords->timing == 1 &&
                    directoryRecords->assets == resources.assets.size() &&
                    directoryRecords->requirements == wire.rows.gpr0.size(),
                "directory.records", "payload record count mismatch");
    }
    // JPR1 decoding checks its count against the projected GPR0 rows. Use the actual count
    // after payload and directory validation, before comparing independent semantic values.
    const auto required = prepared.requirements.size();
    if (const auto* cap = ctx.prepareLimits.maxRequirements.measuredValue();
        cap && required > *cap) {
        throw Failure{core::Error{"capability.budget_insufficient",
                                  "the prepared record count exceeds the measured limit"}
                          .withContext("category", "budget_exceeded")
                          .withContext("severity", "error")
                          .withContext("faulted", "false")
                          .withContext("fieldPath", "/limits/maxRequirements")
                          .withContext("reason", "limit_exceeded")
                          .withContext("budgetId", "prepare.maxRequirements")
                          .withContext("limit", std::to_string(*cap))
                          .withContext("requiredAtLeast", std::to_string(required))
                          .withContext("encoding", directoryRecords ? "capsule.5" : "graph.2")};
    }
    // TIM1.offsetUs must equal the once-quantised TIME.offsetMs. The two payloads are independent
    // wire values, so the Reader verifies the cross-carrier relation instead of trusting either.
    const auto expectedOffset =
        checked(timing::roundMicroseconds(wire.chart.timing.offsetMs * 1000.0));
    if (timingData.offsetUs != expectedOffset.value) {
        auto error = relationError("timing_source_mismatch", "/TIM1/offsetUs",
                                   "saved chart offset differs from TIME.offsetMs");
        error.withContext("relatedFieldPath", "/TIME/offsetMs");
        throw Failure{std::move(error)};
    }
    checked(detail::validatePreparedPayloadRelations(prepared, phases));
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
    if (auto added = compiled_detail::appendPresentationAnchorBeats(presentation, anchors);
        !added) {
        throw Failure{std::move(added.error())};
    }
    auto source = checked(chart::makeTimingSource(wire.chart.timing));
    auto restored = timing::TimingMap::fromCompiled(
        source.view(), {timingData.tempos, timingData.stops, timingData.anchors}, anchors);
    if (!restored && std::ranges::any_of(restored.error().context(), [](const auto& item) {
            return item.key == "reason" && item.value == "anchor_key_mismatch";
        })) {
        // Timing already checked the saved tempo/Stop keys against the static source. Add
        // those keys and zero to the independently declared presentation/gameplay anchors.
        anchors.push_back(timing::RationalBeat::zero());
        for (const auto& row : timingData.tempos)
            anchors.push_back(row.beat);
        for (const auto& row : timingData.stops)
            anchors.push_back(row.beat);
        std::ranges::sort(anchors);
        anchors.erase(std::unique(anchors.begin(), anchors.end()), anchors.end());
        const auto reject = [&](const auto& beat, std::string_view reason) {
            auto error = relationError(std::string{reason}, "/TIM1/anchors",
                                       "saved anchor key union differs");
            error.withContext("beat", std::to_string(beat.numerator()) + "/" +
                                          std::to_string(beat.denominator()));
            for (size_t i = 0; i < presentation.behavior.definitions.size(); ++i) {
                const auto& definition = presentation.behavior.definitions[i];
                for (size_t j = 0; j < definition.stepTracks.size(); ++j)
                    for (size_t k = 0; k < definition.stepTracks[j].steps.size(); ++k)
                        if (definition.stepTracks[j].steps[k].beat == beat)
                            error.withContext("relatedFieldPath",
                                              "/BHV1/definitions/" + std::to_string(i) +
                                                  "/stepTracks/" + std::to_string(j) + "/steps/" +
                                                  std::to_string(k) + "/beat");
            }
            throw Failure{std::move(error)};
        };
        for (const auto& key : anchors)
            if (std::ranges::find(timingData.anchors, key, &timing::AnchoredBeat::beat) ==
                timingData.anchors.end())
                reject(key, "anchor_missing");
        for (const auto& row : timingData.anchors)
            if (!std::ranges::binary_search(anchors, row.beat))
                reject(row.beat, "anchor_unexpected");
    }
    auto map = checked(std::move(restored));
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
    //  L221 source-side demand reconstructed from the decoded GPR0 rows: the canonical fact
    //  binding references and the declared/graded phase masks of each requirement.
    const auto phaseBit = [](judgement::PhaseKind kind) {
        return static_cast<std::uint8_t>(1U << static_cast<unsigned>(kind));
    };
    std::vector<std::vector<std::string>> bindingRefStorage(m.indices.size());
    std::vector<gameplay_packed::PreparedBindingSource> bindingSources(m.indices.size());
    for (std::size_t i = 0; i < m.indices.size(); ++i) {
        //  GPR0 carries FactBinding table indices; the binding IDs live once in GRC0.
        for (const auto bindingIndex : m.indices[i].bindings) {
            require(bindingIndex < m.graph.factBindings.size(), "GPR0.factBindings",
                    "binding index is dangling");
            bindingRefStorage[i].push_back(m.graph.factBindings[bindingIndex].bindingId);
        }
        std::uint8_t phaseMask = 0;
        for (const auto& phase : m.graph.requirements[i].phases)
            phaseMask = static_cast<std::uint8_t>(phaseMask | phaseBit(phase.kind));
        std::uint8_t gradedMask = 0;
        for (const auto& component : product.requirements[i].measure)
            if (component.gradeTableIndex)
                gradedMask = static_cast<std::uint8_t>(gradedMask | phaseBit(component.phase));
        bindingSources[i] =
            gameplay_packed::PreparedBindingSource{phaseMask, gradedMask, bindingRefStorage[i]};
    }
    std::vector<std::string> factBindingIds;
    factBindingIds.reserve(m.graph.factBindings.size());
    for (const auto& binding : m.graph.factBindings)
        factBindingIds.push_back(binding.bindingId);
    product.rows = std::move(wire.rows);
    detail::CompiledArtifactRows artifactRows{
        std::move(wire.chart), std::move(presentation), {std::move(map), timingData.offsetUs},
        std::move(product),    std::move(owners),       std::move(resources)};
    artifactRows.bindingRefStorage = std::move(bindingRefStorage);
    artifactRows.bindingSources = std::move(bindingSources);
    artifactRows.factBindingIds = std::move(factBindingIds);
    return checked(
        detail::finalizeCompiledArtifact(std::move(artifactRows), ctx, limits, wire.carrier));
}
auto readGraph(std::string_view text, const CompiledDecodeContext& ctx, GraphReaderLimits gl,
               CompiledArtifactLimits limits) -> core::Result<CompiledCapsule> {
    const auto annotateError = [](core::Error& error) noexcept {
        addReaderDiagnosticDefaults(error, "graph.2");
    };
    auto wire = detail::readGraphWire(text, gl, limits.packed);
    if (!wire) {
        annotateError(wire.error());
        return core::unexpected(std::move(wire.error()));
    }
    auto result = boundary<CompiledCapsule>([&] {
        Model model;
        projectRows(model, wire->chart, wire->rows);
        return finishWire(model, *wire, ctx, limits);
    });
    if (!result && result.error().code() == "packed.identity.mismatch") {
        auto error = core::Error{"graph.identity.mismatch", std::string(result.error().message())};
        for (const auto& item : result.error().context()) {
            if (item.key == "fieldPath")
                error.withContext(item.key, item.value == "/header/semanticIdentity"
                                                ? "/semanticIdentity"
                                                : "/entry/compiledSemanticIdentity");
            else
                error.withContext(item.key, item.value);
        }
        annotateError(error);
        return core::unexpected(std::move(error));
    }
    if (!result && result.error().code() == "packed.requirements.invalid" &&
        std::ranges::any_of(result.error().context(), [](const auto& item) {
            return item.key == "reason" &&
                   (item.value == "row_order" || item.value == "invalid_enum" ||
                    item.value == "scalar_invalid" || item.value == "length_invalid" ||
                    item.value == "framing_invalid");
        })) {
        auto error = core::Error{"graph.structure.invalid", std::string{result.error().message()}};
        for (const auto& item : result.error().context())
            error.withContext(item.key, item.value);
        annotateError(error);
        return core::unexpected(std::move(error));
    }
    if (!result)
        annotateError(result.error());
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
