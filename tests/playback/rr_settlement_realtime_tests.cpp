// T-14 S4-3 realtime settlement fixture. The carrier is a real T-13 compiled v5 capsule: the
// RPA execution identity is an admission input to `compilePreparedArtifact`, the Writer encodes
// it, and the public `fromGameplayPacked` path re-decodes it. No test seam rewrites the prepared
// handle and no legacy GameplayContent is used.

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/playback/execution_host_access.hpp>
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

#include "../../app/execution_host/session_worker.hpp"
#include "playback_settlement_internal.hpp"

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

    explicit CompiledRealtimeFixture() {
        const auto tests = Path{CUEXIS_SOURCE_DIR} / "tests";
        const auto assetsRoot =
            tests / "fixtures/chart_format_update/cfu_f_reference_project/assets";
        const auto twins = tests / "gameplay_packed/fixtures";
        auto indexed = readAssets(assetsRoot, "main");
        provider = ok(content::FilesystemContentProvider::create({{"main", assetsRoot}}));
        for (const auto& row : indexed) {
            const auto type =
                row.type == gp::ResourceAssetType::texture    ? pb::PlaybackAssetType::Texture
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
        const auto realtimeText =
            readFixture(tests / "playback/fixtures/compiled_hold_units.chart.json");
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

TEST_CASE("rr_s4_3_realtime_immediate_advance_returns_its_settlement",
          "[playback][judgement][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    fixture.load(session);
    const pb::GameplayExecutionContext execution{1, 1, 1};
    REQUIRE(cuexis::playback::experimental::beginRealtimeGameplay(
        session, {1000, 100, 64, "", true}, fixture.mapping(), execution, "test.clock"));
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const auto clock = fixture.clock();
    REQUIRE(
        pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()}, clock, 0));
    REQUIRE(pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1), clock,
                                                      0, buffer));
    auto reply = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    if (!reply)
        UNSCOPED_INFO(reply.error().code() << ": " << reply.error().message());
    REQUIRE(reply);
    CHECK(reply->decision.disposition == pb::GameplayAdvanceDisposition::Executed);
    REQUIRE(reply->settlement);
    CHECK(reply->settlement->run == pb::GameplayRunKey{execution.sessionScope, execution.runEpoch});
    CHECK(reply->settlement->outcome.status == pb::GameplayAdvanceStatus::Completed);
    CHECK(reply->settlement->outcome.score.has_value());
    CHECK(buffer.at(0).has_value());
}

TEST_CASE("rr_s4_3_realtime_waiting_advance_settles_from_capture",
          "[playback][judgement][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const pb::GameplayExecutionContext execution{1, 1, 1};
    const auto clock = fixture.clock();
    auto waiting = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    REQUIRE(waiting);
    CHECK(waiting->decision.disposition == pb::GameplayAdvanceDisposition::Waiting);
    CHECK_FALSE(waiting->settlement);
    auto closed =
        pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()}, clock, 0);
    REQUIRE(closed);
    auto captured = pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1),
                                                              clock, 0, buffer);
    REQUIRE(captured);
    REQUIRE(captured->settlement);
    CHECK(captured->settlement->run ==
          pb::GameplayRunKey{execution.sessionScope, execution.runEpoch});
    CHECK(captured->settlement->outcome.status == pb::GameplayAdvanceStatus::Completed);
    CHECK(captured->settlement->outcome.score.has_value());
    CHECK(buffer.at(0).has_value());
}

