// T-17 session-layer correctness cases: Prepared owner lifetime, unload state, and
// Presentation/GameplayOnly validity plus independent commit eligibility.

#include "playback_candidate_internal.hpp"
#include "playback_gameplay_fixture.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#include <cuexis/playback/prepared_presentation_access.hpp>

#include <cuexis/content/content_provider.hpp>
#include <cuexis/playback/control_proof.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

using cuexis::playback::GameplayPrepareIntent;
using cuexis::playback::PlaybackMode;
using cuexis::playback::PlaybackSession;
using cuexis::playback::PlaybackSource;
using cuexis::playback::PreparedPlayback;
using cuexis::playback::SessionState;

[[nodiscard]] auto capabilities() -> cuexis::playback::PresentationCapabilities {
    return cuexis::playback::PresentationCapabilities{
        .opaquePass = true,
        .transparentPass = true,
        .linearTexture = true,
        .srgbTexture = true,
        .straightAlphaBlend = true,
        .backFaceCulling = true,
        .doubleSided = true,
        .debugPass = true,
        .maxResourceBytes = 64ULL * 1024ULL * 1024ULL,
        .maxTotalDecodedBytes = 512ULL * 1024ULL * 1024ULL,
        .maxTextureDimension = 8192,
        .maxMeshVertices = 1'048'576,
        .maxMeshIndices = 3'145'728,
    };
}

[[nodiscard]] auto gameplayOnlySource(bool withAudio)
    -> std::pair<PlaybackSource, std::vector<std::byte>> {
    playback_gameplay_fixture::TestContent content;
    std::vector<cuexis::playback::PlaybackAssetDescriptor> assets;
    std::vector<std::byte> audioBytes;
    std::shared_ptr<cuexis::content::IContentProvider> provider;
    if (withAudio) {
        content.chart.mainMusic = cuexis::chart::AssetId{"audio.main"};
        content.chart.resourceClosure.resources = {
            {cuexis::chart::AssetId{"audio.main"},
             cuexis::chart::CanonicalResourceUseKind::MainMusic}};
        audioBytes.assign(64, std::byte{0x5A});
        auto created =
            cuexis::content::MemoryContentProvider::create({{"main", "music.bin", audioBytes}});
        REQUIRE(created);
        provider = std::move(*created);
        assets.push_back(cuexis::playback::PlaybackAssetDescriptor{
            .id = "audio.main",
            .type = cuexis::playback::PlaybackAssetType::Audio,
            .rootId = "main",
            .logicalSource = "music.bin",
            .dependencies = {},
        });
    } else {
        auto created = cuexis::content::MemoryContentProvider::create({});
        REQUIRE(created);
        provider = std::move(*created);
    }
    auto source = cuexis::playback::experimental::fromGameplayPacked(
        "t17", "compiled/main.packed", content.packed(), content.config, std::move(assets),
        std::move(provider), GameplayPrepareIntent::GameplayOnly);
    REQUIRE(source);
    return {std::move(*source), std::move(audioBytes)};
}

} // namespace

