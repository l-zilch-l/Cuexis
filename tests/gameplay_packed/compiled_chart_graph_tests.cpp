#include <catch2/catch_test_macros.hpp>
#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/gameplay_packed/chart_beat_gameplay.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/gameplay_packed/compiled_chart_scene.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <cuexis/json/parse.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

#include <cuexis/gameplay_packed/compiled_chart_graph.hpp>
namespace {
auto fixture(std::string_view name) -> std::string {
    auto path = std::filesystem::path{__FILE__}.parent_path().parent_path() /
                "fixtures/chart_format_update" / name;
    std::ifstream input{path};
    REQUIRE(input);
    return {std::istreambuf_iterator<char>{input}, {}};
}
auto parse(std::string_view name) -> cuexis::json::Value {
    auto parsed = cuexis::json::parse(fixture(name), {1U << 20, 128, 1U << 16});
    REQUIRE(parsed);
    return std::move(*parsed);
}
} // namespace
TEST_CASE("Source resolves explicit and twin Core requirement owners before finalization") {
    using namespace cuexis;
    namespace gp = gameplay_packed;
    auto chartJson = parse("presentation_source.chart.json");
    auto game = parse("graph_explicit.gameplay.json");
    auto module = parse("core_module.cxt.json");
    bool twins = false;
    std::string reason, fieldPath;
    SECTION("explicit second entity") {}
    SECTION("unknown explicit UUID") {
        *game.find("requirements")->array()->front().find("identity")->find("invocationId") =
            json::Value{"missing"};
        reason = "dangling_reference";
    }
    SECTION("two invocations sharing one prototype and one document") {
        twins = true;
        module = parse("graph_twins.cxt.json");
        *game.find("sourceDocumentId") = json::Value{"doc.chart"};
        for (auto key :
             {"graceInputs", "declarations", "resources", "relations", "solverProfiles",
              "factBindings", "judgementDomains", "declaredFeatures", "declaredCapabilities",
              "namedGraceDurations", "patternDefinitions", "measureDefinitions"})
            game.find("common")->find(key)->array()->clear();
        game.find("requirements")->array()->clear();
        game.find("rankAssignment")->find("rows")->array()->clear();
        auto& invocations = *chartJson.find("cxtInstances")->array();
        auto twin = invocations.front();
        *twin.find("bindingId") = json::Value{"core.twin"};
        *twin.find("startBeat")->find("numerator") = json::Value{std::int64_t{2}};
        invocations.push_back(std::move(twin));
        SECTION("two distinct absolute beats") {}
        SECTION("other module emission path") {
            auto& first = module.find("extensions")
                              ->find("cuexis.gameplay.v3")
                              ->find("requirements")
                              ->array()
                              ->front();
            *first.find("identity")->find("emissionPath")->array()->front().find("nodeId") =
                json::Value{"alien"};
            reason = "dangling_reference";
        }
        SECTION("different authored execution profile") {
            *module.find("extensions")
                 ->find("cuexis.gameplay.v3")
                 ->find("common")
                 ->find("executionProfile") = json::Value{"gameplay.execution.t4-k4.rpa.v1"};
            reason = "binding_conflict";
            fieldPath = "/gameplay/common";
        }
        SECTION("different authored normalization profile") {
            *module.find("extensions")
                 ->find("cuexis.gameplay.v3")
                 ->find("common")
                 ->find("normalizationProfileToken") = json::Value{"normalization.other"};
            reason = "binding_conflict";
            fieldPath = "/gameplay/common";
        }
        SECTION("different graph-wide policy") {
            *module.find("extensions")
                 ->find("cuexis.gameplay.v3")
                 ->find("common")
                 ->find("latePolicy")
                 ->find("maxQueueHop")
                 ->find("value") = json::Value{"7"};
            reason = "binding_conflict";
        }
    }
    *chartJson.find("gameplay") = std::move(game);
    auto text = json::serialize(chartJson), mod = json::serialize(module);
    REQUIRE(text);
    REQUIRE(mod);
    const std::array documents{
        chart::ProjectDocument{"templates/move-y.cxt", fixture("presentation_source.cxt.json")},
        chart::ProjectDocument{"templates/core.cxt", *mod}};
    auto compiledScene = gp::compileChartScene(*text, documents, {});
    for (const auto& d : compiledScene.diagnostics.items())
        UNSCOPED_INFO(d.code() << " " << d.fieldPath() << " " << d.message());
    REQUIRE(compiledScene.value);
    auto bound = gp::bindChartGraph(*compiledScene.value);
    if (!reason.empty()) {
        REQUIRE_FALSE(bound);
        CHECK(std::ranges::any_of(bound.error().context(), [&](const auto& c) {
            return c.key == "reason" && c.value == reason;
        }));
        if (!fieldPath.empty()) {
            CHECK(std::ranges::any_of(bound.error().context(), [&](const auto& c) {
                return c.key == "fieldPath" && c.value == fieldPath;
            }));
        }
        return;
    }
    if (!bound)
        FAIL(bound.error().code() << " " << bound.error().message());
    REQUIRE(bound->placements.size() == (twins ? 2 : 1));
    REQUIRE(bound->sources.size() == (twins ? 2 : 1));
    REQUIRE(bound->owners.size() == bound->placements.size());
    CHECK(bound->sources[twins ? 1 : 0].document.judgementDomains.size() == 1);
    CHECK(bound->sources[twins ? 1 : 0].document.solverProfiles.size() == 1);
    CHECK(bound->sources.back().document.requirements.size() == (twins ? 2 : 1));
    if (twins) {
        CHECK(bound->sources.back().document.requirements[0].identity.invocationId == "core.twin");
        CHECK(bound->sources.back().document.requirements[1].identity.invocationId == "core.bind");
    }
    REQUIRE(bound->patterns.size() == 1);
    CHECK(bound->patterns.front().patternId == "unused.pattern");
    REQUIRE(bound->measures.size() == 1);
    CHECK(bound->measures.front().id == "unused.measure");
    for (std::size_t i = 0; i < bound->placements.size(); ++i) {
        const auto& p = bound->placements[i];
        auto ordinal = twins ? 3 - i : 1;
        CHECK(p.sourceIndex == (twins ? 1 : 0));
        CHECK(p.requirementIndex == i);
        REQUIRE(p.entityOrdinal == ordinal);
        const auto& owner = bound->owners[i];
        CHECK(owner.entity == compiledScene.value->chart.entities[ordinal].identity);
        CHECK(owner.requirement ==
              bound->sources[p.sourceIndex].document.requirements[p.requirementIndex].identity);
        auto& timing = bound->author.requirements[i].timing;
        CHECK(timing.phaseTargets.at(0).beat.numerator == (twins ? (i == 0 ? 8 : 7) : 2));
        CHECK(timing.phaseTargets.at(0).beat.denominator == (twins ? 3 : 1));
        CHECK(timing.successWindows.at(0).startMs == -50);
    }

    judgement::CompileCapabilityContext caps{};
    judgement::ContentProfileLimits content{};
    judgement::PatternCompileBudget budget{};
    CHECK(bound->executionProfile == "gameplay.execution.beat-us.v1");
    CHECK(bound->normalizationProfileToken == "normalization.one");
    judgement::runtime::PrepareGameplayLimits prep{};
    auto product = std::move(*bound).compile({caps, content, budget, prep});
    if (!product) {
        for (const auto& c : product.error().context())
            UNSCOPED_INFO(c.key << "=" << c.value);
        FAIL(product.error().code() << " " << product.error().message());
    }
    const auto anchors = product->timing.map.boundaries().anchors;
    CHECK(std::ranges::any_of(anchors, [](const auto& a) {
        return a.beat.numerator() == 1 && a.beat.denominator() == 3;
    }));
    auto owners = std::move(product->owners);
    REQUIRE(product->gameplay.rows.gpr0.size() == owners.size());
    for (std::size_t i = 0; i < owners.size(); ++i) {
        CHECK(owners[i].requirement == product->gameplay.requirements.at(i).identity);
        CHECK(owners[i].entity ==
              compiledScene.value->chart.entities.at(twins ? 2 + i : 1).identity);
    }
    gp::ResourceRows resources;
    resources.uses = compiledScene.value->resourceUses;
    std::set<std::string, std::less<>> ids;
    for (const auto& use : resources.uses) {
        ids.insert(use.assetId);
    }
    for (const auto& material : compiledScene.value->importedMaterials) {
        ids.insert(material.id.value);
    }
    for (const auto& id : ids) {
        gp::ResourceAssetRow asset{};
        asset.id = id;
        asset.type = gp::ResourceAssetType::material;
        asset.rootId = "fixture.root";
        asset.logicalSource = "fixture/" + id;
        resources.assets.push_back(std::move(asset));
    }

    gp::detail::CompiledArtifactRows rows{std::move(compiledScene.value->chart),
                                          std::move(compiledScene.value->presentation),
                                          std::move(product->timing),
                                          std::move(product->gameplay),
                                          std::move(owners),
                                          std::move(resources)};
    //  This fixture declares no presentation bindings: the source-side demand table stays
    //  parallel to GPR0 with empty masks and refs, and GRC0 owns no FactBinding IDs.
    rows.bindingSources.resize(rows.gameplay.requirements.size());
    gp::CompiledDecodeContext context{};
    context.identities.session.normalizationProfileToken = "normalization.one";
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1U << 20, 16U << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    auto finalized = gp::detail::finalizeCompiledArtifact(std::move(rows), context, limits);
    if (!finalized) {
        FAIL(std::string{finalized.error().code()} + ": " +
             std::string{finalized.error().message()});
    }
    CHECK(finalized->presentation.scene.framings.size() == 1);
    CHECK(finalized->chart.entities.size() == (twins ? 4 : 3));
    CHECK(finalized->presentation.animation.objects.size() == 2);
    CHECK(finalized->gameplay.requirements().size() == (twins ? 2 : 1));
    CHECK(finalized->sourceCapabilityRequirements.empty());
}
