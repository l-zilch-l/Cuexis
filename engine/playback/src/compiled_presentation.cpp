#include "playback_session_prepare_internal.hpp"
#include "playback_settlement_internal.hpp"
#include <algorithm>
#include <cuexis/animation/animation_compiler.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <map>
#include <tuple>

namespace cuexis::playback::prepare_detail {
namespace {
namespace gp = gameplay_packed;
using Property = gp::PresentationProperty;
auto beat(timing::RationalBeat value) -> chart::RationalBeat {
    // Both types store a reduced signed numerator and positive denominator.
    return *chart::RationalBeat::create(value.numerator(), value.denominator());
}
auto mask(std::uint16_t bits) -> chart::PropertyMask {
    constexpr std::array names{"transform.position.x", "transform.position.y",
                               "transform.position.z", "transform.rotation",
                               "transform.scale",      "camera.fovY",
                               "material.opacity",     "material.tint",
                               "render.visible",       "render.material"};
    chart::PropertyMask result;
    for (size_t i = 0; i < names.size(); ++i)
        if (bits & (1u << i))
            result.properties.emplace_back(names[i]);
    return result;
}
struct IdentityLess {
    bool operator()(const chart::CanonicalEntityIdentity& lhs,
                    const chart::CanonicalEntityIdentity& rhs) const {
        if (lhs.index() != rhs.index())
            return lhs.index() < rhs.index();
        if (auto* e = std::get_if<chart::ExplicitEntityIdentity>(&lhs))
            return *e < std::get<chart::ExplicitEntityIdentity>(rhs);
        auto& a = std::get<chart::GeneratedEntityIdentity>(lhs);
        auto& b = std::get<chart::GeneratedEntityIdentity>(rhs);
        auto ka = std::tie(a.chartId, a.bindingId, a.moduleId, a.exportId);
        auto kb = std::tie(b.chartId, b.bindingId, b.moduleId, b.exportId);
        if (ka != kb)
            return ka < kb;
        return std::lexicographical_compare(a.path.begin(), a.path.end(), b.path.begin(),
                                            b.path.end(), [](const auto& x, const auto& y) {
                                                return std::tie(x.nodeId, x.iterationIndexPlusOne) <
                                                       std::tie(y.nodeId, y.iterationIndexPlusOne);
                                            });
    }
};
auto stepProperty(Property p) {
    return p == Property::renderVisible ? chart::BehaviorStepProperty::RenderVisible
                                        : chart::BehaviorStepProperty::RenderMaterial;
}
auto behavior(const gp::BehaviorDefinitionRow& definition, const timing::TimingMap& map)
    -> core::Result<chart::RuntimeBehavior> {
    chart::RuntimeBehavior result{{definition.id}, "behavior.event", 2};
    for (auto& row : definition.eventTracks) {
        chart::RuntimeEventTrack track{static_cast<chart::BehaviorProperty>(row.property)};
        for (auto& event : row.events)
            track.events.push_back({event.start.toDouble(),
                                    event.end.toDouble(),
                                    event.startValue.value,
                                    event.endValue.value,
                                    event.startSlope,
                                    event.endSlope,
                                    event.start == event.end,
                                    {}});
        result.eventTracks.push_back(std::move(track));
    }
    for (auto& row : definition.stepTracks) {
        chart::RuntimeStepTrack track{stepProperty(row.property)};
        for (auto& event : row.steps) {
            auto tick = map.beatToTime(event.beat);
            if (!tick)
                return core::unexpected(std::move(tick.error()));
            track.savedTicks.push_back(tick->value);
            track.events.push_back({event.beat.toDouble(), event.value.value, {}});
        }
        result.stepTracks.push_back(std::move(track));
    }
    return result;
}
auto animationInput(const gp::AnimationRows& rows, const std::vector<chart::ChartObjectId>& owners)
    -> core::Result<chart::AnimationProgramInput> {
    const auto identity =
        [&](const gp::AnimationRowIdentity& id) -> chart::AnimationRecordIdentity {
        if (auto* text = std::get_if<std::string>(&id))
            return *text;
        auto& g = std::get<gp::GeneratedAnimationRowIdentity>(id);
        return chart::GeneratedAnimationIdentity{owners.at(g.owner).value, g.bindingId,
                                                 g.templateId, g.recordKind};
    };
    chart::AnimationProgramInput result;
    for (auto& row : rows.clips) {
        auto id = identity(row.identity);
        chart::AnimationClip clip{std::holds_alternative<std::string>(id)
                                      ? std::get<std::string>(id)
                                      : std::get<chart::GeneratedAnimationIdentity>(id).templateId,
                                  beat(row.duration)};
        for (auto& r : row.tracks) {
            auto ordinal = static_cast<unsigned>(r.property);
            chart::AnimationTrack track{
                static_cast<chart::AnimationProperty>(ordinal > 5 ? ordinal - 1 : ordinal)};
            for (auto& s : r.segments) {
                auto duration = chart::subtractRationalBeats(beat(s.end), beat(s.start));
                if (!duration)
                    return core::unexpected(std::move(duration.error()));
                track.segments.push_back({beat(s.start),
                                          *duration,
                                          s.startValue.value,
                                          s.endValue.value,
                                          s.startSlope,
                                          s.endSlope,
                                          {}});
            }
            clip.tracks.push_back(std::move(track));
        }
        for (auto& r : row.stepTracks) {
            chart::AnimationStepTrack track{r.property == Property::renderVisible
                                                ? chart::AnimationStepProperty::RenderVisible
                                                : chart::AnimationStepProperty::RenderMaterial};
            for (auto& s : r.steps)
                track.steps.push_back({beat(s.beat), s.value.value, {}});
            clip.stepTracks.push_back(std::move(track));
        }
        result.clips.push_back({std::move(id), std::move(clip)});
    }
    for (auto& o : rows.objects) {
        chart::ObjectAnimationProgram obj{owners.at(o.owner)};
        for (auto& l : o.layers) {
            chart::ResolvedAnimationLayer layer{identity(l.identity), l.priority, l.weight,
                                                mask(l.mask)};
            for (auto& g : l.groups) {
                chart::ResolvedBlendGroup group{
                    identity(g.identity), static_cast<chart::AnimationBlendMode>(g.mode), g.weight};
                for (auto& i : g.instances) {
                    group.instances.push_back({identity(i.identity),
                                               result.clips.at(i.clip).identity,
                                               beat(i.start),
                                               beat(i.scale),
                                               {i.iterations == 0, i.iterations},
                                               static_cast<chart::AnimationFillMode>(i.fill),
                                               i.weight,
                                               mask(i.mask)});
                }
                layer.blendGroups.push_back(std::move(group));
            }
            obj.layers.push_back(std::move(layer));
        }
        result.objects.push_back(std::move(obj));
    }
    return result;
}
} // namespace
void appendCompiledCapabilities(const gp::CompiledCapsule& compiled,
                                std::vector<std::string>& requirements) {
    requirements.emplace_back("cuexis.chart.v5");
    requirements.insert(requirements.end(), compiled.sourceCapabilityRequirements.begin(),
                        compiled.sourceCapabilityRequirements.end());
    const auto& behavior = compiled.presentation.behavior;
    const auto& animation = compiled.presentation.animation;
    if (!behavior.definitions.empty() || !behavior.bindings.empty())
        requirements.emplace_back("cuexis.behavior.event.v2");
    if (!animation.clips.empty() || !animation.objects.empty()) {
        requirements.emplace_back("cuexis.animation.clip.v2");
        requirements.emplace_back("cuexis.animation.layers.v1");
    }
    bool material = std::ranges::any_of(compiled.chart.entities, [](const auto& entity) {
        return std::ranges::any_of(entity.components, [](const auto& component) {
            return std::holds_alternative<chart::CanonicalRenderable>(component);
        });
    });
    bool visibility = false;
    const auto inspect = [&](Property property) {
        material = material || property == Property::materialOpacity ||
                   property == Property::materialTint || property == Property::renderMaterial;
        visibility = visibility || property == Property::renderVisible;
    };
    for (const auto& definition : behavior.definitions) {
        for (const auto& track : definition.eventTracks)
            inspect(track.property);
        for (const auto& track : definition.stepTracks)
            inspect(track.property);
    }
    for (const auto& clip : animation.clips) {
        for (const auto& track : clip.tracks)
            inspect(track.property);
        for (const auto& track : clip.stepTracks)
            inspect(track.property);
    }
    if (material)
        requirements.emplace_back(capabilityMaterialSnapshotV1);
    if (visibility)
        requirements.emplace_back(capabilityRenderVisibilityV1);
}

auto prepareCompiledProjection(const gp::CompiledCapsule& compiled,
                               const chart::CandidateRuntimeMetadata& metadata,
                               const SnapshotLayout& layout)
    -> core::Result<detail::PreparedProjection> {
    std::map<chart::CanonicalEntityIdentity, std::string, IdentityLess> executionIds;
    for (const auto& object : metadata.objects)
        executionIds.emplace(object.identity, object.executionId);
    std::map<std::string, std::size_t, std::less<>> targets;
    for (std::size_t i = 0; i < layout.entities.size(); ++i)
        if (layout.entities[i].mesh)
            targets.emplace(layout.entities[i].id.value, i);
    constexpr std::array phases{GameplayPhase::Tap, GameplayPhase::Head, GameplayPhase::Body,
                                GameplayPhase::Tail};
    constexpr std::array outcomes{GameplayOutcome::Hit, GameplayOutcome::Miss};
    constexpr std::array timingClasses{GameplayTimingClass::Any, GameplayTimingClass::Early,
                                       GameplayTimingClass::Exact, GameplayTimingClass::Late};
    constexpr std::array aggregations{GameplayAggregation::Any, GameplayAggregation::All,
                                      GameplayAggregation::GroupCommit};
    std::vector<GameplayFactBinding> bindings;
    bindings.reserve(compiled.resources.bindings.size());
    const auto requirements = compiled.gameplay.requirements();
    for (const auto& row : compiled.resources.bindings) {
        if (row.requirement >= requirements.size() ||
            row.target >= compiled.chart.entities.size() || row.phase >= phases.size() ||
            row.outcome >= outcomes.size() || row.timing >= timingClasses.size() ||
            row.aggregation >= aggregations.size())
            return core::unexpected(gameplayError("Invalid compiled FactBinding ordinal"));
        const auto owner = executionIds.find(compiled.chart.entities[row.target].identity);
        if (owner == executionIds.end() || !targets.contains(owner->second))
            return core::unexpected(gameplayError("Compiled FactBinding target is not renderable"));
        GameplayFactBinding binding;
        binding.bindingId = row.id;
        binding.source = detail::toPlaybackRequirement(requirements[row.requirement].identity);
        binding.phase = phases[row.phase];
        binding.outcome = outcomes[row.outcome];
        binding.timing = timingClasses[row.timing];
        binding.target = owner->second;
        binding.visible = row.visible;
        binding.start = GameplayPresentationTick{row.start};
        if (row.end)
            binding.end = GameplayPresentationTick{*row.end};
        binding.aggregation = aggregations[row.aggregation];
        binding.groupMembers = row.groupMembers;
        bindings.push_back(std::move(binding));
    }
    return detail::PresentationProjectionAdapter::prepare(bindings, std::move(targets));
}

auto bindCompiledPresentation(const gp::CompiledCapsule& compiled,
                              chart::CandidateRuntimeArtifact& lowered, PrepareArtifact& artifact,
                              core::Diagnostics& diagnostics)
    -> core::Result<animation::AnimationProgram> {
    auto& runtime = lowered.runtime;
    auto& rows = compiled.presentation;
    std::map<chart::CanonicalEntityIdentity, size_t, IdentityLess> indices;
    for (auto& object : lowered.metadata.objects)
        indices.emplace(object.identity, object.runtimeIndex);
    std::vector<chart::ChartObjectId> owners;
    std::vector<size_t> runtimeIndices;
    for (size_t i = 0; i < compiled.chart.entities.size(); ++i) {
        auto idx = indices.at(compiled.chart.entities[i].identity);
        auto& object = runtime.objects.at(idx);
        owners.push_back(object.id);
        runtimeIndices.push_back(idx);
        auto& flags = rows.scene.entities.at(i);
        object.components.element = flags.element;
        if (flags.noteBeat)
            object.components.note = chart::NoteData{beat(*flags.noteBeat)};
    }
    for (auto& def : rows.behavior.definitions) {
        runtime::detail::CompiledBehaviorTiming timing;
        for (const auto& track : def.eventTracks) {
            auto& boundaries = timing.eventTracks.emplace_back();
            for (const auto& event : track.events) {
                auto start = compiled.timing.map.beatToTime(event.start);
                auto end = compiled.timing.map.beatToTime(event.end);
                if (!start)
                    return core::unexpected(std::move(start.error()));
                if (!end)
                    return core::unexpected(std::move(end.error()));
                boundaries.emplace_back(start->value, end->value);
            }
        }
        artifact.compiledBehaviorTimings.push_back(std::move(timing));
        auto item = behavior(def, compiled.timing.map);
        if (!item)
            return core::unexpected(std::move(item.error()));
        runtime.behaviors.push_back(std::move(*item));
    }
    for (auto& b : rows.behavior.bindings)
        runtime.objects.at(runtimeIndices.at(b.owner)).components.behavior =
            chart::BehaviorReferenceData{runtime.behaviors.at(b.definition).id};
    for (auto& f : rows.scene.framings)
        artifact.framings.push_back({{f.width, f.height}, f.verticalScale});
    if (rows.scene.defaultTransform) {
        auto& transform = runtime.camera.defaultTransform.value();
        transform.rotation = rows.scene.defaultTransform->rotation;
        transform.scale = rows.scene.defaultTransform->scale;
    }
    artifact.compiledMap = compiled.timing.map;
    for (const auto& use : compiled.resources.uses)
        if (use.use == gp::ResourceUse::behaviorMaterial ||
            use.use == gp::ResourceUse::animationMaterial)
            artifact.compiledMaterials.push_back(use.assetId);
    auto input = animationInput(rows.animation, owners);
    if (!input)
        return core::unexpected(std::move(input.error()));
    auto indexed = animation::AnimationCompiler::compile(std::move(*input));
    diagnostics.append(std::move(indexed.diagnostics));
    if (!indexed.program)
        return core::unexpected(
            core::Error{"playback.animation.invalid", "Compiled animation indexing failed"});
    // Snapshot extraction resolves a dynamic material against this object's prepared closure.
    // Keep the owning program's candidates, including future iterations and finite Hold fill.
    for (const auto& object : indexed.program->objects()) {
        auto& materials = artifact.compiledObjectMaterials[object.objectId.value];
        for (const auto& layer : object.layers)
            for (const auto& group : layer.blendGroups)
                for (const auto& instance : group.instances) {
                    const auto* clip = indexed.program->findClip(instance.clipIdentity);
                    if (clip == nullptr)
                        continue; // AnimationCompiler has already validated every reference.
                    for (const auto& track : clip->clip.stepTracks)
                        for (const auto& step : track.steps)
                            if (const auto* asset = std::get_if<chart::AssetId>(&step.value))
                                materials.push_back(asset->value);
                }
        std::sort(materials.begin(), materials.end());
        materials.erase(std::unique(materials.begin(), materials.end()), materials.end());
    }
    return std::move(*indexed.program);
}
} // namespace cuexis::playback::prepare_detail