TEST_CASE("rr_session_prepared_owner", "[playback][t17][candidate][prepared-owner]") {
    using Access = cuexis::playback::detail::CandidateMetadataAccess;

    // Empty and moved-from objects are invalid; accessors follow that answer.
    {
        PreparedPlayback empty;
        CHECK_FALSE(empty.valid());
        CHECK(empty.contentInfo() == nullptr);
        CHECK_FALSE(empty.semanticIdentity().has_value());
        CHECK_FALSE(empty.mainMusicSource().has_value());
    }

    // A live session owns the lease: materialization dereferences the owner exactly once.
    {
        auto session = std::make_unique<PlaybackSession>();
        auto prepared = session->prepareLoad(playback_gameplay_fixture::presentation(),
                                             PlaybackMode::ChartClock);
        REQUIRE(prepared);
        REQUIRE(prepared->valid());
        CHECK(Access::preparedOwnerDereferences(*prepared) == 0);
        auto candidate = cuexis::playback::detail::PreparedPresentationAccess::build(
            *prepared, capabilities(), {}, 1, 1, 1);
        REQUIRE(candidate);
        CHECK(Access::preparedOwnerDereferences(*prepared) == 1);

        // Controlled pre-invalid internal state: expired lease must fail before the owner is
        // dereferenced.
        Access::expirePreparedOwnerLease(*prepared);
        const auto stale = cuexis::playback::detail::PreparedPresentationAccess::build(
            *prepared, capabilities(), {}, 1, 1, 1);
        REQUIRE_FALSE(stale);
        CHECK(stale.error().code() == "host.rpa.context_stale");
        CHECK(Access::preparedOwnerDereferences(*prepared) == 1);
        REQUIRE(session->unload());
    }

    // Real session destruction: the weak lease expires; materialize reports the existing checked
    // error without dereferencing the dangling owner.
    {
        auto session = std::make_unique<PlaybackSession>();
        auto prepared = session->prepareLoad(playback_gameplay_fixture::presentation(),
                                             PlaybackMode::ChartClock);
        REQUIRE(prepared);
        REQUIRE(prepared->valid());
        session.reset();
        const auto dereferences = Access::preparedOwnerDereferences(*prepared);
        const auto stale = cuexis::playback::detail::PreparedPresentationAccess::build(
            *prepared, capabilities(), {}, 1, 1, 1);
        REQUIRE_FALSE(stale);
        CHECK(stale.error().code() == "host.rpa.context_stale");
        CHECK(Access::preparedOwnerDereferences(*prepared) == dereferences);
        // Releasing the Prepared after the session is the reverse-order path and must be safe.
        *prepared = PreparedPlayback{};
    }

    // Reverse order still works: Prepared destroyed before its session.
    {
        auto session = std::make_unique<PlaybackSession>();
        auto prepared = session->prepareLoad(playback_gameplay_fixture::presentation(),
                                             PlaybackMode::ChartClock);
        REQUIRE(prepared);
        *prepared = PreparedPlayback{};
        REQUIRE(session->unload());
    }

    // Moved-from and off-thread objects are invalid; the moved-to object stays valid.
    {
        PlaybackSession session;
        auto prepared = session.prepareLoad(playback_gameplay_fixture::presentation(),
                                            PlaybackMode::ChartClock);
        REQUIRE(prepared);
        PreparedPlayback moved = std::move(*prepared);
        CHECK_FALSE(prepared->valid());
        CHECK(moved.valid());
        bool offThreadInvalid = false;
        std::thread worker{[&] { offThreadInvalid = !moved.valid(); }};
        worker.join();
        CHECK(offThreadInvalid);
        CHECK(moved.valid());
        CHECK(moved.contentInfo() != nullptr);
        REQUIRE(session.commit(std::move(moved)));
    }
}

