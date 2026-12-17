#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cuexis/chart/canonical_semantic_chart.hpp>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/execution_identity.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/project/asset_index_reader.hpp>
#include <cuexis_internal/sha256.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace reader = gameplay_packed_read;
template <class T> T ok(core::Result<T> result) {
    if (!result)
        FAIL(std::string(result.error().code()) + " " + std::string(result.error().message()));
    return std::move(*result);
}
using Path = std::filesystem::path;
std::string readFixture(const Path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error(path.string());
    return {std::istreambuf_iterator<char>{in}, {}};
}
auto readAssets(const Path& root, const char* rootId) {
    auto index = project::AssetIndexReader::read(readFixture(root / "cuexis.asset-index.json"));
    if (!index.hasValue())
        throw std::runtime_error("invalid fixture asset index: " + root.string());
    std::vector<gp::CompiledAssetInput> assets;
    for (const auto& entry : index.document->assets) {
        const auto blob = readFixture(root / entry.source);
        gp::ResourceAssetType type{};
        switch (entry.type) {
        case project::AssetType::Mesh:
            type = gp::ResourceAssetType::mesh;
            break;
        case project::AssetType::Material:
            type = gp::ResourceAssetType::material;
            break;
        case project::AssetType::Texture:
            type = gp::ResourceAssetType::texture;
            break;
        default:
            throw std::runtime_error("unexpected fixture asset type");
        }
        assets.push_back({entry.id, type, rootId, entry.source, entry.dependencies, blob.size(),
                          core::detail::sha256(std::as_bytes(std::span{blob}))});
    }
    return assets;
}
void checkTwins(const gp::CompiledCapsule& v) {
    {
        INFO("twin counts");
        REQUIRE((v.owners.size() == 2 && v.rows.gpr0.size() == 2 && v.beatKeys.size() == 2 &&
                 v.chart.entities.size() == 4 && v.gameplay.requirements().size() == 2));
    }
    for (size_t i = 0; i < 2; ++i) {
        const auto& id = v.gameplay.requirements()[i].identity;
        {
            INFO("canonical Core req.one and generated EIx 2/3 (reverse author order)");
            REQUIRE((id.requirementLocalId == "req.one" && id.moduleId == "module.one" &&
                     id.exportId == "export.one" &&
                     id.invocationId == (i ? "core.twin" : "core.bind") &&
                     v.owners[i].requirement == id &&
                     v.owners[i].entity == v.chart.entities[2 + i].identity));
        }
        const auto& target = v.beatKeys[i].phaseTargets.at(0).second;
        {
            INFO("Core absolute beat after placement");
            REQUIRE((target.numerator() == (i ? 8 : 7) && target.denominator() == 3));
        }
    }
    const auto& rows = v.resources.assets;
    {
        INFO("exact sorted transitive closure");
        REQUIRE((rows.size() == 4 && rows[0].id == "material.blend" &&
                 rows[1].id == "material.opaque" && rows[2].id == "mesh.triangle" &&
                 rows[3].id == "texture.checker"));
    }
    {
        INFO("real transitive texture path/length/SHA");
        REQUIRE((rows[0].dependencies == std::vector<std::string>{"texture.checker"} &&
                 rows[3].dependencies.empty() && rows[0].rootId == "main" &&
                 rows[3].logicalSource == "textures/checker.texture.bin" &&
                 rows[3].type == gp::ResourceAssetType::texture && rows[3].byteCount == 56 &&
                 core::detail::sha256Hex(rows[3].sha256) ==
                     "ca8bf529e969928d314f3cd838d19ee743c5cb7de47c3ab5a2a47e7b9b13e72f"));
    }
    const auto used = [&](auto kind, auto id) {
        return std::ranges::any_of(v.resources.uses,
                                   [&](auto& u) { return u.use == kind && u.assetId == id; });
    };
    REQUIRE(used(gp::ResourceUse::animationMaterial, "material.blend"));
    REQUIRE(used(gp::ResourceUse::materialStatic, "material.opaque"));
    REQUIRE(used(gp::ResourceUse::behaviorMaterial, "material.opaque"));
    REQUIRE(used(gp::ResourceUse::mesh, "mesh.triangle"));
    REQUIRE(std::ranges::none_of(v.resources.uses,
                                 [](const auto& use) { return use.assetId == "texture.checker"; }));
    {
        INFO("framing and animation owners");
        REQUIRE((v.presentation.scene.framings.size() == 1 &&
                 v.presentation.scene.framings[0].width == 16 &&
                 v.presentation.scene.framings[0].height == 9 &&
                 v.presentation.scene.framings[0].verticalScale == 1.25 &&
                 v.presentation.animation.objects.size() == 2));
    }
}
} // namespace
TEST_CASE(
    "compiled Source and both Readers preserve Core twin bindings and indexed asset closure") {
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::GraphWriterLimits gw{1 << 22, 1 << 20, 1 << 18, true};
    gp::GraphReaderLimits gr{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true};
    const auto tests = Path{__FILE__}.parent_path();
    const auto root = tests.parent_path() / "fixtures/chart_format_update";
    const auto file = [&](const char* name) { return readFixture(tests / "fixtures" / name); };
    auto assets = readAssets(root / "cfu_f_reference_project/assets", "main");
    {
        INFO("real asset index rows and referenced payload files");
        REQUIRE(assets.size() == 4);
    }
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "normalization.one";
    const std::vector<chart::ProjectDocument> docs{
        {"templates/core.cxt", file("core_twin_module.cxt.json")},
        {"templates/move-y.cxt", file("presentation_twin.cxt.json")}};
    auto chart = file("presentation_source_twin.chart.json");
    gp::CompiledSourceContext inputs{ctx, docs, assets, {}};
    auto product = ok(gp::compilePreparedArtifact(chart, inputs, limits));
    checkTwins(product);
    {
        // TIM1 owns the full declared presentation key union: BHV1 event start/end and the ANI1
        // first-round/finite-end keys. The twin template binds at start=3/2, scale=2 to the two
        // CXT2 animations (iterations 1 and 2, duration 1), so the first-round end is 7/2 and the
        // finite total end of the two-iteration export is 11/2.
        INFO("TIM1 presentation anchor key union");
        const auto anchors = product.timing.map.boundaries().anchors;
        const auto has = [&](std::int64_t numerator, std::int64_t denominator) {
            return std::ranges::any_of(anchors, [&](const auto& anchor) {
                return anchor.beat.numerator() == numerator &&
                       anchor.beat.denominator() == denominator;
            });
        };
        CHECK(has(0, 1));  // zero, BHV event start
        CHECK(has(1, 1));  // BHV event end (start 0 + duration 1)
        CHECK(has(1, 3));  // BHV step
        CHECK(has(3, 2));  // ANI instance start
        CHECK(has(7, 2));  // ANI first-round end and iterations=1 total end
        CHECK(has(11, 2)); // ANI iterations=2 finite total end
    }
    auto incomplete = assets;
    std::erase_if(incomplete, [](auto& r) { return r.id == "texture.checker"; });
    auto noLeaf = gp::compilePreparedArtifact(chart, {ctx, docs, incomplete, {}}, limits);
    {
        INFO("Source rejects missing transitive leaf");
        REQUIRE((!noLeaf && noLeaf.error().code() == "judgement.execution.relation_invalid" &&
                 noLeaf.error().message() == "missing asset texture.checker"));
    }
    auto bytes = ok(gp::encodeCompiledCapsule(product, limits));
    auto text = ok(gp::encodeCompiledGraph(product, gw, limits));
    ctx.expectedCompiledDigest = product.compiledDigest;
    auto binary = ok(reader::decodeCompiledCapsule(bytes, ctx, limits));
    checkTwins(binary);
    auto graph = ok(reader::decodeCompiledGraph(text, ctx, gr, limits));
    for (const auto* artifact : {&product, &binary, &graph}) {
        CHECK(std::get<std::string>(artifact->rows.gph0.at(4)) == "normalization.one");
        CHECK(artifact->gameplay.records().executionProfile == "gameplay.execution.beat-us.v1");
    }
    checkTwins(graph);
    for (auto* decoded : {&binary, &graph}) {
        INFO("twin cross-carrier digest and bytes");
        REQUIRE((decoded->compiledDigest == product.compiledDigest &&
                 ok(gp::encodeCompiledGraph(*decoded, gw, limits)) == text &&
                 ok(gp::encodeCompiledCapsule(*decoded, limits)) == bytes));
    }
    {
        INFO("published ordinary wire goldens with explicitly authored beat-us normalization");
        auto goldenChart = ok(json::parse(chart, {1 << 20, 128, 1 << 16}));
        auto goldenDocs = docs;
        auto goldenCore = ok(json::parse(goldenDocs.front().utf8Text, {1 << 20, 128, 1 << 16}));
        auto* chartCommon = goldenChart.find("gameplay")->find("common");
        auto* coreCommon =
            goldenCore.find("extensions")->find("cuexis.gameplay.v3")->find("common");
        auto goldenCtx = ctx;
        goldenCtx.expectedCompiledDigest.reset();
        goldenCtx.identities.session.normalizationProfileToken =
            "gameplay.normalization.beat-us.v1";
        for (auto* common : {chartCommon, coreCommon})
            *common->find("normalizationProfileToken") =
                json::Value{goldenCtx.identities.session.normalizationProfileToken};
        goldenDocs.front().utf8Text = ok(json::serialize(goldenCore));
        const auto golden = ok(gp::compilePreparedArtifact(
            ok(json::serialize(goldenChart)), {goldenCtx, goldenDocs, assets, {}}, limits));
        const auto goldenBytes = ok(gp::encodeCompiledCapsule(golden, limits));
        const auto goldenText = ok(gp::encodeCompiledGraph(golden, gw, limits));
        CHECK(core::detail::sha256Hex(golden.compiledDigest) ==
              "0456acee22a8f403852a893f803bb5bbf16f88553a250358e8b6a7ad6d292ab4");
        CHECK(core::detail::sha256Hex(core::detail::sha256(goldenBytes)) ==
              "11785136f5ef64fbb685d27558694bca15a3af62567f247c414b547756b06283");
        CHECK(core::detail::sha256Hex(core::detail::sha256(std::as_bytes(std::span{goldenText}))) ==
              "5a292fa00f8961f1ac6fe23dc22ef91d48dde7132e430b4b7ac8c7df46d56be9");
    }
    auto writerBudget = gw;
    writerBudget.testOnly = false;
    auto noWriterBudget = gp::encodeCompiledGraph(product, writerBudget, limits);
    REQUIRE_FALSE(noWriterBudget);
    REQUIRE(noWriterBudget.error().code() == "capability.budget_insufficient");
    auto readerBudget = gr;
    readerBudget.testOnly = false;
    auto noReaderBudget = reader::decodeCompiledGraph(text, ctx, readerBudget, limits);
    REQUIRE_FALSE(noReaderBudget);
    REQUIRE(noReaderBudget.error().code() == "capability.budget_insufficient");
    (*ctx.expectedCompiledDigest)[0] ^= 1;
    auto wrongCapsule = reader::decodeCompiledCapsule(bytes, ctx, limits);
    REQUIRE_FALSE(wrongCapsule);
    REQUIRE(wrongCapsule.error().code() == "packed.identity.mismatch");
    auto wrongGraph = reader::decodeCompiledGraph(text, ctx, gr, limits);
    REQUIRE_FALSE(wrongGraph);
    REQUIRE(wrongGraph.error().code() == "graph.identity.mismatch");
}