TEST_CASE("rr_s4_3_realtime_settlement_rejects_wrong_context_and_buffer",
          "[playback][judgement][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    const pb::GameplayExecutionContext execution{1, 1, 1};
    const auto clock = fixture.clock();
    SECTION("wrong execution context") {
        pb::PlaybackSession session{fixture.caps()};
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        const pb::GameplayAdvanceRequest wrong{
            pb::GameplayExecutionContext{1, 1, execution.runEpoch + 1}, 1, 0,
            pb::GameplayTick{3000000}};
        auto rejected =
            pb::experimental::requestGameplayAdvanceSettlement(session, wrong, clock, 0, buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "host.rpa.context_stale");
    }
    SECTION("moved-from buffer") {
        pb::PlaybackSession session{fixture.caps()};
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        auto moved = std::move(buffer);
        auto rejected = pb::experimental::advanceGameplay(
            session, pb::GameplayTick{3000050},
            pb::GameplayRunKey{execution.sessionScope, execution.runEpoch}, buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "playback.gameplay.invalid");
        CHECK(errorContextValue(rejected.error(), "reason") == "empty_buffer");
        CHECK(moved.at(0) == std::nullopt);
    }
    SECTION("capacity differs from the prepared run") {
        pb::PlaybackSession session{fixture.caps()};
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        REQUIRE(pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()},
                                                         clock, 0));
        REQUIRE(pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1),
                                                          clock, 0, buffer));
        const auto cut = ok(pb::experimental::queryGameplayStopCut(session));
        auto& state = pb::detail::GameplaySettlementAccess::stateForTest(buffer);
        const auto capacity = state.capacity;
        state.capacity = capacity + 1;
        auto rejected =
            pb::experimental::advanceGameplay(session, pb::GameplayTick{3000050}, cut.run, buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "playback.gameplay.invalid");
        CHECK(errorContextValue(rejected.error(), "reason") == "capacity");
        state.capacity = capacity;
    }
    SECTION("wrong run") {
        pb::PlaybackSession session{fixture.caps()};
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        REQUIRE(pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()},
                                                         clock, 0));
        REQUIRE(pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1),
                                                          clock, 0, buffer));
        const auto cut = ok(pb::experimental::queryGameplayStopCut(session));
        auto rejected = pb::experimental::advanceGameplay(
            session, pb::GameplayTick{3000050},
            pb::GameplayRunKey{cut.run.sessionScope, cut.run.runEpoch + 1}, buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "session.mutation_rejected");
        CHECK(errorContextValue(rejected.error(), "reason") == "run_mismatch");
    }
}

TEST_CASE("rr_s4_3_realtime_stop_uses_the_real_ingress_upper_bound",
          "[playback][judgement][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const pb::GameplayExecutionContext execution{1, 1, 1};
    const auto clock = fixture.clock();
    REQUIRE(
        pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()}, clock, 0));
    REQUIRE(pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1), clock,
                                                      0, buffer));
    auto executed = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    REQUIRE(executed);
    REQUIRE(executed->decision.disposition == pb::GameplayAdvanceDisposition::Executed);
    auto query = pb::experimental::queryGameplayStopCut(session);
    REQUIRE(query);
    CHECK(query->run.sessionScope != 0);
    auto stopped = pb::experimental::advanceGameplayStopCut(
        session, {query->run, query->acceptedThrough, pb::GameplayTick{3050000}}, buffer);
    REQUIRE(stopped);
    CHECK(stopped->status == pb::GameplayAdvanceStatus::Completed);
}

TEST_CASE("CLK-02 the production StopCut query has no accepted cursor before ingress",
          "[compiled-clock][playback][judgement][rr][settlement][clk-02]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);

    // No capture has been received yet, so the bound run has no accepted ingress cursor. The
    // empty prefix is therefore distinct from an accepted cursor at sequence zero; the sequence
    // zero side stays blocked while the production capture cursor reports nothing (see card).
    auto empty = ok(pb::experimental::queryGameplayStopCut(session));
    CHECK(empty.run.sessionScope != 0);
    CHECK_FALSE(empty.acceptedThrough.has_value());
}

TEST_CASE("rr_s4_3_realtime_compiled_owner_state_and_effects",
          "[playback][judgement][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const pb::GameplayExecutionContext execution{1, 1, 1};
    const auto clock = fixture.clock();

    auto initial = ok(cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session));
    // The v3 runtime has no legacy RPA logical state; the ordinal starts at the initial value.
    REQUIRE(initial.reconciliationOrdinal.has_value());
    CHECK(*initial.reconciliationOrdinal == 0);

    REQUIRE(
        pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch()}, clock, 0));
    REQUIRE(pb::experimental::captureGameplayDelivery(session, prefixDelivery(execution, 1), clock,
                                                      0, buffer));
    auto executed = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    REQUIRE(executed);
    REQUIRE(executed->settlement);

    auto effects = ok(cuexis::playback::detail::ExecutionHostAccess::executionStepEffects(session));
    REQUIRE(effects.sealedFactCursor.has_value());
    CHECK(*effects.sealedFactCursor == executed->settlement->outcome.written);
    CHECK(effects.foldedFactCursor == effects.sealedFactCursor);
    REQUIRE(effects.position.has_value());
    CHECK(*effects.position == 3000000);
}

