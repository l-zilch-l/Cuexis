#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/gameplay_packed/compiled_chart_scene.hpp>
#include <cuexis/json/parse.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
auto fixture(const char* name) -> std::string {
    const auto path = std::filesystem::path{__FILE__}.parent_path().parent_path() /
                      "fixtures/chart_format_update" / name;
    std::ifstream in{path};
    REQUIRE(in);
    return {std::istreambuf_iterator<char>{in}, {}};
}
} // namespace
TEST_CASE("Chart presentation rows keep template bindings on the canonical object") {
    using namespace cuexis;
    using namespace gameplay_packed;
    auto parsed = json::parse(fixture("presentation_source.chart.json"), {1048576, 128, 65536});
    REQUIRE(parsed);
    const std::array docs{
        chart::ProjectDocument{"templates/move-y.cxt", fixture("presentation_source.cxt.json")},
        chart::ProjectDocument{"templates/core.cxt", fixture("core_module.cxt.json")}};
    const auto run = [&] {
        auto text = json::serialize(*parsed);
        REQUIRE(text);
        return compileChartScene(*text, docs, {});
    };
    auto& objects = *parsed->find("objects")->array();
    SECTION("source order and overridden alpha") {
        for (int order = 0; order < 2; ++order) {
            auto out = run();
            for (const auto& d : out.diagnostics.items()) {
                UNSCOPED_INFO(d.code() << " " << d.fieldPath() << " " << d.message());
            }
            REQUIRE(out.value);
            const auto& scene = *out.value;
            const auto& p = scene.presentation;
            const auto& b = p.behavior;
            const auto& a = p.animation;
            REQUIRE(scene.chart.entities.size() == 3);
            CHECK(std::holds_alternative<chart::GeneratedEntityIdentity>(
                scene.chart.entities.at(2).identity));
            CHECK(scene.chart.entities.at(2).parent == scene.chart.entities.at(0).identity);
            CHECK(scene.chart.timing.defaultBpm == 123);
            CHECK(scene.chart.defaultCamera.fovY == 53);
            REQUIRE(scene.chart.defaultCamera.defaultTransform);
            CHECK(scene.chart.defaultCamera.defaultTransform->scale == core::Vec3{1, 1, 1});
            REQUIRE(p.scene.framings.size() == 1);
            CHECK(p.scene.framings[0].width == 16);
            CHECK(p.scene.framings[0].height == 9);
            CHECK(p.scene.framings[0].verticalScale == 1.25);
            CHECK(std::ranges::any_of(scene.resourceUses, [](const auto& u) {
                return u.assetId == "material.step" && u.use == ResourceUse::behaviorMaterial;
            }));
            CHECK(b.definitions.at(0).stepTracks.at(0).steps.at(0).beat.denominator() == 3);
            CHECK(scene.chart.entities[1].parent == scene.chart.entities[0].identity);
            REQUIRE(p.scene.defaultTransform);
            CHECK(p.scene.defaultTransform->scale == core::Vec3{2, 3, 4});
            REQUIRE(p.scene.entities.size() == 3);
            CHECK_FALSE(p.scene.entities.at(2).element);
            REQUIRE(b.definitions.size() == 1);
            REQUIRE(b.bindings.size() == 2);
            const auto& track = b.definitions.at(0).eventTracks.at(0);
            CHECK(track.property == PresentationProperty::materialOpacity);
            CHECK(std::get<double>(track.events.at(0).startValue.value) == 128.0 / 255.0);
            CHECK(track.events.at(0).end == timing::RationalBeat::one());
            CHECK(scene.importedMaterials.at(0).id.value == "material.unused");
            REQUIRE(a.objects.size() == 2);
            REQUIRE(a.clips.size() == 3);
            for (std::uint32_t i = 0; i < 2; ++i) {
                const auto& e = scene.chart.entities.at(i);
                CHECK(std::get<chart::ExplicitEntityIdentity>(e.identity)
                          .objectId.value.ends_with(i == 0 ? "001" : "002"));
                CHECK(std::get<chart::CanonicalRenderable>(e.components.at(0)).alpha ==
                      (i == 0 ? 128 : 42));
                CHECK(p.scene.entities[i].element);
                CHECK(b.bindings[i].owner == i);
                CHECK(b.bindings[i].definition == 0);
                const auto& obj = a.objects[i];
                CHECK(obj.owner == i);
                const auto& layer = obj.layers.at(0);
                const auto& group = layer.groups.at(0);
                const auto& inst = group.instances.at(0);
                CHECK(inst.clip == i + 1);
                CHECK(layer.mask == (1u << 6));
                CHECK(inst.mask == layer.mask);
                CHECK(inst.start.numerator() == 3);
                CHECK(inst.start.denominator() == 2);
                CHECK(inst.scale.numerator() == 2);
                CHECK(inst.iterations == 2);
                CHECK(group.weight == 0.75);
                const auto& clip = a.clips.at(inst.clip);
                const auto& curve = clip.tracks.at(0).segments.at(0);
                CHECK(std::get<double>(curve.startValue.value) == 128.0 / 255.0);
                CHECK(curve.endSlope == 0.5);
                for (const auto& [identity, kind] : std::array{
                         std::pair{clip.identity, chart::GeneratedRecordKind::Clip},
                         std::pair{layer.identity, chart::GeneratedRecordKind::Layer},
                         std::pair{group.identity, chart::GeneratedRecordKind::BlendGroup},
                         std::pair{inst.identity, chart::GeneratedRecordKind::ClipInstance}}) {
                    const auto& g = std::get<GeneratedAnimationRowIdentity>(identity);
                    CHECK(g.owner == i);
                    CHECK(g.bindingId == "test.bind");
                    CHECK(g.templateId == "import.one");
                    CHECK(g.recordKind == kind);
                }
            }
            std::ranges::reverse(objects);
        }
    }
    SECTION("Core instances of the same prototype keep distinct canonical identities") {
        constexpr std::array bindings{"core.bind", "core.twin"};
        constexpr std::array parents{"019c0000-0000-5abc-8def-000000000001",
                                     "019c0000-0000-5abc-8def-000000000002"};
        auto& instances = *parsed->find("cxtInstances")->array();
        REQUIRE(instances.size() == 1);
        auto twin = instances.front();
        *twin.find("bindingId") = json::Value{bindings[1]};
        *twin.find("parent")->find("id") = json::Value{parents[1]};
        instances.push_back(std::move(twin));

        for (int order = 0; order < 2; ++order) {
            CAPTURE(order);
            auto out = run();
            for (const auto& d : out.diagnostics.items()) {
                UNSCOPED_INFO(d.code() << " " << d.fieldPath() << " " << d.message());
            }
            REQUIRE(out.value);
            const auto& entities = out.value->chart.entities;
            REQUIRE(entities.size() == 4);
            for (std::size_t i = 0; i < bindings.size(); ++i) {
                CAPTURE(bindings[i]);
                const auto& entity = entities.at(2 + i);
                const auto* id = std::get_if<chart::GeneratedEntityIdentity>(&entity.identity);
                REQUIRE(id);
                CHECK(id->chartId.value == "019c0000-0000-7abc-8def-000000000003");
                CHECK(id->bindingId == bindings[i]);
                CHECK(id->moduleId == "module.one");
                CHECK(id->exportId == "export.one");
                REQUIRE(id->path.size() == 1);
                CHECK(id->path.front().nodeId == "__direct__");
                CHECK(id->path.front().iterationIndexPlusOne == 0);
                const chart::CanonicalEntityIdentity parent =
                    chart::ExplicitEntityIdentity{chart::ChartObjectId{parents[i]}};
                CHECK(entities.at(i).identity == parent);
                CHECK(entity.parent == parent);
            }
            std::ranges::reverse(instances);
        }
    }
    SECTION("duplicate object") {
        objects.push_back(objects.front());
        const auto result = run();
        CHECK_FALSE(result.value);
        CHECK(std::ranges::any_of(result.diagnostics.items(), [](const auto& d) {
            return d.code() == "chart.object.id_duplicate";
        }));
    }
    SECTION("parent cycle") {
        auto& parent = *objects.at(0).find("parent");
        *parent.find("id") = *objects.at(0).find("id");
        auto result = run();
        CHECK_FALSE(result.value);
        CHECK(std::ranges::any_of(result.diagnostics.items(), [](const auto& d) {
            return d.code() == "chart.hierarchy.parent_cycle";
        }));
    }
    SECTION("full camera with explicit zero Euler") {
        parsed->find("camera")->object()->emplace("pitch", json::Value{0.0});
        auto result = run();
        CHECK_FALSE(result.value);
        CHECK(std::ranges::any_of(result.diagnostics.items(), [](const auto& d) {
            return std::ranges::any_of(
                d.context(), [](const auto& c) { return c.value == "source_authority_conflict"; });
        }));
    }
    SECTION("behavior overlapping events") {
        auto& events = *parsed->find("behaviors")->array()->at(0).find("events")->array();
        events.push_back(events.front());
        auto result = run();
        CHECK_FALSE(result.value);
        CHECK(std::ranges::any_of(result.diagnostics.items(), [](const auto& d) {
            return d.code() == "chart.behavior.event_start_duplicate";
        }));
    }
}
