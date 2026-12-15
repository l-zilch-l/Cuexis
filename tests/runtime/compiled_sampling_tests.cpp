#include <cuexis/animation/animation_compiler.hpp>
#include <cuexis/chart/animation_program_input.hpp>
#include <cuexis/chart/chart_runtime.hpp>
#include <cuexis/chart/rational_beat.hpp>
#include <cuexis/runtime/compiled_sampling.hpp>
#include <cuexis/runtime/runtime_session.hpp>
#include <cuexis/timing/timing_map.hpp>

#include <cuexis/assets/asset_database.hpp>
#include <cuexis/assets/resource_manager.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using cuexis::animation::AnimationProgram;
using cuexis::chart::ChartRuntime;
using cuexis::chart::RationalBeat;
using cuexis::chart::RuntimeBehavior;
using cuexis::chart::RuntimeEventTrack;
using cuexis::chart::RuntimeStepTrack;
using cuexis::runtime::detail::CompiledBehaviorTiming;
using cuexis::runtime::detail::CompiledSamplingAccess;

[[nodiscard]] auto chartBeat(std::int64_t numerator, std::int64_t denominator = 1) -> RationalBeat {
    auto value = RationalBeat::create(numerator, denominator);
    REQUIRE(value.has_value());
    return *value;
}

[[nodiscard]] auto timingBeat(std::int64_t numerator, std::int64_t denominator = 1)
    -> cuexis::timing::RationalBeat {
    auto value = cuexis::timing::RationalBeat::create(numerator, denominator);
    REQUIRE(value.has_value());
    return *value;
}

[[nodiscard]] auto chartTiming(std::vector<cuexis::chart::TimingStop> stops = {})
    -> cuexis::chart::TimingMap {
    const std::vector<cuexis::chart::TempoEvent> tempos;
    auto map = cuexis::chart::TimingMap::create(120.0, 0.0,
                                                std::span<const cuexis::chart::TempoEvent>{tempos},
                                                std::span<const cuexis::chart::TimingStop>{stops});
    REQUIRE(map.has_value());
    return std::move(*map);
}

[[nodiscard]] auto compiledTiming(std::vector<cuexis::timing::RationalBeat> anchors = {},
                                  std::vector<cuexis::timing::Stop> stops = {})
    -> cuexis::timing::TimingMap {
    const std::vector<cuexis::timing::TempoEvent> tempos;
    auto map = cuexis::timing::TimingMap::compile(
        cuexis::timing::TimingSourceView{120.0, std::span<const cuexis::timing::TempoEvent>{tempos},
                                         std::span<const cuexis::timing::Stop>{stops}},
        std::span<const cuexis::timing::RationalBeat>{anchors});
    REQUIRE(map.has_value());
    return std::move(*map);
}

[[nodiscard]] auto baseComponents() -> cuexis::chart::ObjectComponents {
    cuexis::chart::ObjectComponents components;
    components.transform = cuexis::chart::TransformData{};
    components.camera = cuexis::chart::CameraComponentData{};
    return components;
}

[[nodiscard]] auto singleObjectRuntime(cuexis::chart::ObjectComponents components,
                                       std::vector<RuntimeBehavior> behaviors = {},
                                       std::vector<cuexis::chart::TimingStop> stops = {})
    -> ChartRuntime {
    return ChartRuntime{
        .chartId = {"chart.compiled.sampling"},
        .timingMap = chartTiming(std::move(stops)),
        .camera = cuexis::chart::CameraData{},
        .behaviors = std::move(behaviors),
        .objects = {{.id = {"object"},
                     .parentIndex = std::nullopt,
                     .components = std::move(components)}},
        .version = 3,
    };
}

[[nodiscard]] auto eventBehavior(std::string id, double endBeat) -> RuntimeBehavior {
    RuntimeEventTrack track{
        .property = cuexis::chart::BehaviorProperty::TransformPositionX,
        .events = {{.startBeat = 0.0, .endBeat = endBeat, .startValue = 0.0, .endValue = 1.0}},
    };
    return RuntimeBehavior{
        .id = {std::move(id)},
        .type = "behavior.event",
        .version = 1,
        .eventTracks = {std::move(track)},
    };
}

[[nodiscard]] auto keyframeBehavior(std::vector<double> chartTimes) -> RuntimeBehavior {
    std::vector<cuexis::chart::RuntimeKey> keys;
    keys.reserve(chartTimes.size());
    for (const auto chartTimeMs : chartTimes)
        keys.push_back({.chartTimeMs = chartTimeMs, .value = chartTimeMs});
    return RuntimeBehavior{
        .id = {"keys"},
        .type = "behavior.transform.keyframe",
        .version = 1,
        .tracks = {{.property = cuexis::chart::BehaviorProperty::TransformPositionX,
                    .keys = std::move(keys)}},
    };
}

