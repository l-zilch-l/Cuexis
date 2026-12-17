#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/chart/uuid.hpp>
#include <cuexis/gameplay_packed/compiled_chart_scene.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <tuple>

namespace cuexis::gameplay_packed {
namespace {
using P = PresentationProperty;
using Owners = std::map<std::string, std::uint32_t, std::less<>>;
using Uses = std::set<std::pair<std::string, ResourceUse>>;

// Chart beats already satisfy the identical reduced positive-denominator invariant.
auto beat(chart::RationalBeat value) {
    return *timing::RationalBeat::create(value.numerator(), value.denominator());
}
void error(core::Diagnostics& diagnostics, std::string code, std::string path,
           std::string message) {
    diagnostics.add(core::Diagnostic{core::DiagnosticSeverity::Error, std::move(code),
                                     std::move(message), std::move(path)});
}
auto property(chart::AnimationProperty p) -> P {
    constexpr std::array table{P::transformPositionX, P::transformPositionY, P::transformPositionZ,
                               P::transformRotation,  P::transformScale,     P::materialOpacity,
                               P::materialTint};
    return table[static_cast<unsigned>(p)];
}
auto stepProperty(bool visible) -> P {
    return visible ? P::renderVisible : P::renderMaterial;
}
auto mask(const chart::PropertyMask& mask) -> std::uint16_t {
    // The v5 reader expands author prefixes before translating render.alpha to opacity.
    constexpr std::array<std::string_view, 10> names{"transform.position.x", "transform.position.y",
                                                     "transform.position.z", "transform.rotation",
                                                     "transform.scale",      "",
                                                     "material.opacity",     "material.tint",
                                                     "render.visible",       "render.material"};
    std::uint16_t bits = 0;
    for (const auto& name : mask.properties) {
        const auto it = std::ranges::find(names, name);
        if (it != names.end()) {
            bits |= static_cast<std::uint16_t>(1u << (it - names.begin()));
        }
    }
    return bits;
}
auto identity(const chart::AnimationRecordIdentity& id, const Owners& owners)
    -> AnimationRowIdentity {
    if (const auto* explicitId = std::get_if<std::string>(&id)) {
        return *explicitId;
    }
    const auto& g = std::get<chart::GeneratedAnimationIdentity>(id);
    return GeneratedAnimationRowIdentity{owners.at(g.objectId), g.bindingId, g.templateId,
                                         g.recordKind};
}
void collectMaterial(const chart::BehaviorStepValue& value, ResourceUse kind, Uses& uses) {
    if (auto* asset = std::get_if<chart::AssetId>(&value)) {
        uses.emplace(asset->value, kind);
    }
}
auto lowerAnimation(const chart::AnimationProgramInput& input, const Owners& owners, Uses& uses,
                    core::Diagnostics& diagnostics) -> AnimationRows {
    AnimationRows result;
    std::map<chart::AnimationRecordIdentity, std::uint32_t> indices;
    for (const auto& item : input.clips) {
        indices.emplace(item.identity, static_cast<std::uint32_t>(result.clips.size()));
        AnimationClipRow clip{
            identity(item.identity, owners), beat(item.clip.durationBeats), {}, {}};
        for (const auto& t : item.clip.tracks) {
            AnimationCurveTrackRow track{property(t.property), {}};
            for (const auto& s : t.segments) {
                const auto end = chart::addRationalBeats(s.startBeat, s.durationBeats);
                if (!end) {
                    error(diagnostics, std::string{end.error().code()}, s.fieldPath,
                          std::string{end.error().message()});
                    return {};
                }
                track.segments.push_back({beat(s.startBeat),
                                          beat(*end),
                                          {s.startValue},
                                          {s.endValue},
                                          s.startSlope,
                                          s.endSlope});
            }
            clip.tracks.push_back(std::move(track));
        }
        for (const auto& t : item.clip.stepTracks) {
            AnimationStepTrackRow track{
                stepProperty(t.property == chart::AnimationStepProperty::RenderVisible), {}};
            for (const auto& s : t.steps) {
                track.steps.push_back({beat(s.beat), {s.value}});
                collectMaterial(s.value, ResourceUse::animationMaterial, uses);
            }
            clip.stepTracks.push_back(std::move(track));
        }
        std::ranges::sort(clip.tracks, {}, &AnimationCurveTrackRow::property);
        std::ranges::sort(clip.stepTracks, {}, &AnimationStepTrackRow::property);
        result.clips.push_back(std::move(clip));
    }
    std::set<chart::AnimationRecordIdentity> instances;
    for (const auto& o : input.objects) {
        AnimationObjectProgramRow object{owners.at(o.objectId.value), {}};
        for (const auto& l : o.layers) {
            AnimationLayerRow layer{
                identity(l.identity, owners), l.priority, l.weight, mask(l.propertyMask), {}};
            for (const auto& g : l.blendGroups) {
                AnimationBlendGroupRow group{
                    identity(g.identity, owners), static_cast<std::uint8_t>(g.mode), g.weight, {}};
                for (const auto& i : g.instances) {
                    if (!instances.emplace(i.identity).second) {
                        error(diagnostics, "chart.animation.clip_invalid",
                              "$/objects/" + o.objectId.value,
                              "Clip instance identity repeats across object programs");
                        return {};
                    }
                    group.instances.push_back(
                        {identity(i.identity, owners), indices.at(i.clipIdentity),
                         beat(i.startBeat), beat(i.durationScale),
                         static_cast<std::uint16_t>(i.iterations.infinite ? 0 : i.iterations.count),
                         static_cast<std::uint8_t>(i.fillMode), i.weight, mask(i.propertyMask)});
                }
                layer.groups.push_back(std::move(group));
            }
            object.layers.push_back(std::move(layer));
        }
        result.objects.push_back(std::move(object));
    }
    return result;
}

auto definition(const chart::ChartBehavior& b, Uses& uses, core::Diagnostics& diagnostics)
    -> BehaviorDefinitionRow {
    BehaviorDefinitionRow def{b.id.value, 2, {}, {}, {}};
    std::map<P, std::vector<BehaviorEventRow>> events;
    std::map<P, std::vector<BehaviorStepRow>> steps;
    for (const auto& e : b.events) {
        auto end = chart::addRationalBeats(e.startBeat, e.durationBeats);
        if (!end) {
            error(diagnostics, std::string{end.error().code()}, "$/behaviors/" + b.id.value,
                  std::string{end.error().message()});
            return def;
        }
        events[static_cast<P>(e.property)].push_back({beat(e.startBeat),
                                                      beat(*end),
                                                      {e.startValue},
                                                      {e.endValue},
                                                      e.startSlope,
                                                      e.endSlope});
    }
    for (const auto& e : b.stepEvents) {
        steps[stepProperty(e.property == chart::BehaviorStepProperty::RenderVisible)].push_back(
            {beat(e.beat), {e.value}});
        collectMaterial(e.value, ResourceUse::behaviorMaterial, uses);
    }
    for (auto& [p, rows] : events) {
        std::ranges::sort(rows, {}, &BehaviorEventRow::start);
        def.eventTracks.push_back({p, std::move(rows)});
    }
    for (auto& [p, rows] : steps) {
        std::ranges::sort(rows, {}, &BehaviorStepRow::beat);
        def.stepTracks.push_back({p, std::move(rows)});
    }
    return def;
}
auto supports(const chart::ObjectComponents& object, P property) -> bool {
    if (property <= P::transformScale) {
        return object.transform.has_value();
    }
    if (property == P::cameraFovY) {
        return object.camera.has_value();
    }
    return object.renderable.has_value();
}
} // namespace

auto compileChartScene(std::string_view text, std::span<const chart::ProjectDocument> documents,
                       const chart::ChartLimits& limits) -> CompiledChartSceneResult {
    auto loaded = chart::compileChartV5Source(text, documents, limits);
    auto& diagnostics = loaded.diagnostics;
    const auto reject = [&] {
        diagnostics.sortDeterministically();
        return CompiledChartSceneResult{std::nullopt, std::move(diagnostics)};
    };
    if (!loaded.value) {
        return reject();
    }
    auto& input = *loaded.value;
    auto& source = input.source;
    CompiledChartScene result;
    auto& scene = result.chart;
    auto& presentation = result.presentation;
    scene.chartId = {source.chartId};
    scene.defaultCamera = source.camera;
    if (source.camera.defaultTransform) {
        const auto& tr = *source.camera.defaultTransform;
        presentation.scene.defaultTransform = SceneDefaultTransform{tr.rotation, tr.scale};
        scene.defaultCamera.defaultTransform =
            chart::TransformData{tr.position, core::Quat{0, 0, 0, 1}, core::Vec3{1, 1, 1}};
    }
    for (const auto& f : source.normalizedFramings) {
        presentation.scene.framings.push_back({f.width, f.height, f.verticalScale});
    }
    scene.timing.offsetMs = source.timing.offsetMs;
    scene.timing.defaultBpm = source.timing.defaultBpm;
    for (const auto& t : source.timing.tempoEvents) {
        scene.timing.tempoEvents.push_back(
            {t.startBeat, t.durationBeats, t.startBpm, t.endBpm, t.startSlope, t.endSlope});
    }
    for (const auto& s : source.timing.stops) {
        scene.timing.stops.push_back({s.beat, s.durationMs});
    }
    Uses uses;
    if (source.audio) {
        scene.mainMusic = source.audio->mainMusic;
        uses.emplace(scene.mainMusic->value, ResourceUse::mainMusic);
    }
    std::map<std::string, std::uint8_t> alpha;
    for (const auto& r : source.staticRenderables) {
        alpha.emplace(r.ownerId, r.alpha);
    }
    std::map<std::string, std::uint32_t> definitions;
    for (const auto& b : source.behaviors) {
        presentation.behavior.definitions.push_back(definition(b, uses, diagnostics));
    }
    std::ranges::sort(presentation.behavior.definitions, {}, &BehaviorDefinitionRow::id);
    for (const auto& d : presentation.behavior.definitions) {
        definitions.emplace(d.id, static_cast<std::uint32_t>(definitions.size()));
    }
    Owners owners;
    // Explicit UUID text is canonical lowercase and has fixed separators: the ordering is
    // exactly the lexicographic order of its 16 full-E bytes.
    std::vector<const chart::ChartObject*> objects;
    for (const auto& obj : source.objects) {
        objects.push_back(&obj);
    }
    std::ranges::sort(objects, {}, [](auto* obj) { return std::string_view{obj->id.value}; });
    for (const auto* obj : objects) {
        if ((!chart::isUuidV7(obj->id.value) && !chart::isUuidV5(obj->id.value)) ||
            !owners.emplace(obj->id.value, static_cast<std::uint32_t>(owners.size())).second) {
            error(diagnostics, "chart.object.id_duplicate", "$/objects",
                  "Invalid or duplicate explicit object ID");
            return reject();
        }
    }
    std::vector<std::optional<std::uint32_t>> parents;
    for (const auto* object : objects) {
        const auto& obj = *object;
        auto& e = scene.entities.emplace_back();
        e.identity = chart::ExplicitEntityIdentity{obj.id};
        parents.emplace_back();
        if (obj.parent) {
            auto parent = owners.find(obj.parent->value);
            if (parent == owners.end()) {
                error(diagnostics, "chart.hierarchy.parent_missing", "$/objects/" + obj.id.value,
                      "Parent object is missing");
                return reject();
            }
            parents.back() = parent->second;
            e.parent = chart::ExplicitEntityIdentity{*obj.parent};
        }
        const auto& c = obj.components;
        if (c.transform) {
            const auto& t = *c.transform;
            e.components.emplace_back(chart::CanonicalTransform{t.position, t.rotation, t.scale});
        }
        if (c.renderable) {
            const auto& r = *c.renderable;
            e.components.emplace_back(
                chart::CanonicalRenderable{r.mesh, r.material, alpha.at(obj.id.value)});
            uses.emplace(r.mesh.value, ResourceUse::mesh);
            uses.emplace(r.material.value, ResourceUse::materialStatic);
        }
        if (c.camera) {
            const auto& cam = *c.camera;
            e.components.emplace_back(
                chart::CanonicalCamera{cam.type, cam.fovY, cam.nearPlane, cam.farPlane});
        }
        auto& flags = presentation.scene.entities.emplace_back();
        flags.element = c.element;
        if (c.note && c.note->beat) {
            flags.noteBeat = beat(*c.note->beat);
        }
        if (c.behavior) {
            auto it = definitions.find(c.behavior->behavior.value);
            if (it == definitions.end()) {
                error(diagnostics, "chart.reference.behavior_missing", "$/objects/" + obj.id.value,
                      "Behavior definition missing");
                return reject();
            }
            const auto& d = presentation.behavior.definitions[it->second];
            const auto valid = [&](const auto& track) { return supports(c, track.property); };
            if (!std::ranges::all_of(d.eventTracks, valid) ||
                !std::ranges::all_of(d.stepTracks, valid)) {
                error(diagnostics, "chart.behavior.invalid_target", "$/objects/" + obj.id.value,
                      "Behavior requires a missing object component");
                return reject();
            }
            presentation.behavior.bindings.push_back({owners.at(obj.id.value), it->second});
        }
    }
    std::vector<unsigned char> visited(parents.size());
    for (std::size_t i = 0; i < parents.size(); ++i) {
        std::optional<std::size_t> at = i;
        while (at && visited[*at] == 0) {
            visited[*at] = 1;
            at = parents[*at];
        }
        if (at && visited[*at] == 1) {
            error(diagnostics, "chart.hierarchy.parent_cycle", "$/objects",
                  "Parent references form a cycle");
            return reject();
        }
        at = i;
        while (at && visited[*at] == 1) {
            visited[*at] = 2;
            at = parents[*at];
        }
    }
    for (auto& entity : input.generatedEntities) {
        scene.entities.push_back(std::move(entity));
        presentation.scene.entities.emplace_back();
    }
    presentation.animation = lowerAnimation(input.animation, owners, uses, diagnostics);
    if (diagnostics.hasErrors()) {
        return reject();
    }
    for (const auto& [id, use] : uses) {
        result.resourceUses.push_back({id, use});
        if (use <= ResourceUse::materialStatic) {
            scene.resourceClosure.resources.push_back(
                {chart::AssetId{id}, static_cast<chart::CanonicalResourceUseKind>(use)});
        }
    }
    result.importedMaterials = std::move(input.importedMaterials);
    result.source = std::move(source);
    return {std::move(result), std::move(diagnostics)};
}
} // namespace cuexis::gameplay_packed