TEST_CASE("rr_gameplay_only_accept", "[playback][t17][candidate][gameplay-only]") {
    // Presentation prepared content stays valid, readable and committable in the same session.
    {
        PlaybackSession session;
        auto prepared = session.prepareLoad(playback_gameplay_fixture::presentation(),
                                            PlaybackMode::ChartClock);
        REQUIRE(prepared);
        CHECK(prepared->valid());
        REQUIRE(prepared->contentInfo() != nullptr);
        CHECK(prepared->contentInfo()->chartId == "019b0000-0000-7abc-8def-000000000001");
        CHECK(prepared->semanticIdentity().has_value());
        CHECK(prepared->presentationManifest() != nullptr);
        CHECK_FALSE(prepared->mainMusicSource().has_value());
        REQUIRE(session.commit(std::move(*prepared)));
        CHECK(*session.state() == SessionState::Ready);
    }

    // GameplayOnly content is valid without a Runtime or World and answers content/identity
    // accessors from the actual prepared content.
    {
        auto [source, unusedBytes] = gameplayOnlySource(false);
        static_cast<void>(unusedBytes);
        PlaybackSession session{{.version = 1, .ids = {}}};
        auto prepared = session.prepareLoad(std::move(source), PlaybackMode::ChartClock);
        REQUIRE(prepared);
        CHECK(prepared->valid());
        REQUIRE(prepared->contentInfo() != nullptr);
        CHECK(prepared->contentInfo()->chartId == "019b0000-0000-7abc-8def-000000000001");
        CHECK(prepared->semanticIdentity().has_value());
        CHECK_FALSE(prepared->mainMusicSource().has_value());
        // Presentation ability is checked separately from content validity.
        CHECK(prepared->validatePresentation(capabilities(), {}).diagnostics.hasErrors());
        const auto noPresentation = cuexis::playback::detail::PreparedPresentationAccess::build(
            *prepared, capabilities(), {}, 1, 1, 1);
        REQUIRE_FALSE(noPresentation);
        CHECK(noPresentation.error().code() == "host.rpa.device_failed");
        REQUIRE(session.commit(std::move(*prepared)));
        CHECK(*session.state() == SessionState::Ready);
        CHECK_FALSE(session.update({.chartTimeMs = 1.0}));
        CHECK_FALSE(session.extractFrame({640, 480}));
        REQUIRE(cuexis::playback::experimental::advanceGameplay(session, {20}, {20}, {20, 0, 0}));
        CHECK_FALSE(
            cuexis::playback::experimental::gameplayAdvanceReceipt(session)->runtimeUpdated);
    }

    // A valid audio resource is available; missing audio is not a content-invalid result.
    {
        auto [source, audioBytes] = gameplayOnlySource(true);
        PlaybackSession session{{.version = 1, .ids = {}}};
        auto prepared = session.prepareLoad(std::move(source), PlaybackMode::HostClock);
        REQUIRE(prepared);
        CHECK(prepared->valid());
        REQUIRE(prepared->contentInfo() != nullptr);
        REQUIRE(prepared->contentInfo()->mainMusicAssetId.has_value());
        CHECK(*prepared->contentInfo()->mainMusicAssetId == "audio.main");
        auto music = prepared->mainMusicSource();
        REQUIRE(music.has_value());
        CHECK(music->assetId == "audio.main");
        CHECK(music->bytes.size() == audioBytes.size());
        REQUIRE(session.commit(std::move(*prepared)));
        CHECK(*session.state() == SessionState::Ready);
    }

    // Commit eligibility is checked independently from content validity.
    {
        auto [source, unusedBytes] = gameplayOnlySource(false);
        static_cast<void>(unusedBytes);
        PlaybackSession owner;
        auto prepared = owner.prepareLoad(std::move(source), PlaybackMode::ChartClock);
        REQUIRE(prepared);
        REQUIRE(prepared->valid());
        PlaybackSession other;
        const auto wrongSession = other.commit(std::move(*prepared));
        REQUIRE_FALSE(wrongSession);
        CHECK(wrongSession.error().code() == "playback.prepared.wrong_session");
        CHECK(prepared->valid());
        CHECK(*other.state() == SessionState::Empty);
        REQUIRE(owner.commit(std::move(*prepared)));
        CHECK(*owner.state() == SessionState::Ready);
    }

    // A still-valid prepared object can be rejected because its session generation moved on.
    {
        PlaybackSession session;
        REQUIRE(session.load(playback_gameplay_fixture::presentation(), PlaybackMode::ChartClock));
        const auto chartId = session.contentInfo();
        REQUIRE(chartId);
        auto prepared = session.prepareReload(
            playback_gameplay_fixture::presentation(),
            {.chartTimeMs = 1.0, .simulationDeltaTimeMs = 0.0, .timeDiscontinuityId = 0},
            cuexis::playback::ReloadPolicy::KeepChartTime);
        REQUIRE(prepared);
        REQUIRE(prepared->valid());
        REQUIRE(session.update({.chartTimeMs = 2.0}));
        const auto stale = session.commit(std::move(*prepared));
        REQUIRE_FALSE(stale);
        CHECK(stale.error().code() == "playback.prepared.stale");
        CHECK(prepared->valid());
        const auto unchanged = session.contentInfo();
        REQUIRE(unchanged);
        CHECK(unchanged->chartId == chartId->chartId);
        REQUIRE(session.update({.chartTimeMs = 3.0}));
    }
}