[[nodiscard]] auto stepBehavior() -> RuntimeBehavior {
    RuntimeStepTrack track{
        .property = cuexis::chart::BehaviorStepProperty::RenderVisible,
        .events = {{.beat = 1.0, .value = true},
                   {.beat = 3.0, .value = false},
                   {.beat = 5.0, .value = true}},
    };
    return RuntimeBehavior{
        .id = {"steps"},
        .type = "behavior.event",
        .version = 1,
        .stepTracks = {std::move(track)},
    };
}

[[nodiscard]] auto
animationProgram(bool infinite = false, double layerWeight = 1.0,
                 std::vector<std::string> layerMask = {"transform.position.x"},
                 std::vector<std::string> instanceMask = {"transform.position.x"},
                 cuexis::chart::AnimationFillMode fill = cuexis::chart::AnimationFillMode::None,
                 bool equalEndpoints = false) -> AnimationProgram {
    cuexis::chart::AnimationProgramInput input;
    cuexis::chart::AnimationClip clip{
        .id = "clip",
        .durationBeats = chartBeat(2),
        .tracks = {{.property = cuexis::chart::AnimationProperty::TransformPositionX,
                    .segments = {{.startBeat = chartBeat(0),
                                  .durationBeats = chartBeat(2),
                                  .startValue = 0.0,
                                  .endValue = equalEndpoints ? 0.0 : 1.0,
                                  .startSlope = equalEndpoints ? 1.0 : 0.0,
                                  .endSlope = equalEndpoints ? -1.0 : 0.0}}}},
    };
    input.clips.push_back({.identity = "clip", .clip = std::move(clip)});

    cuexis::chart::ResolvedClipInstance instance{
        .identity = "instance",
        .clipIdentity = "clip",
        .startBeat = chartBeat(1),
        .durationScale = chartBeat(2),
        .iterations = {.infinite = infinite, .count = 2},
        .fillMode = fill,
        .weight = 1.0,
        .propertyMask = {.properties = std::move(instanceMask)},
    };
    cuexis::chart::ResolvedBlendGroup group{
        .identity = "group",
        .mode = cuexis::chart::AnimationBlendMode::Override,
        .weight = 1.0,
        .instances = {std::move(instance)},
    };
    cuexis::chart::ResolvedAnimationLayer layer{
        .identity = "layer",
        .priority = 10,
        .weight = layerWeight,
        .propertyMask = {.properties = std::move(layerMask)},
        .blendGroups = {std::move(group)},
    };
    cuexis::chart::ObjectAnimationProgram object{
        .objectId = {"object"},
        .layers = {std::move(layer)},
    };
    input.objects.push_back(std::move(object));

    auto compiled = cuexis::animation::AnimationCompiler::compile(std::move(input));
    REQUIRE(compiled.hasValue());
    return std::move(*compiled.program);
}

[[nodiscard]] auto resourceDatabase() -> cuexis::assets::AssetDatabase {
    const auto root =
        std::filesystem::path{CUEXIS_TEST_SOURCE_DIR} / "tests" / "fixtures" / "stage1b_project";
    cuexis::assets::AssetDatabaseInput input;
    input.roots.push_back(cuexis::assets::AssetRootIndex{
        .root = {.id = "main", .path = root},
        .index =
            {
                .format = "cuexis.asset-index",
                .version = 1,
                .assets =
                    {
                        {.id = {"material.basic"},
                         .type = cuexis::assets::AssetType::Material,
                         .source = "assets/materials/basic.material.bin",
                         .dependencies = {{"texture.white"}}},
                        {.id = {"mesh.note"},
                         .type = cuexis::assets::AssetType::Mesh,
                         .source = "assets/meshes/note.mesh.bin",
                         .dependencies = {}},
                        {.id = {"texture.white"},
                         .type = cuexis::assets::AssetType::Texture,
                         .source = "assets/textures/white.texture.bin",
                         .dependencies = {}},
                    },
            },
    });
    auto database = cuexis::assets::AssetDatabase::create(input);
    if (!database) {
        throw std::logic_error{"The compiled-sampling asset database fixture is invalid"};
    }
    return std::move(database).value();
}

[[nodiscard]] auto readEnd(cuexis::runtime::PreparedRuntimeSession& prepared,
                           std::span<const CompiledBehaviorTiming> timings)
    -> std::optional<double> {
    auto bound = CompiledSamplingAccess::bind(prepared, timings);
    REQUIRE(bound.has_value());
    auto end = CompiledSamplingAccess::presentationEndMs(prepared);
    REQUIRE(end.has_value());
    return *end;
}

} // namespace