TEST_CASE("rr_s4_3_realtime_worker_post_rejection_keeps_owner_buffer",
          "[playback][judgement][rr][settlement][s4-3][realtime][worker]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const pb::GameplayExecutionContext execution{1, 1, 1};
    const auto clock = fixture.clock();

    pb::detail::SessionWorkerConfiguration configuration{};
    configuration.capacity = 2;
    configuration.controlReserve = 1;
    configuration.stepCapacity = 2;
    configuration.stepReserve = 1;
    configuration.frameCapacity = 1;
    configuration.feedbackCapacity = 1;
    configuration.receiptCapacity = 1;
    configuration.testOnly = true;
    configuration.monotonicNow = [] { return std::int64_t{0}; };
    auto worker = ok(pb::detail::SessionWorker::create(std::move(configuration)));
    // Fill the one non-control slot without acknowledging it; the next settlement post must be
    // refused before the owning buffer is moved into the channel.
    auto fill = worker->post(pb::detail::SessionInspect{});
    REQUIRE(fill);
    pb::detail::GameplaySettlementCommand command{
        std::move(buffer),
        pb::detail::SessionCaptureDelivery{{execution, 0, closedBatch()}, clock}};
    auto rejected = worker->postSettlement(command);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "host.rpa.capacity_exceeded");
    CHECK(pb::detail::GameplaySettlementAccess::stateForTest(command.buffer).capacity > 0);
    // Free the slot, then let the unprepared worker reject the settlement through its normal
    // reply. The reply must retain both the original diagnostic and the owning buffer.
    worker->waitForReply(*fill, std::chrono::seconds{1});
    static_cast<void>(worker->acknowledge(*fill));
    auto accepted = worker->postSettlement(command);
    REQUIRE(accepted);
    worker->waitForReply(*accepted, std::chrono::seconds{1});
    auto reply = worker->takeSettlement(*accepted);
    REQUIRE(reply);
    REQUIRE(*reply);
    CHECK((*reply)->error.has_value());
    CHECK((*reply)->buffer != nullptr);
    static_cast<void>(worker->acknowledge(*accepted));

    // The advance dispatch failure path must also retain the original diagnostic and buffer.
    auto advanceBuffer = std::move(*(*reply)->buffer);
    pb::detail::GameplaySettlementCommand advanceCommand{
        std::move(advanceBuffer), pb::detail::SessionCoherentAdvance{execution, 2, 0, clock}};
    auto advancePosted = worker->postSettlement(advanceCommand);
    REQUIRE(advancePosted);
    worker->waitForReply(*advancePosted, std::chrono::seconds{1});
    auto advanceReply = worker->takeSettlement(*advancePosted);
    REQUIRE(advanceReply);
    REQUIRE(*advanceReply);
    CHECK((*advanceReply)->error.has_value());
    CHECK((*advanceReply)->buffer != nullptr);
    static_cast<void>(worker->acknowledge(*advancePosted));
    worker->requestShutdown();
}

TEST_CASE("compiled realtime first presentation sample uses settlement history",
          "[playback][gameplay][settlement][compiled][sample]") {
    CompiledRealtimeFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    startSession(session, fixture);
    auto sampled = cuexis::playback::experimental::sampleGameplayPresentation(
        session, pb::GameplayPresentationTick{0}, pb::RuntimeFrame{0.0, 0.0, 0});
    if (!sampled)
        UNSCOPED_INFO(sampled.error().code() << ": " << sampled.error().message());
    REQUIRE(sampled);
    auto source = session.presentationSource();
    REQUIRE(source);
}