TEST_CASE("F501 active fence preserves prepared gameplay and blocks independent commit",
          "[playback][t17][candidate][gameplay-only]") {
    auto [source, unused] = gameplayOnlySource(false);
    static_cast<void>(unused);
    PlaybackSession session{{.version = 1, .ids = {}}};
    auto prepared = session.prepareLoad(std::move(source), PlaybackMode::ChartClock);
    REQUIRE(prepared);
    REQUIRE(prepared->valid());
    auto slots = cuexis::playback::detail::CandidateMetadataAccess::candidateSlots(session);
    REQUIRE_FALSE(slots.hostCommitAuthorized);
    slots.hostFence.emplace();
    const auto rejected = session.commit(std::move(*prepared));
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "host.rpa.control_pending");
    CHECK(prepared->valid());
    REQUIRE(*session.state() == SessionState::Empty);
    REQUIRE(slots.hostFence);
    slots.hostFence.reset();
    REQUIRE(session.commit(std::move(*prepared)));
    CHECK(*session.state() == SessionState::Ready);
}

TEST_CASE("F305 software retirement requires current capture and isolated audio evidence",
          "[playback][control]") {
    using namespace cuexis::playback;
    ControlReceipt proof{};
    proof.request.context.sessionScope = 11;
    proof.request.operationId = 23;
    proof.request.target.expectedGeneration = 31;
    const auto apply = [&](Participant participant, StepPhase phase) -> StepReceipt& {
        auto& step =
            proof.steps[static_cast<unsigned>(participant)][static_cast<unsigned>(phase)].emplace();
        step.request.key = {11, 23, participant, phase, 1};
        step.request.target = proof.request.target;
        step.status = StepStatus::applied;
        return step;
    };
    const auto evidence = [&] { return cuexis::playback::detail::retirementEvidence(proof); };
    REQUIRE_FALSE(evidence().captureCleared);
    REQUIRE_FALSE(evidence().audioCleared);
    auto& capture = apply(Participant::capture, StepPhase::cut);
    auto& isolation = apply(Participant::audio, StepPhase::isolate);
    isolation.effects.callbackIsolated = true;
    REQUIRE(evidence().captureCleared);
    REQUIRE_FALSE(evidence().audioCleared);
    auto& stop = apply(Participant::audio, StepPhase::stop);
    REQUIRE(evidence().audioCleared);
    SECTION("an isolated callback cannot compensate for a failed stop") {
        stop.status = StepStatus::failed;
        REQUIRE_FALSE(evidence().audioCleared);
    }
    SECTION("isolation must be confirmed by the callback") {
        isolation.effects.callbackIsolated = false;
        REQUIRE_FALSE(evidence().audioCleared);
    }
    SECTION("old operations, sessions and generations do not authorize retirement") {
        ++capture.request.key.sessionScope;
        ++stop.request.key.operationId;
        REQUIRE_FALSE(evidence().captureCleared);
        REQUIRE_FALSE(evidence().audioCleared);
        --stop.request.key.operationId;
        ++isolation.request.target.expectedGeneration;
        REQUIRE_FALSE(evidence().audioCleared);
    }
    SECTION("receipt keys have to match their slots") {
        capture.request.key.participant = Participant::software;
        isolation.request.key.phase = StepPhase::stop;
        REQUIRE_FALSE(evidence().captureCleared);
        REQUIRE_FALSE(evidence().audioCleared);
    }
    SECTION("nonparticipants require no evidence") {
        proof.request.participants = {false, true, false, false};
        proof.steps = {};
        REQUIRE(evidence().captureCleared);
        REQUIRE(evidence().audioCleared);
    }
}
