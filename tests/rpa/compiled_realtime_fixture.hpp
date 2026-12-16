#pragma once

// T-14 S4-3 realtime settlement fixture. The carrier is a real T-13 compiled v5 capsule: the
// RPA execution identity is an admission input to `compilePreparedArtifact`, the Writer encodes
// it, and the public `fromGameplayPacked` path re-decodes it. No test seam rewrites the prepared
// handle and no legacy GameplayContent is used.

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/project/asset_index_reader.hpp>
#include <cuexis_internal/sha256.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace reader = gameplay_packed_read;
namespace pb = playback;
using Path = std::filesystem::path;

template <class T> T ok(core::Result<T> result) {
    if (!result) {
        std::string details;
        for (const auto& context : result.error().context())
            details += " " + context.key + "=" + context.value;
        FAIL(std::string(result.error().code()) + " " + std::string(result.error().message()) +
             details);
    }
    return std::move(*result);
}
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
auto errorContextValue(const core::Error& error, std::string_view key) -> std::string {
    for (const auto& entry : error.context())
        if (entry.key == key)
            return entry.value;
    return {};
}
auto input() -> pb::GameplayInput {
    return {{5},        1, pb::GameplayInputAction::Press, "lane.one", "domain.binding.one",
            "keyboard", {}};
}

struct CompiledRealtimeFixture final {
    std::vector<std::byte> realtimeBytes;
    pb::GameplayConfiguration configuration;
    std::vector<pb::PlaybackAssetDescriptor> descriptors;
    std::shared_ptr<content::IContentProvider> provider;

