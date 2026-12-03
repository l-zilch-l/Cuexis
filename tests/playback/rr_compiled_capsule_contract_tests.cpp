#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/playback/compiled_source_access.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/presentation_renderer/draw_command.hpp>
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
} // namespace
TEST_CASE("cuexis_rr_compiled_capsule_contract", "[playback][candidate][compiled-presentation]") {
    namespace pb = cuexis::playback;
    const auto tests = Path{CUEXIS_SOURCE_DIR} / "tests";
    const auto assetsRoot = tests / "fixtures/chart_format_update/cfu_f_reference_project/assets";
    const auto twins = tests / "gameplay_packed/fixtures";
    auto indexed = readAssets(assetsRoot, "main");
    const auto provider = ok(content::FilesystemContentProvider::create({{"main", assetsRoot}}));
    std::vector<pb::PlaybackAssetDescriptor> descriptors;
    for (const auto& row : indexed) {
        const auto type =
            row.type == gp::ResourceAssetType::texture    ? pb::PlaybackAssetType::Texture
            : row.type == gp::ResourceAssetType::material ? pb::PlaybackAssetType::Material
                                                          : pb::PlaybackAssetType::Mesh;
        descriptors.push_back({row.id, type, row.rootId, row.logicalSource, row.dependencies});
    }
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    const std::vector<chart::ProjectDocument> docs{
        {"templates/core.cxt", readFixture(twins / "core_twin_module.cxt.json")},
        {"templates/move-y.cxt", readFixture(twins / "presentation_twin.cxt.json")}};
    auto source = ok(gp::compilePreparedArtifact(
        readFixture(tests / "playback/fixtures/compiled_presentation.chart.json"),
        {ctx, docs, indexed, {}}, limits));
    ctx.expectedCompiledDigest = source.compiledDigest;
    const auto bytes = ok(gp::encodeCompiledCapsule(source, limits));
    auto binary = ok(reader::decodeCompiledCapsule(bytes, ctx, limits));
    auto graph = ok(reader::decodeCompiledGraph(
        ok(gp::encodeCompiledGraph(source, {1 << 22, 1 << 20, 1 << 18, true}, limits)), ctx,
        {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true}, limits));
    pb::PlaybackCapabilitySet caps{1,
                                   {"cuexis.chart.v5", "cuexis.animation.clip.v2",
                                    "cuexis.animation.layers.v1", "cuexis.behavior.event.v2",
                                    "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
                                    "cuexis.source.cxt.v2"}};
    for (auto* artifact : {&source, &binary, &graph}) {
        CAPTURE(artifact == &source ? "Source" : artifact == &binary ? "Capsule5" : "Graph2");
        auto anchors = artifact->timing.map.boundaries().anchors;
        auto step = std::find_if(anchors.begin(), anchors.end(), [](const auto& anchor) {
            return anchor.beat.numerator() == 1 && anchor.beat.denominator() == 8;
        });
        REQUIRE(step != anchors.end());
        REQUIRE(step->at.value == 62500);
        auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
            "three-way", "compiled/main", std::move(*artifact), descriptors, provider,
            pb::GameplayPrepareIntent::Presentation));
        pb::PlaybackSession session{caps};
        auto candidate = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
        if (!candidate) {
            const auto diagnostics = ok(session.lastOperationDiagnostics());
            std::string details;
            for (const auto& item : diagnostics.items())
                details += std::string{item.code()} + " " + std::string{item.message()} + " " +
                           std::string{item.fieldPath()} + "\n";
            FAIL(std::string{candidate.error().code()} + " " + details);
        }
        REQUIRE(session.commit(std::move(*candidate)));
        REQUIRE(ok(session.semanticIdentity()).sha256 == *ctx.expectedCompiledDigest);
        auto manifest = ok(session.presentationManifest());
        std::vector<pb::PortableResourcePtr> materialized;
        for (const auto& resource : manifest.entries)
            materialized.push_back(ok(session.acquirePresentationResource(resource.reference)));
        for (auto tick : {0, 62499, 62500}) {
            REQUIRE(session.update({tick / 1000.0, 0, 0}));
            for (auto aspect :
                 {pb::experimental::AspectRatio{16, 9}, pb::experimental::AspectRatio{4, 3}}) {
                auto frame = ok(pb::experimental::extractLaidOutFrame(
                    session, {{800, 600}, {0, 0, 800, 600}}, {},
                    {pb::experimental::FramingSelection::Exact, aspect}));
                REQUIRE(frame);
                REQUIRE(frame->framing());
                CHECK(frame->framing()->aspect.width == aspect.width);
                auto& snap = frame->snapshot();
                REQUIRE(snap.camera.active);
                const auto& view = snap.camera.viewMatrix;
                CHECK(view[0] == -0.5f);
                CHECK(view[5] == -0.25f);
                CHECK(view[10] == 1.f);
                CHECK(view[12] == 1.f);
                CHECK(view[13] == 1.f);
                CHECK(view[14] == -8.f);
                auto draw = ok(presentation_renderer::buildPresentationCommands(
                    snap, materialized, false, false, nullptr));
                CHECK(draw.opaque.size() + draw.transparent.size() == (tick < 62500 ? 2 : 0));
                CHECK(std::abs(draw.projectionMatrix[5] / draw.projectionMatrix[0] -
                               static_cast<double>(aspect.width) / aspect.height) < 1e-5);
                if (tick == 0) {
                    REQUIRE_FALSE(draw.transparent.empty());
                    const auto& root = snap.objects.at(draw.transparent.front().objectIndex);
                    auto depth = -(view[2] * root.worldMatrix[12] + view[6] * root.worldMatrix[13] +
                                   view[10] * root.worldMatrix[14] + view[14]);
                    CHECK(std::abs(draw.transparent.front().depthMeters - depth) < 1e-5);
                }
            }
        }
        auto activeFrame =
            ok(pb::experimental::extractLaidOutFrame(session, {{800, 600}, {0, 0, 800, 600}}));
        REQUIRE(activeFrame);
        const auto freshArtifact = [&] {
            return ok(reader::decodeCompiledCapsule(bytes, ctx, limits));
        };
        auto wrongDescriptors = descriptors;
        const auto checkedId = freshArtifact().resources.assets.front().id;
        auto descriptor = std::find_if(wrongDescriptors.begin(), wrongDescriptors.end(),
                                       [&](const auto& row) { return row.id == checkedId; });
        REQUIRE(descriptor != wrongDescriptors.end());
        descriptor->logicalSource += ".wrong";
        auto badDescriptor = pb::detail::CompiledSourceAccess::fromArtifact(
            "replacement", "compiled/main", freshArtifact(), std::move(wrongDescriptors), provider,
            pb::GameplayPrepareIntent::Presentation);
        REQUIRE_FALSE(badDescriptor);
        CHECK(badDescriptor.error().code() == "playback.source.compiled_asset_descriptor_mismatch");
        std::vector<content::MemoryContentEntry> substitutions;
        for (const auto& row : descriptors) {
            const auto data = readFixture(assetsRoot / row.logicalSource);
            const auto raw = std::as_bytes(std::span{data});
            auto& item = substitutions.emplace_back(content::MemoryContentEntry{
                row.rootId, row.logicalSource, {raw.begin(), raw.end()}});
            if (row.id == checkedId) {
                REQUIRE_FALSE(item.bytes.empty());
                item.bytes.front() ^= std::byte{1};
            }
        }
        auto badBytes = pb::detail::CompiledSourceAccess::fromArtifact(
            "replacement", "compiled/main", freshArtifact(), descriptors,
            ok(content::MemoryContentProvider::create(std::move(substitutions))),
            pb::GameplayPrepareIntent::Presentation);
        REQUIRE_FALSE(badBytes);
        CHECK(badBytes.error().code() == "playback.source.compiled_asset_bytes_mismatch");
        auto replacement = ok(pb::detail::CompiledSourceAccess::fromArtifact(
            "replacement", "compiled/main", ok(reader::decodeCompiledCapsule(bytes, ctx, limits)),
            descriptors, provider, pb::GameplayPrepareIntent::Presentation));
        pb::PlaybackPrepareOptions wrong;
        wrong.parameters.values.push_back({"absent", pb::ChartParameterNumber{1.0}});
        auto refused = session.prepareReload(std::move(replacement), {0, 0, 0},
                                             pb::ReloadPolicy::RestartAtZero, wrong);
        REQUIRE_FALSE(refused);
        CHECK(refused.error().code() == "playback.source.invalid");
        auto afterFailure =
            ok(pb::experimental::extractLaidOutFrame(session, {{800, 600}, {0, 0, 800, 600}}));
        REQUIRE(afterFailure);
        CHECK(afterFailure->source().resultVersion == activeFrame->source().resultVersion);
        CHECK(ok(session.semanticIdentity()).sha256 == *ctx.expectedCompiledDigest);
    }
}