namespace {

auto replaceAllBindings(std::string text, std::string_view from, std::string_view to)
    -> std::string {
    std::size_t position = 0;
    while ((position = text.find(from, position)) != std::string::npos) {
        text.replace(position, from.size(), to);
        position += to.size();
    }
    return text;
}

auto replaceOnceBinding(std::string text, std::string_view from, std::string_view to)
    -> std::string {
    const auto position = text.find(from);
    if (position == std::string::npos) {
        throw std::runtime_error("binding fixture anchor not found");
    }
    text.replace(position, from.size(), to);
    return text;
}

constexpr std::string_view kBindingRow =
    R"({"bindingId":"binding.one","source":{"chartEntryId":"chart.entry.one","invocationId":"core.bind","moduleId":"module.one","exportId":"export.one","requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"any","target":"019c0000-0000-5abc-8def-000000000001","visible":false,"start":1234,"end":null,"aggregation":"any","groupMembers":[]})";

auto bindingChart(std::string chart, std::string_view bindingRow = kBindingRow) -> std::string {
    return replaceOnceBinding(std::move(chart), R"("factBindings": [],)",
                              R"("factBindings": ["binding.one"], "presentationBindings": [)" +
                                  std::string{bindingRow} + "],");
}

auto bindingModule(std::string module) -> std::string {
    // The Chart common owns the FactBinding ID list; a Core module only references it. Declaring
    // the same ID in the module common would assemble a duplicate GRC0 row.
    const auto owner = module.find(R"("invocationId": "core.bind")");
    const auto refs = module.find(R"("factBindingRefs": [])", owner);
    if (owner == std::string::npos || refs == std::string::npos) {
        throw std::runtime_error("binding module anchors not found");
    }
    module.replace(refs, std::string_view{R"("factBindingRefs": [])"}.size(),
                   R"("factBindingRefs": ["binding.one"])");
    return module;
}

} // namespace

