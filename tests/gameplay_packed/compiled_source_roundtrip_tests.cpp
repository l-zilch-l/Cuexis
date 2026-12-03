#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/project/asset_index_reader.hpp>
#include <cuexis_internal/sha256.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>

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
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    const std::vector<chart::ProjectDocument> docs{
        {"templates/core.cxt", file("core_twin_module.cxt.json")},
        {"templates/move-y.cxt", file("presentation_twin.cxt.json")}};
    auto chart = file("presentation_source_twin.chart.json");
    gp::CompiledSourceContext inputs{ctx, docs, assets, {}};
    auto product = ok(gp::compilePreparedArtifact(chart, inputs, limits));
    checkTwins(product);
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
    checkTwins(graph);
    for (auto* decoded : {&binary, &graph}) {
        INFO("twin cross-carrier digest and bytes");
        REQUIRE((decoded->compiledDigest == product.compiledDigest &&
                 ok(gp::encodeCompiledGraph(*decoded, gw, limits)) == text &&
                 ok(gp::encodeCompiledCapsule(*decoded, limits)) == bytes));
    }
    REQUIRE(core::detail::sha256Hex(product.compiledDigest) ==
            "26aedfad7f60df2c76b3e46c95e86999eec3df2aa486851467ed522e6862045c");
    REQUIRE(core::detail::sha256Hex(core::detail::sha256(bytes)) ==
            "56be9e8d9844eadeeff80833250dba30daf88380244c5c1d97327c52b5582504");
    REQUIRE(core::detail::sha256Hex(core::detail::sha256(std::as_bytes(std::span{text}))) ==
            "d64786a9002cf74a6809c310d94150a168a35dfd6b308401f3c2e07696d34dcb");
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