TEST_CASE(
    "CompiledSamplingAccess::presentationEndMs reports empty, static, and unbound content as zero",
    "[runtime][compiled][presentation][tail]") {
    using cuexis::runtime::RuntimeSession;

    SECTION("empty") {
        RuntimeSession session;
        auto prepared = session.prepare(singleObjectRuntime(baseComponents()), AnimationProgram{},
                                        compiledTiming(), std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, {});
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(0.0));
    }

    SECTION("static keyframe") {
        auto components = baseComponents();
        components.behavior = cuexis::chart::BehaviorReferenceData{{"keys"}};
        RuntimeSession session;
        auto prepared = session.prepare(
            singleObjectRuntime(std::move(components), {keyframeBehavior({5000.0})}),
            AnimationProgram{}, compiledTiming(), std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        std::vector<CompiledBehaviorTiming> timings(1);
        const auto end = readEnd(*prepared.prepared, timings);
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(0.0));
    }

    SECTION("unbound event declaration") {
        const auto map = compiledTiming({timingBeat(10)});
        auto endTick = map.beatToTime(timingBeat(10));
        REQUIRE(endTick.has_value());
        std::vector<CompiledBehaviorTiming> timings(1);
        timings[0].eventTracks.push_back({{0, endTick->value}});

        RuntimeSession session;
        auto prepared =
            session.prepare(singleObjectRuntime(baseComponents(), {eventBehavior("unbound", 10.0)}),
                            AnimationProgram{}, map, std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, timings);
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(0.0));
    }
}

TEST_CASE(
    "CompiledSamplingAccess::presentationEndMs uses bound continuous and step endings with Stop",
    "[runtime][compiled][presentation][tail][stop]") {
    using cuexis::runtime::RuntimeSession;

    SECTION("bound continuous behavior") {
        auto components = baseComponents();
        components.behavior = cuexis::chart::BehaviorReferenceData{{"events"}};
        const auto map =
            compiledTiming({timingBeat(4)}, {{.beat = timingBeat(2), .durationMs = 250.0}});
        auto startTick = map.beatToTime(timingBeat(0));
        auto endTick = map.beatToTime(timingBeat(4));
        REQUIRE(startTick.has_value());
        REQUIRE(endTick.has_value());
        std::vector<CompiledBehaviorTiming> timings(1);
        timings[0].eventTracks.push_back({{startTick->value, endTick->value}});

        RuntimeSession session;
        auto prepared = session.prepare(
            singleObjectRuntime(std::move(components), {eventBehavior("events", 4.0)}),
            AnimationProgram{}, map, std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, timings);
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(2250.0));
    }

    SECTION("last step event") {
        auto components = baseComponents();
        components.renderable = cuexis::chart::RenderableData{
            .mesh = {"mesh.note"},
            .material = {"material.basic"},
        };
        components.behavior = cuexis::chart::BehaviorReferenceData{{"steps"}};
        const auto map =
            compiledTiming({timingBeat(5)}, {{.beat = timingBeat(2), .durationMs = 250.0}});
        auto chart = singleObjectRuntime(std::move(components), {stepBehavior()});
        REQUIRE(chart.behaviors[0].stepTracks.size() == 1);
        for (const auto beat : {1.0, 3.0, 5.0}) {
            auto tick = map.beatToTime(timingBeat(static_cast<std::int64_t>(beat)));
            REQUIRE(tick.has_value());
            chart.behaviors[0].stepTracks[0].savedTicks.push_back(tick->value);
        }

        cuexis::assets::ResourceManager resources{resourceDatabase()};
        RuntimeSession session{resources};
        auto prepared = session.prepare(std::move(chart), AnimationProgram{}, map,
                                        std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        std::vector<CompiledBehaviorTiming> timings(1);
        const auto end = readEnd(*prepared.prepared, timings);
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(2750.0));
    }
}

TEST_CASE("CompiledSamplingAccess::presentationEndMs applies finite animation scale and iterations",
          "[runtime][compiled][presentation][tail][animation]") {
    using cuexis::runtime::RuntimeSession;

    const auto map =
        compiledTiming({timingBeat(9)}, {{.beat = timingBeat(2), .durationMs = 250.0}});
    RuntimeSession session;
    auto prepared = session.prepare(singleObjectRuntime(baseComponents()), animationProgram(), map,
                                    std::span<const std::string>{});
    REQUIRE(prepared.hasValue());
    const auto end = readEnd(*prepared.prepared, {});
    REQUIRE(end.has_value());
    CHECK(*end == Catch::Approx(4750.0));
}