TEST_CASE("source presentation bindings parse and lower to RES1 rows") {
    namespace gp = gameplay_packed;
    const auto tests = std::filesystem::path{__FILE__}.parent_path();
    const auto fixtureRoot = tests.parent_path() / "fixtures/chart_format_update";
    const auto file = [&](const char* name) { return readFixture(tests / "fixtures" / name); };
    const auto chartPath = tests / "fixtures" / "presentation_source_twin.chart.json";
    const auto chartText = readFixture(chartPath);
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "normalization.one";
    const auto assets = readAssets(fixtureRoot / "cfu_f_reference_project/assets", "main");

    SECTION("loader exposes the optional binding DTO with canonical string repeatIndex") {
        auto loaded = chart::ChartV5Loader::load(bindingChart(chartText), {});
        REQUIRE(loaded.hasValue());
        const auto& bindings = loaded.document->gameplay.common.presentationBindings;
        REQUIRE(bindings.size() == 1);
        CHECK(bindings[0].bindingId == "binding.one");
        CHECK(bindings[0].source.invocationId == "core.bind");
        REQUIRE(bindings[0].source.emissionPath.size() == 1);
        CHECK(bindings[0].source.emissionPath[0].nodeId == "__direct__");
        CHECK(bindings[0].source.emissionPath[0].repeatIndex == 0);
        CHECK(bindings[0].phase == chart::BeatPhaseKind::tap);
        CHECK(bindings[0].target == "019c0000-0000-5abc-8def-000000000001");
        CHECK_FALSE(bindings[0].end.has_value());
        auto plain = chart::ChartV5Loader::load(std::string{chartText}, {});
        REQUIRE(plain.hasValue());
        CHECK(plain.document->gameplay.common.presentationBindings.empty());
    }

    SECTION("loader rejects invalid binding shapes with field-accurate diagnostics") {
        const auto expectRejected = [&](std::string chart, std::string_view pathFragment) {
            auto loaded = chart::ChartV5Loader::load(chart, {});
            REQUIRE_FALSE(loaded.hasValue());
            const auto found =
                std::ranges::any_of(loaded.diagnostics.items(), [&](const auto& diagnostic) {
                    return std::string_view{diagnostic.fieldPath()}.find(pathFragment) !=
                           std::string_view::npos;
                });
            INFO("expected a diagnostic path containing " << pathFragment);
            CHECK(found);
        };
        const auto withStep = [&](std::string_view replacement) {
            return replaceOnceBinding(bindingChart(chartText),
                                      R"({"nodeId":"__direct__","repeatIndex":"0"})",
                                      std::string{replacement});
        };
        for (const auto& broken :
             {std::string{R"("repeatIndex":0)"}, std::string{R"("repeatIndex":"00")"},
              std::string{R"("repeatIndex":"-1")"}, std::string{R"("repeatIndex":null)"},
              std::string{R"("repeatIndex":true)"},
              std::string{R"("repeatIndex":"184467440737095516150")"}}) {
            expectRejected(
                replaceOnceBinding(bindingChart(chartText), R"("repeatIndex":"0")", broken),
                "repeatIndex");
        }
        expectRejected(withStep(R"({"nodeId":"__direct__"})"), "emissionPath");
        expectRejected(withStep(R"({"nodeId":"__direct__","repeatIndex":"0","extra":1})"),
                       "emissionPath");
        expectRejected(replaceOnceBinding(bindingChart(chartText), R"("bindingId":"binding.one",)",
                                          R"("bindingId":"binding.one","extra":1,)"),
                       "presentationBindings/0");
        expectRejected(replaceOnceBinding(bindingChart(chartText), R"("visible":false,)", ""),
                       "presentationBindings/0");
        expectRejected(
            replaceOnceBinding(bindingChart(chartText), R"("requirementLocalId":"req.one",)", ""),
            "presentationBindings/0");
    }

    SECTION("source lowering resolves requirement and target and emits the row") {
        const std::vector<chart::ProjectDocument> docs{
            {"templates/core.cxt", bindingModule(file("core_twin_module.cxt.json"))},
            {"templates/move-y.cxt", file("presentation_twin.cxt.json")}};
        auto product = ok(
            gp::compilePreparedArtifact(bindingChart(chartText), {ctx, docs, assets, {}}, limits));
        const auto& rows = product.resources.bindings;
        REQUIRE(rows.size() == 1);
        CHECK(rows[0].id == "binding.one");
        CHECK(rows[0].phase == 0);
        CHECK(rows[0].outcome == 0);
        CHECK(rows[0].timing == 0);
        CHECK(rows[0].visible == false);
        CHECK(rows[0].start == 1234);
        CHECK_FALSE(rows[0].end.has_value());
        CHECK(rows[0].aggregation == 0);
        CHECK(rows[0].groupMembers.empty());
        std::size_t ownerIndex = 0;
        while (ownerIndex < product.owners.size() &&
               product.owners[ownerIndex].requirement.invocationId != "core.bind") {
            ++ownerIndex;
        }
        REQUIRE(ownerIndex < product.owners.size());
        CHECK(rows[0].requirement == ownerIndex);
        std::uint32_t targetIndex = 0;
        while (targetIndex < product.chart.entities.size() &&
               chart::candidateExecutionId(product.chart.entities[targetIndex].identity) !=
                   "019c0000-0000-5abc-8def-000000000001") {
            ++targetIndex;
        }
        REQUIRE(targetIndex < product.chart.entities.size());
        CHECK(rows[0].target == targetIndex);
        //  Generated scene entities project to `v5g1:` + SHA-256(domain + NUL + identity
        //  bytes); lock the helper's bytes with golden values rather than reusing the helper.
        std::vector<std::string> generatedIds;
        for (const auto& entity : product.chart.entities) {
            if (!std::holds_alternative<chart::ExplicitEntityIdentity>(entity.identity)) {
                generatedIds.push_back(chart::candidateExecutionId(entity.identity));
            }
        }
        REQUIRE(generatedIds.size() == 2);
        for (const auto& id : generatedIds) {
            CHECK(id.starts_with("v5g1:"));
            CHECK(id.size() == 69);
        }
        std::ranges::sort(generatedIds);
        const std::vector<std::string> golden{
            "v5g1:174c542c9d93ccc8f325d1467daad193b421ad245054ac983097159899784ab4",
            "v5g1:7013255084af5098449f6091353227acb49cc346091e95659e0db96188b886d7"};
        CHECK(generatedIds == golden);
    }

    SECTION("lowering rejects unknown target and mismatched factBinding closure") {
        auto compile = [&](std::string chart, std::string module) {
            const std::vector<chart::ProjectDocument> docs{
                {"templates/core.cxt", std::move(module)},
                {"templates/move-y.cxt", file("presentation_twin.cxt.json")}};
            return gp::compilePreparedArtifact(std::move(chart), {ctx, docs, assets, {}}, limits);
        };
        auto unknownTarget = compile(
            bindingChart(chartText, replaceOnceBinding(std::string{kBindingRow},
                                                       "019c0000-0000-5abc-8def-000000000001",
                                                       "019c0000-0000-5abc-8def-0000000000ff")),
            bindingModule(file("core_twin_module.cxt.json")));
        REQUIRE_FALSE(unknownTarget);
        CHECK(unknownTarget.error().code() == "judgement.execution.relation_invalid");
        auto mismatched = compile(bindingChart(chartText), file("core_twin_module.cxt.json"));
        REQUIRE_FALSE(mismatched);
        CHECK(mismatched.error().code() == "judgement.execution.relation_invalid");
        CHECK(mismatched.error().message().find("factBindingRefs") != std::string::npos);
    }
}

