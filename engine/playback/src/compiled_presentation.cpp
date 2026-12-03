#include "playback_session_prepare_internal.hpp"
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
    return std::move(*indexed.program);
}
} // namespace cuexis::playback::prepare_detail