TEST_CASE("CompiledSamplingAccess::presentationEndMs ignores masked and zero-weight animation",
          "[runtime][compiled][presentation][tail][animation]") {
    using cuexis::runtime::RuntimeSession;

    SECTION("masked") {
        RuntimeSession session;
        auto prepared = session.prepare(
            singleObjectRuntime(baseComponents()),
            animationProgram(false, 1.0, {"transform.position.y"}, {"transform.position.x"}),
            compiledTiming({timingBeat(9)}), std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, {});
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(0.0));
    }

    SECTION("zero layer weight") {
        RuntimeSession session;
        auto prepared =
            session.prepare(singleObjectRuntime(baseComponents()), animationProgram(false, 0.0),
                            compiledTiming({timingBeat(9)}), std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, {});
        REQUIRE(end.has_value());
        CHECK(*end == Catch::Approx(0.0));
    }
}

TEST_CASE(
    "CompiledSamplingAccess::presentationEndMs returns nullopt for a valid infinite animation",
    "[runtime][compiled][presentation][tail][animation]") {
    using cuexis::runtime::RuntimeSession;

    RuntimeSession session;
    auto prepared = session.prepare(singleObjectRuntime(baseComponents()), animationProgram(true),
                                    compiledTiming(), std::span<const std::string>{});
    REQUIRE(prepared.hasValue());
    const auto end = readEnd(*prepared.prepared, {});
    CHECK_FALSE(end.has_value());
}

TEST_CASE("CompiledSamplingAccess::presentationEndMs keeps finite Hold at the instance end",
          "[runtime][compiled][presentation][tail][animation]") {
    using cuexis::runtime::RuntimeSession;
    const auto map =
        compiledTiming({timingBeat(9)}, {{.beat = timingBeat(2), .durationMs = 250.0}});

    const auto endForFillMode = [&](cuexis::chart::AnimationFillMode fillMode) {
        RuntimeSession session;
        auto prepared = session.prepare(singleObjectRuntime(baseComponents()),
                                        animationProgram(false, 1.0, {"transform.position.x"},
                                                         {"transform.position.x"}, fillMode),
                                        map, std::span<const std::string>{});
        REQUIRE(prepared.hasValue());
        const auto end = readEnd(*prepared.prepared, {});
        REQUIRE(end.has_value());
        return *end;
    };

    const auto noneEnd = endForFillMode(cuexis::chart::AnimationFillMode::None);
    const auto holdEnd = endForFillMode(cuexis::chart::AnimationFillMode::Hold);
    CHECK(noneEnd == Catch::Approx(4750.0));
    CHECK(holdEnd == Catch::Approx(4750.0));
    CHECK(holdEnd == Catch::Approx(noneEnd));
}

TEST_CASE("CompiledSamplingAccess::presentationEndMs counts equal-endpoint finite curves",
          "[runtime][compiled][presentation][tail][animation]") {
    using cuexis::runtime::RuntimeSession;
    const auto map =
        compiledTiming({timingBeat(9)}, {{.beat = timingBeat(2), .durationMs = 250.0}});
    RuntimeSession session;
    auto prepared = session.prepare(
        singleObjectRuntime(baseComponents()),
        // Equal endpoints are non-static when the explicit curve has non-zero tangents.
        animationProgram(false, 1.0, {"transform.position.x"}, {"transform.position.x"},
                         cuexis::chart::AnimationFillMode::None, true),
        map, std::span<const std::string>{});
    REQUIRE(prepared.hasValue());
    const auto end = readEnd(*prepared.prepared, {});
    REQUIRE(end.has_value());
    CHECK(*end == Catch::Approx(4750.0));
}

TEST_CASE("CompiledSamplingAccess::presentationEndMs treats identical multi-key behavior as static",
          "[runtime][compiled][presentation][tail][behavior]") {
    using cuexis::runtime::RuntimeSession;
    auto components = baseComponents();
    components.behavior = cuexis::chart::BehaviorReferenceData{{"keys"}};
    auto same = keyframeBehavior({1000.0, 2000.0, 3000.0});
    for (auto& key : same.tracks[0].keys)
        key.value = 7.0;
    RuntimeSession session;
    auto prepared =
        session.prepare(singleObjectRuntime(std::move(components), {std::move(same)}),
                        AnimationProgram{}, compiledTiming(), std::span<const std::string>{});
    REQUIRE(prepared.hasValue());
    std::vector<CompiledBehaviorTiming> timings(1);
    const auto end = readEnd(*prepared.prepared, timings);
    REQUIRE(end.has_value());
    CHECK(*end == Catch::Approx(0.0));
}