namespace {

constexpr std::string_view kBindingTarget = "019c0000-0000-5abc-8def-000000000001";

auto bindingRowJson(std::string_view id, std::string_view invocation, std::string_view outcome,
                    std::string_view aggregation = "any", std::string_view members = "[]",
                    std::string_view visible = "false") -> std::string {
    return std::string{R"({"bindingId":")"} + std::string{id} +
           R"(","source":{"chartEntryId":"chart.entry.one","invocationId":")" +
           std::string{invocation} +
           R"(","moduleId":"module.one","exportId":"export.one",)"
           R"("requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__",)"
           R"("repeatIndex":"0"}]},"phase":"tap","outcome":")" +
           std::string{outcome} + R"(","timing":"any","target":")" + std::string{kBindingTarget} +
           R"(","visible":)" + std::string{visible} + R"(,"start":0,"end":2000000,)" +
           R"("aggregation":")" + std::string{aggregation} + R"(","groupMembers":)" +
           std::string{members} + "}";
}

auto bindingChartRows(std::string chart, std::string_view rows, std::string_view factIds)
    -> std::string {
    return replaceOnceBinding(std::move(chart), R"("factBindings": [],)",
                              R"("factBindings": [)" + std::string{factIds} +
                                  R"(], "presentationBindings": [)" + std::string{rows} + "],");
}

