#include <cuexis/tools/gameplay_author.hpp>

#include "author_graph_lowering_internal.hpp"
#include <algorithm>
#include <fstream>
#include <map>
#include <set>

namespace cuexis::tools::gameplay_author {
namespace {
using namespace gameplay_graph_detail;
auto sameEmission(const chart::GeneratedEntityIdentity& entity,
                  const RequirementIdentity& requirement, const ChartContext& context) -> bool {
    if (entity.chartId != context.foundation.chartId ||
        requirement.chartEntryId != context.entryId ||
        entity.bindingId != requirement.invocationId || entity.moduleId != requirement.moduleId ||
        entity.exportId != requirement.exportId ||
        entity.path.size() != requirement.emissionPath.size()) {
        return false;
    }
    for (std::size_t i = 0; i < entity.path.size(); ++i) {
        if (entity.path[i].nodeId != requirement.emissionPath[i].nodeId ||
            entity.path[i].iterationIndexPlusOne != requirement.emissionPath[i].repeatIndex) {
            return false;
        }
    }
    return true;
}
auto foundationIdentity(const dto::FoundationIdentity& d) -> chart::CanonicalEntityIdentity {
    if (d.kind == "explicit") {
        return chart::ExplicitEntityIdentity{{d.objectId}};
    }
    chart::GeneratedEntityIdentity result{{d.chartId}, d.bindingId, d.moduleId, d.exportId, {}};
    for (const auto& p : d.path) {
        result.path.push_back({p.first, p.second});
    }
    return result;
}
auto foundationTransform(const dto::FoundationTransform& d) -> chart::CanonicalTransform {
    return {{d.position[0], d.position[1], d.position[2]},
            {d.rotation[0], d.rotation[1], d.rotation[2], d.rotation[3]},
            {d.scale[0], d.scale[1], d.scale[2]}};
}
auto lowerInline(const dto::InlineFoundation& d) -> chart::CanonicalSemanticChart {
    chart::CanonicalSemanticChart result;
    result.chartId = {d.chartId};
    if (d.mainMusic) {
        result.mainMusic = chart::AssetId{*d.mainMusic};
    }
    for (const auto& f : d.features) {
        result.features.push_back({f.first, f.second});
    }
    result.timing = {d.offsetMs, d.defaultBpm, {}, {}};
    for (const auto& t : d.tempoEvents) {
        result.timing.tempoEvents.push_back(
            {checked(chart::RationalBeat::create(t.startBeat.numerator, t.startBeat.denominator)),
             checked(chart::RationalBeat::create(t.durationBeats.numerator,
                                                 t.durationBeats.denominator)),
             t.startBpm, t.endBpm, t.startSlope, t.endSlope});
    }
    for (const auto& t : d.stops) {
        result.timing.stops.push_back(
            {checked(chart::RationalBeat::create(t.beat.numerator, t.beat.denominator)),
             t.durationMs});
    }
    result.defaultCamera = {d.camera.type,
                            d.camera.fovY,
                            d.camera.nearPlane,
                            d.camera.farPlane,
                            d.pitch,
                            d.yaw,
                            d.roll,
                            {}};
    if (d.defaultTransform) {
        const auto t = foundationTransform(*d.defaultTransform);
        result.defaultCamera.defaultTransform =
            chart::TransformData{t.position, t.rotation, t.scale};
    }
    for (const auto& r : d.resources) {
        const auto use = r.second == "mainMusic" ? chart::CanonicalResourceUseKind::MainMusic
                         : r.second == "renderableMesh"
                             ? chart::CanonicalResourceUseKind::RenderableMesh
                             : chart::CanonicalResourceUseKind::RenderableMaterial;
        result.resourceClosure.resources.push_back({{r.first}, use});
    }
    for (const auto& e : d.entities) {
        chart::CanonicalEntity entity{foundationIdentity(e.identity), {}, {}, {}};
        if (e.parent) {
            entity.parent = foundationIdentity(*e.parent);
        }
        for (const auto& c : e.components) {
            if (c.transform) {
                entity.components.push_back(foundationTransform(*c.transform));
            } else if (c.camera) {
                entity.components.push_back(chart::CanonicalCamera{
                    c.camera->type, c.camera->fovY, c.camera->nearPlane, c.camera->farPlane});
            } else {
                entity.components.push_back(chart::CanonicalRenderable{
                    {c.mesh}, {c.material}, static_cast<std::uint8_t>(c.alpha)});
            }
        }
        result.entities.push_back(std::move(entity));
    }
    return result;
}

} // namespace

auto compile(std::string_view bytes, dto::SourceKind kind, const AuthorCompileContext& context)
    -> core::Result<AuthorPreparedArtifact> try {
    auto source = checked(dto::readAuthorSource(bytes, kind,
                                                {context.foundationLimits.maxInputBytes,
                                                 context.foundationLimits.maxNestingDepth,
                                                 context.foundationLimits.maxStringBytes}));
    require(source.common.chartEntryId == context.chart.entryId &&
                !context.compilerProfileToken.empty(),
            "common.chartEntryId", "source Chart context mismatch");
    require(source.common.normalizationProfileToken ==
                context.identityDeclarations.session.normalizationProfileToken,
            "common.normalizationProfileToken", "normalization declaration mismatch");
    auto foundation = context.chart.foundation;
    if (kind == dto::SourceKind::chartInline) {
        require(source.inlineFoundation.has_value() &&
                    source.inlineFoundation->chartId == foundation.chartId.value,
                "chartId", "inline Chart context identity mismatch");
        require(source.rankAssignment.mode == "explicit", "rankAssignment",
                "inline has no CXT Repeat cardinality proof");
        foundation = lowerInline(*source.inlineFoundation);
    } else {
        require(context.invocation.has_value() && context.invocation->chartId == foundation.chartId,
                "invocation", "explicit CXT Binding / Chart context required");
        auto expanded = chart::CxtV2Loader::expand(source.foundationSource, *context.invocation,
                                                   context.foundationLimits);
        if (!expanded.chart || expanded.diagnostics.hasErrors()) {
            const auto& diagnostics = expanded.diagnostics.items();
            throw Reject{
                diagnostics.empty()
                    ? invalid("cxt", "Foundation expansion failed")
                    : core::Error{std::string{diagnostics.front().code()},
                                  std::string{diagnostics.front().message()}}
                          .withContext("category", "invalid_relation")
                          .withContext("severity", "error")
                          .withContext("faulted", "false")
                          .withContext("field.path", std::string{diagnostics.front().fieldPath()})};
        }
        foundation.entities.insert(foundation.entities.end(), expanded.chart->entities.begin(),
                                   expanded.chart->entities.end());
    }
    for (const auto& e : foundation.entities) {
        require(e.requirements.empty(), "entities.requirements",
                "legacy requirements cannot coexist with Gameplay V2");
    }
    auto document = lowerCommon(source);
    std::vector<RequirementGraceInput> graceBindings;
    std::vector<NamedGraceDuration> named;
    for (const auto& v : source.common.graceInputs) {
        graceBindings.push_back({stable(v.requirement), graceInputs(v.inputs)});
    }
    for (const auto& v : source.common.namedGraceDurations) {
        named.push_back({v.declarationId, duration(v.duration)});
    }
    std::vector<gameplay_packed::RequirementOwner> owners;
    for (const auto& dtoRequirement : source.requirements) {
        require(dtoRequirement.stableId.sourceDocumentId == source.sourceDocumentId &&
                    dtoRequirement.identity.chartEntryId == context.chart.entryId,
                "requirements.identity", "Requirement belongs to another source / Chart context");
        auto binding =
            std::find_if(graceBindings.begin(), graceBindings.end(), [&](const auto& row) {
                return row.requirement == stable(dtoRequirement.stableId);
            });
        require(binding != graceBindings.end(), "graceInputs",
                "Requirement grace input is missing");
        auto inputs = binding->inputs;
        auto declaration = grace(dtoRequirement.grace);
        if (declaration.policy == GraceResolutionPolicy::inheritedDeclaration) {
            auto literal = std::find_if(named.begin(), named.end(), [&](const auto& row) {
                return row.declarationId == declaration.inheritedFromDeclarationId;
            });
            require(literal != named.end() && (!inputs.inheritedDuration ||
                                               *inputs.inheritedDuration == literal->duration),
                    "namedGraceDurations", "inheritance must resolve its named literal");
            inputs.inheritedDuration = literal->duration;
        }
        auto row = requirement(dtoRequirement, checked(resolvePreparedGrace(declaration, inputs)));
        std::optional<chart::CanonicalEntityIdentity> owner;
        for (const auto& entity : foundation.entities) {
            const auto* generated = std::get_if<chart::GeneratedEntityIdentity>(&entity.identity);
            if (generated && sameEmission(*generated, row.identity, context.chart)) {
                require(!owner, "requirements.identity", "emission is not unique");
                owner = entity.identity;
            }
        }
        require(owner.has_value(), "requirements.identity",
                "Requirement has no real generated Foundation entity");
        owners.push_back({row.identity, *owner});
        document.requirements.push_back(std::move(row));
    }
    ranks(document, source,
          [&](const auto&) { return context.invocation ? &*context.invocation : nullptr; });
    const auto& t = source.common.timebase;
    TimebaseProfile timebase{t.profileId,
                             t.unitToken,
                             duration(t.tickScale),
                             beat(t.originBeat),
                             duration(t.initialTempo),
                             {},
                             {}};
    for (const auto& v : t.tempoSections) {
        timebase.tempoSections.push_back({beat(v.startBeat), duration(v.durationPerBeat)});
    }
    for (const auto& v : t.stopSections) {
        timebase.stopSections.push_back({beat(v.startBeat), beat(v.endBeat), duration(v.duration)});
    }
    const auto& l = source.common.latePolicy;
    LatePolicyParameters late{
        MeasuredParameter<TickSpan>::measured(TickSpan{l.finalizationWatermark}),
        MeasuredParameter<TickSpan>::measured(TickSpan{l.maxQueueHop}),
        MeasuredParameter<TickSpan>::measured(TickSpan{l.windowCloseThreshold}),
        MeasuredParameter<TickSpan>::measured(TickSpan{l.windowOpenThreshold}),
        l.mode == "reject_late" ? LateEventPolicy::rejectLate : LateEventPolicy::queueNextTick};
    DeclaredCapabilitySet capabilities;
    for (const auto& v : source.common.declaredCapabilities) {
        capabilities.capabilities.push_back({v.capabilityId, v.revision.value_or("")});
    }
    FeatureClosure features;
    for (const auto& v : source.common.declaredFeatures) {
        features.features.push_back({v});
    }
    AssemblyRequest assembly{EntryKind::authorSource,
                             false,
                             {{SourceForm::memory, "author.memory", std::move(document)}},
                             source.common.graphRevision,
                             source.common.rulesetRef,
                             capabilities,
                             features,
                             context.closureContributions,
                             context.compilerProfileToken,
                             &timebase,
                             &late,
                             context.capabilities,
                             context.contentLimits,
                             context.identityDeclarations,
                             source.common.executionProfile,
                             source.common.normalizationProfileToken,
                             source.common.coordinatorPolicy};
    auto prepared = checked(prepareGameplay(
        {std::move(assembly), std::move(graceBindings), std::move(named), context.patternBudget}));
    std::vector<PatternDeclaration> patterns;
    std::vector<gameplay_packed::MeasureDefinition> measures;
    for (const auto& v : source.common.patternDefinitions) {
        patterns.push_back(pattern(v));
    }
    for (const auto& v : source.common.measureDefinitions) {
        measures.push_back({v.id, measure(v.declaration)});
    }
    for (const auto& d : source.common.declarations) {
        if (d.kind == "patternDefinition") {
            require(std::count_if(patterns.begin(), patterns.end(),
                                  [&](const auto& p) { return p.patternId == d.localName; }) == 1,
                    "patternDefinitions",
                    "named declaration must have exactly one Pattern definition");
        } else if (d.kind == "measureDefinition") {
            require(std::count_if(measures.begin(), measures.end(),
                                  [&](const auto& m) { return m.id == d.localName; }) == 1,
                    "measureDefinitions",
                    "named declaration must have exactly one Measure definition");
        }
    }
    std::set<std::string> definitionNames;
    for (const auto& p : patterns) {
        if (p.patternId.empty()) {
            continue;
        }
        require(definitionNames.insert(p.patternId).second &&
                    std::count_if(
                        source.common.declarations.begin(), source.common.declarations.end(),
                        [&](const auto& d) {
                            return d.kind == "patternDefinition" && d.localName == p.patternId;
                        }) == 1,
                "patternDefinitions", "named Pattern must have one unique declaration");
    }
    for (const auto& m : measures) {
        if (!m.id) {
            continue;
        }
        require(definitionNames.insert(*m.id).second &&
                    std::count_if(source.common.declarations.begin(),
                                  source.common.declarations.end(),
                                  [&](const auto& d) {
                                      return d.kind == "measureDefinition" && d.localName == *m.id;
                                  }) == 1,
                "measureDefinitions", "named Measure must have one unique declaration");
    }
    gameplay_packed::CapsuleProfiles profiles{source.common.normalizationProfileToken,
                                              source.common.coordinatorPolicy};
    checked(
        gameplay_packed::encode({foundation, prepared, owners, profiles, patterns, measures, 3}));
    return AuthorPreparedArtifact{std::move(foundation),
                                  std::move(prepared),
                                  std::move(owners),
                                  std::move(profiles),
                                  std::move(patterns),
                                  std::move(measures),
                                  std::move(source.originalSource)};
} catch (const Reject& rejected) {
    return core::unexpected(rejected.error);
} catch (const std::exception& e) {
    return core::unexpected(invalid("author", e.what()));
}

auto read(const std::filesystem::path& path, dto::SourceKind kind,
          const AuthorCompileContext& context) -> core::Result<AuthorPreparedArtifact> try {
    std::ifstream input{path, std::ios::binary | std::ios::ate};
    require(static_cast<bool>(input), "source", "source file could not be opened");
    const auto end = input.tellg();
    require(end >= 0 && static_cast<std::uintmax_t>(end) <= context.foundationLimits.maxInputBytes,
            "source", "original source exceeds byte budget");
    std::string bytes(static_cast<std::size_t>(end), '\0');
    input.seekg(0);
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    require(static_cast<bool>(input), "source", "source file read failed");
    return compile(bytes, kind, context);
} catch (const Reject& rejected) {
    return core::unexpected(rejected.error);
} catch (const std::exception& e) {
    return core::unexpected(invalid("source", e.what()));
}

auto compileInto(std::optional<AuthorPreparedArtifact>& active, std::string_view source,
                 dto::SourceKind kind, const AuthorCompileContext& context) -> core::Result<void> {
    auto candidate = compile(source, kind, context);
    if (!candidate) {
        return core::unexpected(candidate.error());
    }
    active = std::move(*candidate);
    return {};
}
} // namespace cuexis::tools::gameplay_author