    explicit CompiledRealtimeFixture(bool withMainMusic = false) {
        const auto tests = Path{CUEXIS_SOURCE_DIR} / "tests";
        const auto assetsRoot =
            tests / "fixtures/chart_format_update/cfu_f_reference_project/assets";
        const auto twins = tests / "gameplay_packed/fixtures";
        auto indexed = readAssets(assetsRoot, "main");
        const auto musicRoot =
            Path{CUEXIS_SOURCE_DIR} / "assets/projects/stage1d_project/assets/audio";
        if (withMainMusic) {
            const auto music = readFixture(musicRoot / "main.wav");
            indexed.push_back({"audio.main",
                               gp::ResourceAssetType::audio,
                               "music",
                               "main.wav",
                               {},
                               music.size(),
                               core::detail::sha256(std::as_bytes(std::span{music}))});
        }
        std::vector<content::FilesystemContentRoot> roots{{"main", assetsRoot}};
        if (withMainMusic)
            roots.push_back({"music", musicRoot});
        provider = ok(content::FilesystemContentProvider::create(std::move(roots)));
        for (const auto& row : indexed) {
            const auto type =
                row.type == gp::ResourceAssetType::audio      ? pb::PlaybackAssetType::Audio
                : row.type == gp::ResourceAssetType::texture  ? pb::PlaybackAssetType::Texture
                : row.type == gp::ResourceAssetType::material ? pb::PlaybackAssetType::Material
                                                              : pb::PlaybackAssetType::Mesh;
            descriptors.push_back({row.id, type, row.rootId, row.logicalSource, row.dependencies});
        }
        gp::CompiledDecodeContext decoded{};
        decoded.identities.session.normalizationProfileToken = "gameplay.normalization.v1";
        gp::CompiledArtifactLimits limits{};
        limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
        limits.maxPropertyWritesPerFrame = 10000;
        const std::vector<chart::ProjectDocument> docs{
            {"templates/core.cxt", readFixture(twins / "core_twin_module.cxt.json")},
            {"templates/move-y.cxt", readFixture(twins / "presentation_twin.cxt.json")}};
        auto admission = decoded;
        admission.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
        admission.identities.engine.lateAlgorithmToken = "late.window.batch.v1";
        admission.identities.engine.factSemanticRevision = "fact.semantic.rpa.v1";
        admission.expectedCompiledDigest.reset();
        auto realtimeText = readFixture(tests / "playback/fixtures/compiled_hold_units.chart.json");
        if (withMainMusic) {
            auto chart = ok(json::parse(realtimeText, {1U << 22, 128, 1U << 20}));
            chart.object()->emplace("audio",
                                    json::Value{json::Value::Object{
                                        {"version", json::Value{std::uint64_t{1}}},
                                        {"mainMusic", json::Value{json::Value::Object{
                                                          {"domain", json::Value{"asset"}},
                                                          {"id", json::Value{"audio.main"}}}}}}});
            realtimeText = ok(json::serialize(chart));
        }
        auto artifact =
            ok(gp::compilePreparedArtifact(realtimeText, {admission, docs, indexed, {}}, limits));
        REQUIRE(artifact.gameplay.records().executionProfile == "gameplay.execution.t4-k4.rpa.v1");
        realtimeBytes = ok(gp::encodeCompiledCapsule(artifact, limits));

        configuration = makeConfiguration(admission.identities);
        const pb::ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
        configuration.calibration = ok(pb::RealtimeClock::calibrationIdentity(mapping));
    }
    static auto makeConfiguration(const judgement::PreparedIdentityDeclarations& ids)
        -> pb::GameplayConfiguration {
        pb::GameplayConfiguration value{};
        value.testOnly = true;
        value.engine = {ids.engine.judgementSemanticRevision,
                        ids.engine.factSemanticRevision,
                        ids.engine.fixedPointTableId,
                        ids.engine.coordinationPhaseOrderToken,
                        ids.engine.executionProfileToken.value_or(""),
                        ids.engine.lateAlgorithmToken.value_or("")};
        value.rulesetInterfaceProjection = ids.ruleset.interfaceProjectionToken;
        value.rulesetBuild = ids.ruleset.buildHash;
        value.rulesetModuleOrder = ids.ruleset.moduleOrder;
        value.session = {ids.session.loadoutToken, ids.session.defaultGraceSourceToken,
                         ids.session.normalizationProfileToken, ids.session.judgementConfigToken};
        value.enabledCapabilities = {"cuexis.gameplay.rpa.v1"};
        value.mappingId = "mapping";
        value.mappingVersion = "v1";
        value.sourceClass = "keyboard";
        value.domains = {{"domain.binding.one", {1, 1}, -100, 100, true}};
        return value;
    }
    auto caps() const -> pb::PlaybackCapabilitySet {
        pb::PlaybackCapabilitySet value{1,
                                        {"cuexis.chart.v5", "cuexis.animation.clip.v2",
                                         "cuexis.animation.layers.v1", "cuexis.behavior.event.v2",
                                         "cuexis.material.snapshot.v1",
                                         "cuexis.render.visibility.v1", "cuexis.source.cxt.v2"}};
        value.ids.push_back("cuexis.gameplay.rpa.v1");
        return value;
    }
    auto load(pb::PlaybackSession& session, std::string id = "compiled.realtime") const -> void {
        auto entry = ok(cuexis::playback::experimental::fromGameplayPacked(
            std::move(id), "gameplay/realtime", realtimeBytes, configuration, descriptors, provider,
            pb::GameplayPrepareIntent::Presentation));
        auto pending = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
        REQUIRE(pending);
        REQUIRE(session.commit(std::move(*pending)));
    }
    static auto clock() -> pb::ClockObservation {
        return {"test.clock",
                1,
                1,
                0,
                1000,
                0,
                pb::ClockFramePosition{3000000, 1000000},
                pb::ClockFramePosition{3000000, 1000000},
                {},
                pb::ClockPlaybackState::Playing,
                pb::ClockQuality::Exact,
                false,
                false,
                false};
    }
    static auto mapping() -> pb::ClockMappingConfiguration {
        return {{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    }
};

void startSession(pb::PlaybackSession& session, const CompiledRealtimeFixture& fixture) {
    fixture.load(session);
    const pb::GameplayExecutionContext execution{1, 1, 1};
    REQUIRE(cuexis::playback::experimental::beginRealtimeGameplay(
        session, {1000, 100, 64, "", true}, fixture.mapping(), execution, "test.clock"));
}

auto closedBatch() -> pb::GameplayClosedBatch {
    return {{5}, {6}, 0, 0, 1, 1, {{input(), 0}}, false, 0};
}
auto prefixDelivery(pb::GameplayExecutionContext execution, std::uint64_t sequence)
    -> pb::GameplayCaptureDelivery {
    return {execution, sequence, pb::GameplayCapturePrefix{{3000000}}};
}
} // namespace