auto bindingModuleRefs(std::string module, std::string_view invocation, std::string_view refs)
    -> std::string {
    const auto owner = module.find(R"("invocationId": ")" + std::string{invocation} + R"(")");
    if (owner == std::string::npos) {
        throw std::runtime_error("binding requirement anchor not found");
    }
    const auto anchor = module.find(R"("factBindingRefs": [])", owner);
    if (anchor == std::string::npos) {
        throw std::runtime_error("binding refs anchor not found");
    }
    module.replace(anchor, std::string_view{R"("factBindingRefs": [])"}.size(),
                   R"("factBindingRefs": [)" + std::string{refs} + "]");
    return module;
}

} // namespace

TEST_CASE("source binding alias, group and cross-row conflicts are deterministic") {
    namespace gp = gameplay_packed;
    const auto tests = std::filesystem::path{__FILE__}.parent_path();
    const auto fixtureRoot = tests.parent_path() / "fixtures/chart_format_update";
    const auto file = [&](const char* name) { return readFixture(tests / "fixtures" / name); };
    const auto chartText = readFixture(tests / "fixtures" / "presentation_source_twin.chart.json");
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "normalization.one";
    const auto assets = readAssets(fixtureRoot / "cfu_f_reference_project/assets", "main");
    const auto compile = [&](std::string chart, std::string module) {
        const std::vector<chart::ProjectDocument> docs{
            {"templates/core.cxt", std::move(module)},
            {"templates/move-y.cxt", file("presentation_twin.cxt.json")}};
        return gp::compilePreparedArtifact(std::move(chart), {ctx, docs, assets, {}}, limits);
    };
    const auto plainModule = [&] {
        auto module = bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", "");
        return module;
    };

    SECTION("empty binding sources are the legal no-binding state") {
        auto product = ok(compile(std::string{chartText}, plainModule()));
        CHECK(product.resources.bindings.empty());
    }

    SECTION("non-group aliases sharing id and aggregation are accepted") {
        const auto rows = bindingRowJson("binding.one", "core.bind", "hit") + "," +
                          bindingRowJson("binding.one", "core.bind", "miss");
        auto module =
            bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", R"("binding.one")");
        auto product = ok(compile(
            bindingChartRows(std::string{chartText}, rows, R"("binding.one")"), std::move(module)));
        REQUIRE(product.resources.bindings.size() == 2);
        CHECK(product.resources.bindings[0].id == "binding.one");
        CHECK(product.resources.bindings[1].id == "binding.one");
    }

    SECTION("exact duplicate binding rows are rejected") {
        const auto row = bindingRowJson("binding.one", "core.bind", "hit");
        auto module =
            bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", R"("binding.one")");
        auto product =
            compile(bindingChartRows(std::string{chartText}, row + "," + row, R"("binding.one")"),
                    std::move(module));
        REQUIRE_FALSE(product);
        CHECK(product.error().code() == "packed.requirements.invalid");
        CHECK(product.error().context().back().value.find("/RES1/bindings/") != std::string::npos);
    }

    SECTION("incomplete group membership closure is rejected") {
        const auto rows =
            bindingRowJson("group.a", "core.bind", "hit", "all", R"(["group.a","group.b"])") + "," +
            bindingRowJson("group.b", "core.bind", "hit", "all", R"(["group.b"])");
        auto module = bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind",
                                        R"("group.a","group.b")");
        auto product =
            compile(bindingChartRows(std::string{chartText}, rows, R"("group.a","group.b")"),
                    std::move(module));
        REQUIRE_FALSE(product);
        CHECK((product.error().code() == "packed.requirements.invalid" ||
               product.error().code() == "judgement.execution.relation_invalid"));
    }

    SECTION("overlapping writes to one target on different sources conflict") {
        const auto rows = bindingRowJson("write.a", "core.bind", "hit", "any", "[]", "false") +
                          "," + bindingRowJson("write.b", "core.twin", "hit", "any", "[]", "true");
        auto module =
            bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", R"("write.a")");
        module = bindingModuleRefs(std::move(module), "core.twin", R"("write.b")");
        auto product =
            compile(bindingChartRows(std::string{chartText}, rows, R"("write.a","write.b")"),
                    std::move(module));
        REQUIRE_FALSE(product);
        CHECK((product.error().code() == "packed.requirements.invalid" ||
               product.error().code() == "judgement.execution.relation_invalid"));
    }

    SECTION("author factBindings order is canonicalized before finalize") {
        const auto rows = bindingRowJson("binding.b", "core.bind", "hit") + "," +
                          bindingRowJson("binding.a", "core.bind", "hit");
        auto module = bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind",
                                        R"("binding.a","binding.b")");
        auto product =
            compile(bindingChartRows(std::string{chartText}, rows, R"("binding.b","binding.a")"),
                    std::move(module));
        REQUIRE(product.has_value());
        REQUIRE(product->resources.bindings.size() == 2);
        CHECK(product->resources.bindings[0].id == "binding.a");
        CHECK(product->resources.bindings[1].id == "binding.b");
    }

    SECTION("same-id aliases with overlapping divergent visibility are rejected") {
        const auto rows = bindingRowJson("alias.one", "core.bind", "hit", "any", "[]", "false") +
                          "," +
                          bindingRowJson("alias.one", "core.bind", "hit", "any", "[]", "true");
        auto module =
            bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", R"("alias.one")");
        auto product = compile(bindingChartRows(std::string{chartText}, rows, R"("alias.one")"),
                               std::move(module));
        REQUIRE_FALSE(product);
        CHECK(product.error().message().find("conflicting") != std::string::npos);
    }

    SECTION("same-id aliases across requirement predicates conflict") {
        const auto rows = bindingRowJson("alias.one", "core.bind", "hit", "any", "[]", "false") +
                          "," +
                          bindingRowJson("alias.one", "core.twin", "hit", "any", "[]", "true");
        auto module =
            bindingModuleRefs(file("core_twin_module.cxt.json"), "core.bind", R"("alias.one")");
        module = bindingModuleRefs(std::move(module), "core.twin", R"("alias.one")");
        auto product = compile(bindingChartRows(std::string{chartText}, rows, R"("alias.one")"),
                               std::move(module));
        REQUIRE_FALSE(product);
        CHECK(product.error().message().find("conflicting") != std::string::npos);
    }
}

TEST_CASE("prepared binding validator rejects alias conflicts and empty source tables") {
    namespace gp = gameplay_packed;
    const auto row = [](std::uint32_t requirement, std::uint8_t outcome, std::int64_t start,
                        bool visible) {
        return gp::PreparedBindingRow{
            "alias.one", requirement, 0,
            outcome,     0,           0,
            visible,     start,       std::optional<std::int64_t>{start + 1000},
            0,           {}};
    };
    std::vector<std::string> refs{"alias.one"};
    std::array<gp::PreparedBindingSource, 2> sources{gp::PreparedBindingSource{0x01, 0x00, refs},
                                                     gp::PreparedBindingSource{0x01, 0x00, refs}};
    std::array<std::uint8_t, 1> renderable{1};

    SECTION("same-id rows with divergent visibility and overlap conflict") {
        std::vector<gp::PreparedBindingRow> rows{row(0, 0, 0, false), row(0, 0, 50, true)};
        auto result = gp::validatePreparedBindings(rows, sources, renderable);
        REQUIRE_FALSE(result);
        CHECK(result.error().message().find("conflicting") != std::string::npos);
        CHECK(result.error().context().back().value == "/RES1/bindings/1/target");
    }

    SECTION("different requirement predicates still conflict without exclusion") {
        std::vector<gp::PreparedBindingRow> rows{row(0, 0, 0, false), row(1, 0, 50, true)};
        auto result = gp::validatePreparedBindings(rows, sources, renderable);
        REQUIRE_FALSE(result);
        CHECK(result.error().message().find("conflicting") != std::string::npos);
    }

    SECTION("same source predicate with divergent outcome is excluded") {
        std::vector<gp::PreparedBindingRow> rows{row(0, 0, 0, false), row(0, 1, 50, true)};
        CHECK(gp::validatePreparedBindings(rows, sources, renderable).has_value());
    }

    SECTION("grouped aliases must share the source predicate") {
        std::vector<std::string> members{"alias.one"};
        std::vector<gp::PreparedBindingRow> rows{
            {"alias.one", 0, 0, 0, 0, 0, false, 0, std::optional<std::int64_t>{1000}, 2, members},
            {"alias.one", 0, 0, 1, 0, 0, false, 50, std::optional<std::int64_t>{1050}, 2, members}};
        auto result = gp::validatePreparedBindings(rows, sources, renderable);
        REQUIRE_FALSE(result);
        CHECK(result.error().message().find("source predicate") != std::string::npos);
    }

    SECTION("non-empty rows cannot pass with an empty requirement table") {
        std::vector<gp::PreparedBindingRow> rows{row(0, 0, 0, false)};
        auto result = gp::validatePreparedBindings(rows, {}, renderable);
        REQUIRE_FALSE(result);
        CHECK(result.error().message().find("dangling") != std::string::npos);
    }
}
