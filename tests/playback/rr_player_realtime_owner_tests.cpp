#include "player_realtime_owner.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include "../audio/fake_audio_transport.hpp"
#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "rr_host_settlement_test_access.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
using namespace cuexis;
using namespace cuexis::playback;

class OwnerRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    OwnerRenderer() {
        capabilities_ = inner_.capabilities();
        capabilities_.hostExtensionIds = {"cuexis.chart.v5",
                                          "cuexis.animation.clip.v2",
                                          "cuexis.animation.layers.v1",
                                          "cuexis.behavior.event.v2",
                                          "cuexis.material.snapshot.v1",
                                          "cuexis.render.visibility.v1",
                                          "cuexis.source.cxt.v2",
                                          "cuexis.presentation.frame-layout.v1",
                                          "cuexis.gameplay.rpa.v1"};
    }
    auto capabilities() const noexcept -> const PresentationCapabilities& override {
        return capabilities_;
    }
    auto identity() const noexcept -> presentation_renderer::RendererIdentity override {
        return inner_.identity();
    }
    auto prepare(PreparedPlayback& prepared, const PresentationRequest& request)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        return inner_.prepare(prepared, request);
    }
    auto prepareOwned(const PresentationCandidateInput& candidate)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        auto compatible = candidate;
        compatible.capabilities = inner_.capabilities();
        return inner_.prepareOwned(compatible);
    }
    auto accepts(const presentation_renderer::PreparedPresentation& candidate) const
        -> core::Result<void> override {
        return inner_.accepts(candidate);
    }
    void activate(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.activate(std::move(candidate));
    }
    void discard(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.discard(std::move(candidate));
    }
    bool hasActivePresentation() const noexcept override {
        return inner_.hasActivePresentation();
    }
    auto submit(const FrameSnapshot& snapshot, const render::RenderScene* debugScene = nullptr)
        -> core::Result<presentation_renderer::DrawSummary> override {
        return inner_.submit(snapshot, debugScene);
    }
    auto present() -> core::Result<void> override {
        return inner_.present();
    }
    auto resize(std::uint32_t width, std::uint32_t height) -> core::Result<void> override {
        return inner_.resize(width, height);
    }
    auto rebuild() -> core::Result<void> override {
        return inner_.rebuild();
    }
    auto close() -> core::Result<void> override {
        return inner_.close();
    }

  private:
    void detachCandidate(std::uint64_t, std::uint64_t,
                         const PresentationCandidateToken&) noexcept override {}
    presentation_renderer::TestPresentationRenderer inner_;
    PresentationCapabilities capabilities_;
};

auto nowUs() -> std::int64_t {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

auto audioOwnerSource() -> PlaybackSource {
    const auto read = [](const std::filesystem::path& path) {
        std::ifstream in{path, std::ios::binary};
        REQUIRE(in);
        std::string text{std::istreambuf_iterator<char>{in}, {}};
        std::vector<std::byte> bytes(text.size());
        std::memcpy(bytes.data(), text.data(), text.size());
        return bytes;
    };
    const auto assets =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project/assets";
    auto provider = content::MemoryContentProvider::create(
        {{"main", "meshes/triangle.mesh.bin", read(assets / "meshes/triangle.mesh.bin")},
         {"main", "materials/opaque.material.bin", read(assets / "materials/opaque.material.bin")},
         {"main", "audio/main.wav",
          read(std::filesystem::path{CUEXIS_SOURCE_DIR} /
               "assets/projects/stage1d_project/assets/audio/main.wav")}});
    REQUIRE(provider);
    std::string chartJson = R"({"format":"cuexis.chart","version":2,
    "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
    "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
    "audio":{"version":1,"mainMusic":{"domain":"asset","id":"audio.main"}},
    "camera":{"type":"perspective","fovY":60,"near":0.1,"far":1000,
    "pitch":0,"yaw":0,"roll":0,"defaultTransform":{"position":[0,0,-10]}},
    "templates":[],"behaviors":[],"objects":[{"id":"019b0000-0000-7abc-8def-000000000002","parent":null,
    "components":{"cuexis.transform":{"version":1,"position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]},
    "cuexis.renderable":{"version":1,"mesh":{"domain":"asset","id":"mesh"},"material":{"domain":"asset","id":"material"}}},"extensions":{}}],
    "requiredExtensions":[],"extensions":{}})";
    auto source = PlaybackSource::fromTypedProject(
        {.sourceId = "rr-f551-paused-reload",
         .chartJson = std::move(chartJson),
         .assets = {{.id = "mesh",
                     .type = PlaybackAssetType::Mesh,
                     .rootId = "main",
                     .logicalSource = "meshes/triangle.mesh.bin"},
                    {.id = "material",
                     .type = PlaybackAssetType::Material,
                     .rootId = "main",
                     .logicalSource = "materials/opaque.material.bin"},
                    {.id = "audio.main",
                     .type = PlaybackAssetType::Audio,
                     .rootId = "main",
                     .logicalSource = "audio/main.wav"}}},
        std::move(*provider));
    REQUIRE(source);
    return std::move(*source);
}
} // namespace

TEST_CASE("rr_f551 silent start presents zero without starting audio",
          "[player][realtime][owner][f551][audio][paused]") {
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.sourceMode = PlaybackMode::HostClock;
    settings.session.monotonicNow = nowUs;
    const ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    settings.realtime = detail::SessionRealtimeStart{
        {100000000, 20000, 64, "", true}, mapping, GameplayExecutionContext{1, 1, 1}, "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, ports(pumps));
    test_support::SessionTestContent gameplay;
    test_support::rpa(gameplay, mapping);
    auto started = owner.start(audioOwnerSource(), gameplay.content(), true);
    if (!started) {
        UNSCOPED_INFO(started.error().code() << ": " << started.error().message());
        for (const auto& entry : started.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(started);
    auto& host = owner.host();
    REQUIRE(host.hasAudio());
    CHECK(host.state() == detail::HostState::running);
    auto silent = host.audioPublication();
    REQUIRE(silent);
    CHECK(silent->clock.source.state != audio::PlaybackState::Playing);
    CHECK(silent->clock.source.positionMs == 0.0);

    const auto primed = host.establishInitialPresentation(
        0, {0.0, 0.0, host.context().clockSegment}, []() -> core::Result<bool> { return true; });
    REQUIRE(primed);
    CHECK(*primed);
    CHECK(host.state() == detail::HostState::running);
    CHECK_FALSE(host.pausedCut().has_value());

    const auto beforePausePublication = host.audioPublication();
    REQUIRE(beforePausePublication);
    const auto publicationAfter = [&](std::uint64_t sequence) -> core::Result<AudioPublication> {
        auto publication = host.audioPublication();
        const auto deadline = nowUs() + 500000;
        while (publication &&
               (publication->sequence <= sequence || !publication->sampleReady ||
                !publication->clock.sampleRate) &&
               publication->fault == AudioPublication::Fault::none && !publication->serviceError &&
               nowUs() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
            publication = host.audioPublication();
        }
        if (!publication)
            return core::unexpected(publication.error());
        if (publication->fault != AudioPublication::Fault::none || publication->serviceError)
            return core::unexpected(publication->serviceError.value_or(
                core::Error{"player.test.audio_owner", "Audio owner fault"}));
        if (publication->sequence <= sequence || !publication->clock.sampleRate ||
            !publication->sampleReady)
            return core::unexpected(
                core::Error{"player.test.audio_clock", "Audio publication did not refresh"});
        return *publication;
    };

    std::optional<AudioPublication> pausePublication;
    const auto clockSource = [&](const HostContext& context) -> core::Result<ClockObservation> {
        auto publication = publicationAfter(beforePausePublication->sequence);
        if (!publication)
            return core::unexpected(publication.error());
        pausePublication = *publication;
        ClockObservation value{};
        value.monotonicDomain = settings.realtime->monotonicDomain;
        value.segment = context.clockSegment;
        value.publicationSequence = publication->sequence;
        value.sampleMonotonicUs = publication->sampleMonotonicUs;
        value.validUntilMonotonicUs = publication->sampleMonotonicUs + 500000;
        value.presented =
            ClockFramePosition{publication->clock.presentedFrame, publication->clock.sampleRate};
        if (publication->maximumPresentedFrame)
            value.maximumPresented = ClockFramePosition{*publication->maximumPresentedFrame,
                                                        publication->clock.sampleRate};
        value.source = value.presented;
        value.playback = publication->clock.source.state == audio::PlaybackState::Playing
                             ? ClockPlaybackState::Playing
                         : publication->clock.source.state == audio::PlaybackState::Ended
                             ? ClockPlaybackState::EndOfStream
                         : publication->clock.source.state == audio::PlaybackState::Error
                             ? ClockPlaybackState::Failed
                             : ClockPlaybackState::Paused;
        value.errorBoundUs = publication->errorBoundUs > 20000 ? publication->errorBoundUs : 20000;
        value.quality = ClockQuality::Estimated;
        return value;
    };

    auto paused = host.pause(clockSource);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    CHECK(host.state() == detail::HostState::paused);
    const auto cut = host.pausedCut();
    REQUIRE(cut.has_value());
    CHECK(*cut == 0);
    REQUIRE(pausePublication.has_value());
    CHECK(pausePublication->clock.source.state == audio::PlaybackState::Paused);
    CHECK(pausePublication->clock.source.positionMs == 0.0);

    const auto finalPublication = publicationAfter(pausePublication->sequence);
    REQUIRE(finalPublication);
    CHECK(finalPublication->clock.source.state == audio::PlaybackState::Paused);
    CHECK(finalPublication->clock.source.positionMs == 0.0);
    REQUIRE(owner.close());
}

TEST_CASE("t14_s1_realtime_owner_stop_keeps_window_and_delivers_once",
          "[player][realtime][owner][stop][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::optional<detail::CompletedRun> completed;
    int finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](detail::CompletedRun&& run) {
        REQUIRE_FALSE(completed.has_value());
        ++finished;
        completed = std::move(run);
    };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.stop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));

    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE(owner.tick(clock));
    CHECK(owner.stopped() == false);

    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE(owner.host().capture(event));
    const auto stopSource = [&](const HostContext& context) {
        auto sample = fixture.clock();
        sample.segment = context.clockSegment;
        sample.publicationSequence = 2;
        sample.sampleMonotonicUs = nowUs();
        sample.validUntilMonotonicUs = sample.sampleMonotonicUs + 1000000;
        sample.source = {6000000, 1000000};
        sample.presented = sample.source;
        return core::Result<ClockObservation>{sample};
    };
    REQUIRE(owner.stop(stopSource));
    CHECK(owner.stopped());
    CHECK(owner.failed() == false);
    CHECK(owner.exitCode() == 0);
    REQUIRE(completed);
    CHECK(finished == 1);
    REQUIRE(owner.completedRun().has_value());
    // Stop must not force the process to exit: the owner is still open and can be closed later.
    CHECK(owner.closed() == false);
    const auto repeated = owner.stop(stopSource);
    CHECK_FALSE(repeated);
    CHECK(owner.exitCode() == 0);
    CHECK(finished == 1);
    auto eof = clock;
    eof.publicationSequence = clock.publicationSequence + 1;
    eof.playback = ClockPlaybackState::EndOfStream;
    CHECK_FALSE(owner.tick(eof));
    CHECK(finished == 1);
    REQUIRE(owner.close());
}

TEST_CASE("t14_realtime_owner_pause_seals_score_until_outer_completion",
          "[player][realtime][owner][pause][settlement][stop]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{}, stopDispatches{};
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (std::holds_alternative<detail::SessionStop>(command))
            ++stopDispatches;
    };
    unsigned events{}, finished{}, eventsAtFinish{};
    std::optional<detail::CompletedRun> completed;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent, const auto&) { ++events; };
    wired.onRunFinished = [&](detail::CompletedRun&& run) {
        ++finished;
        eventsAtFinish = events;
        completed = std::move(run);
    };
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    REQUIRE(owner.start(ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.pause-terminal", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation))));
    auto& host = owner.host();
    const GameplayRunKey key{host.context().sessionScope, host.context().runEpoch};
    const auto clockAt = [&](std::uint64_t sequence, std::int64_t position) {
        auto clock = fixture.clock();
        clock.segment = host.context().clockSegment;
        clock.publicationSequence = sequence;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
        clock.source = {position, 1000000};
        clock.presented = clock.source;
        return clock;
    };
    SECTION("Pause seals the prefix and Stop hands over the score without a StopCut") {
        REQUIRE(owner.tick(clockAt(1, 3000000)));
        REQUIRE(events == 0);
        REQUIRE(host.pause(clockAt(2, 5000000)));
        REQUIRE(host.state() == detail::HostState::paused);
        REQUIRE(events == 3);
        CHECK(finished == 0);
        CHECK_FALSE(owner.completedRun());
        CHECK_FALSE(owner.stopped());

        const auto source = [&](const HostContext&) -> core::Result<ClockObservation> {
            auto clock = clockAt(3, 5000000);
            clock.playback = ClockPlaybackState::Paused;
            return clock;
        };
        REQUIRE(owner.stop(GameplayTick{5000000}, source));
        CHECK(owner.stopped());
        CHECK_FALSE(owner.stop(source));
    }
    SECTION("Pause freezes the EOF tail even when the drain seals all obligations") {
        auto eof = clockAt(1, 5000000);
        eof.maximumPresented = eof.presented;
        eof.playback = ClockPlaybackState::EndOfStream;
        REQUIRE(host.beginTail(eof, {{1, 1}, 9000000, 0, "owner paused tail", true}));
        REQUIRE(host.pause(eof));
        REQUIRE(host.state() == detail::HostState::paused);
        REQUIRE(events == 3);
        const auto frozen = ok(host.inputTicks(eof));
        CHECK(frozen.horizon < host.tail()->terminalHorizon);
        CHECK(ok(host.inputTicks(eof)) == frozen);
        CHECK_FALSE(owner.completedRun());
        CHECK(finished == 0);
        REQUIRE(owner.stop(GameplayTick{frozen.observationTick}, {}));
        CHECK(owner.stopped());
    }
    SECTION("EOF needs an executed decision from this tail") {
        auto eof = clockAt(1, 5000000);
        eof.maximumPresented = eof.presented;
        eof.playback = ClockPlaybackState::EndOfStream;
        REQUIRE(host.beginTail(eof, {{1, 1}, 5000000, 0, "owner tail", true}));
        CHECK(finished == 0);
        const auto until = nowUs() + 1000000;
        bool reached = false;
        while (!reached && nowUs() < until) {
            auto decision = owner.tick(eof);
            if (!decision && decision.error().code() == "host.rpa.control_pending")
                continue;
            REQUIRE(decision);
            reached = owner.tailExecuted(*decision);
            if (!reached)
                continue;
            auto stale = *decision;
            stale.request.context.clockSegment = eof.segment;
            CHECK_FALSE(owner.tailExecuted(stale));
            auto waiting = *decision;
            waiting.disposition = GameplayAdvanceDisposition::Waiting;
            CHECK_FALSE(owner.tailExecuted(waiting));
        }
        REQUIRE(reached);
        REQUIRE(host.naturalSettled());
        CHECK(finished == 0);
        CHECK_FALSE(owner.completedRun());
        REQUIRE(owner.finishNatural());
        CHECK(owner.stopped());
        CHECK_FALSE(owner.finishNatural());
        CHECK_FALSE(owner.tick(eof));
        CHECK_FALSE(owner.stop(GameplayTick{5000000}, {}));
    }
    REQUIRE(owner.completedRun());
    CHECK(owner.completedRun()->run == key);
    REQUIRE(owner.close());
    CHECK(stopDispatches.load() == 0);
    CHECK(events == 3);
    CHECK(eventsAtFinish == 3);
    CHECK(finished == 1);
    REQUIRE(completed);
    CHECK(completed->run == key);
    const auto* score = std::get_if<GameplayNormalizedScoreResult>(&completed->result);
    REQUIRE(score);
    CHECK(score->score == 0);
    CHECK(score->mj + score->mc == 100);
}

TEST_CASE("t14_realtime_owner_silent_end_waits_for_natural_settlement_and_retry_resets",
          "[player][realtime][owner][silent-end][settlement][retry]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    unsigned events{}, finished{}, eventsAtFinish{};
    std::optional<detail::CompletedRun> completed;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent, const auto&) { ++events; };
    wired.onRunFinished = [&](detail::CompletedRun&& run) {
        ++finished;
        eventsAtFinish = events;
        completed = std::move(run);
    };
    auto settings = options();
    // The compiled fixture has no main-music lease. Its real presentation endpoint is before
    // 3s, while the hold remains unsettled until the capture frontier closes.
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.session.monotonicNow = [] { return nowUs() + 1000; };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    REQUIRE(owner.start(ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.silent-end", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation))));
    auto& host = owner.host();
    REQUIRE_FALSE(host.hasAudio());
    const GameplayRunKey key{host.context().sessionScope, host.context().runEpoch};
    const auto clockAt = [&](std::uint64_t sequence, std::int64_t position) {
        auto clock = fixture.clock();
        clock.segment = host.context().clockSegment;
        clock.publicationSequence = sequence;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
        clock.source = {position, 1000000};
        clock.presented = clock.source;
        return clock;
    };

    auto reached = owner.tick(clockAt(1, 3000000));
    REQUIRE(reached);
    CHECK(reached->request.horizon.value >= 3000000);
    CHECK(host.silentEndReached(3000000));
    CHECK(host.silentEndReached(reached->request.horizon.value));
    CHECK(host.state() == detail::HostState::running);
    CHECK_FALSE(host.naturalSettled());
    CHECK(events == 0);
    CHECK(finished == 0);
    CHECK_FALSE(owner.completedRun());
    CHECK_FALSE(owner.stopped());
    // Reaching the presentation end alone must not deliver a score or close the run.
    CHECK_FALSE(owner.finishNatural());
    CHECK(finished == 0);
    CHECK_FALSE(owner.stopped());

    REQUIRE(reached->verifiedExclusive);
    auto press = input();
    press.observationTick = {reached->verifiedExclusive->value};
    press.sequence = 1;
    REQUIRE(host.capture(press));
    auto release = input();
    release.action = GameplayInputAction::Release;
    release.observationTick = {reached->verifiedExclusive->value + 1};
    release.sequence = 2;
    REQUIRE(host.capture(release));

    auto sealed = owner.tick(clockAt(2, 5000000));
    REQUIRE(sealed);
    CHECK(host.silentEndReached(5000000));
    CHECK(host.silentEndReached(sealed->request.horizon.value));
    CHECK(host.naturalSettled());
    CHECK(host.state() == detail::HostState::running);
    const GameplayRunKey sealedKey{host.context().sessionScope, host.context().runEpoch};
    CHECK(sealedKey == key);
    CHECK(events > 0);
    CHECK(finished == 0);
    CHECK_FALSE(owner.completedRun());
    CHECK_FALSE(owner.stopped());

    SECTION("outer completion hands over the sealed score exactly once") {
        REQUIRE(owner.finishNatural());
        CHECK(owner.stopped());
        auto late = press;
        late.sequence = 3;
        late.observationTick = {5000001};
        const auto rejected = host.capture(late);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "host.rpa.control_pending");
        CHECK_FALSE(host.failedUnrecovered());
        CHECK(finished == 1);
        CHECK(eventsAtFinish == events);
        REQUIRE(owner.completedRun());
        CHECK(owner.completedRun()->run == key);
        REQUIRE(completed);
        CHECK(completed->run == key);
        const auto* score = std::get_if<GameplayNormalizedScoreResult>(&completed->result);
        REQUIRE(score);
        CHECK(score->score == 0);
        CHECK(score->mj + score->mc == 100);
        CHECK_FALSE(owner.finishNatural());
        CHECK(finished == 1);
        auto eof = clockAt(3, 5000000);
        eof.playback = ClockPlaybackState::EndOfStream;
        CHECK_FALSE(owner.tick(eof));
        REQUIRE(owner.close());
        CHECK(owner.exitCode() == 0);
    }

    SECTION("Retry discards the undelivered settled score and resets the run") {
        const auto old = host.context();
        REQUIRE(owner.retry());
        CHECK(host.state() == detail::HostState::running);
        CHECK(host.context().sessionScope == old.sessionScope);
        CHECK(host.context().runEpoch == old.runEpoch + 1);
        CHECK(host.context().clockSegment == old.clockSegment + 1);
        CHECK(host.context().controlSequence == old.controlSequence + 1);
        CHECK_FALSE(host.hasAudio());
        CHECK(host.silentEndReached(3000000));
        CHECK_FALSE(host.naturalSettled());
        CHECK_FALSE(owner.completedRun());
        CHECK_FALSE(owner.stopped());
        CHECK(finished == 0);
        CHECK_FALSE(completed);
        REQUIRE(owner.close());
        CHECK(finished == 0);
        CHECK_FALSE(owner.completedRun());
        CHECK(owner.exitCode() == 0);
    }
}

TEST_CASE("t14_s1_realtime_owner_close_without_stop_has_zero_result",
          "[player][realtime][owner][stop][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    int finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](detail::CompletedRun&&) { ++finished; };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.close-no-stop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    REQUIRE(owner.close());
    CHECK(finished == 0);
    CHECK_FALSE(owner.completedRun().has_value());
    CHECK(owner.exitCode() == 0);
}

TEST_CASE("t14_s1_realtime_owner_rejected_stop_is_terminal",
          "[player][realtime][owner][stop][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.stop-fail", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    // The caller's clock source fails before any host Stop work: the run is terminal, no result is
    // synthesized, and D-16's exit predicate turns non-zero.
    const auto badSource = [](const HostContext&) -> core::Result<ClockObservation> {
        return core::unexpected(core::Error{"test.clock.invalid", "Injected clock failure"});
    };
    const auto rejected = owner.stop(badSource);
    CHECK_FALSE(rejected);
    CHECK(owner.failed());
    CHECK(owner.exitCode() != 0);
    static_cast<void>(owner.close());
}

TEST_CASE("t14_s1_realtime_owner_close_first_error_latches_nonzero",
          "[player][realtime][owner][close][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.close-error", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    std::uint64_t attempts = 0;
    owner.testSetCloseAttempt([&]() -> core::Result<void> {
        ++attempts;
        if (attempts == 1)
            return core::unexpected(
                core::Error{"test.close.failed", "Injected first close failure"});
        return owner.host().close();
    });
    const auto closed = owner.close();
    CHECK(attempts >= 2);
    // A successful retry still returns success from close, but the first cleanup failure remains a
    // failed close in the D-16 predicate.
    REQUIRE(closed);
    CHECK(attempts == 2);
    CHECK(owner.testCloseAttempts() == 2);
    CHECK(owner.closed());
    REQUIRE(owner.testFirstCloseError().has_value());
    CHECK(owner.testFirstCloseError()->code() == "test.close.failed");
    REQUIRE(owner.close());
    CHECK(attempts == 2);
    CHECK(owner.testCloseAttempts() == 2);
    CHECK(owner.exitCode() != 0);
    owner.testSetCloseAttempt({});
}

TEST_CASE("t14_s1_realtime_owner_close_exhausts_bounded_retry_nonzero",
          "[player][realtime][owner][close][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.close-exhaust", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    owner.testSetCloseAttempt([]() -> core::Result<void> {
        return core::unexpected(
            core::Error{"test.close.exhausted", "Injected permanent close failure"});
    });
    const auto closed = owner.close();
    CHECK_FALSE(closed);
    CHECK(owner.testCloseAttempts() == 64);
    CHECK(owner.exitCode() != 0);
    owner.testSetCloseAttempt({});
}

TEST_CASE("t14_s1_realtime_owner_close_budget_is_lifetime_scoped",
          "[player][realtime][owner][close][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    unsigned hostCleanupRuns = 0;
    wired.beforeClosePhase = [&](player::ExecutionClosePhase phase) -> core::Result<void> {
        if (phase == player::ExecutionClosePhase::cleanup)
            ++hostCleanupRuns;
        return {};
    };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    constexpr std::uint32_t closeBudget = 64;
    std::uint32_t attemptCalls = 0;
    {
        player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
        auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
            "owner.close-budget", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
            fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
        REQUIRE(owner.start(std::move(source)));
        owner.testSetCloseAttempt([&]() -> core::Result<void> {
            ++attemptCalls;
            if (attemptCalls == 1)
                return core::unexpected(
                    core::Error{"test.close.first", "Injected first close failure"});
            return core::unexpected(
                core::Error{"test.close.later", "Injected later close failure"});
        });

        const auto firstClose = owner.close();
        REQUIRE_FALSE(firstClose);
        CHECK(firstClose.error().code() == "test.close.first");
        CHECK(attemptCalls == closeBudget);
        CHECK(owner.testCloseAttempts() == closeBudget);
        CHECK(owner.failed());
        CHECK(owner.exitCode() != 0);
        REQUIRE(owner.testFirstCloseError().has_value());
        CHECK(owner.testFirstCloseError()->code() == "test.close.first");
        CHECK_FALSE(owner.closed());

        const auto repeatedClose = owner.close();
        REQUIRE_FALSE(repeatedClose);
        CHECK(repeatedClose.error().code() == "test.close.first");
        CHECK(attemptCalls == closeBudget);
        CHECK(owner.testCloseAttempts() == closeBudget);
    }
    CHECK(attemptCalls == closeBudget);
    CHECK(hostCleanupRuns == 1);
}

TEST_CASE("t14_s1_realtime_owner_advance_failure_sets_exit_predicate",
          "[player][realtime][owner][tick][s1]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.advance-fail", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    auto bad = fixture.clock();
    bad.segment = owner.host().context().clockSegment + 99;
    bad.sampleMonotonicUs = nowUs();
    bad.validUntilMonotonicUs = bad.sampleMonotonicUs + 1000000;
    const auto advanced = owner.tick(bad);
    CHECK_FALSE(advanced);
    CHECK(owner.failed());
    CHECK(owner.exitCode() != 0);
    static_cast<void>(owner.close());
}

TEST_CASE("t14_s2_control_pending_with_real_pending_job_then_progress_does_not_latch_failure",
          "[player][realtime][owner][control-pending][s2]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.control-pending-progress", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;

    // A real ordinary session job is posted and left pending; the next advance observes
    // control_pending and lets the existing awaitSession drain it instead of latching.
    REQUIRE(owner.host().testPostPendingObservation());
    CHECK(owner.host().testHasPendingSessionJob());
    const auto observed = owner.tick(clock);
    REQUIRE_FALSE(observed);
    CHECK(observed.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(owner.host().failedUnrecovered());
    CHECK_FALSE(owner.failed());
    CHECK_FALSE(owner.host().testHasPendingSessionJob());

    const auto progressed = owner.tick(clock);
    REQUIRE(progressed);
    CHECK_FALSE(owner.host().failedUnrecovered());
    CHECK_FALSE(owner.failed());
    CHECK(owner.exitCode() == 0);
    static_cast<void>(owner.close());
}

TEST_CASE("t14_s2_control_pending_with_stuck_job_ends_with_explicit_terminal_error",
          "[player][realtime][owner][control-pending][s2]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> hold{false};
    std::atomic<bool> release{false};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.replyDeadline = std::chrono::milliseconds{1500};
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand&) {
        if (hold.load())
            while (!release.load())
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.control-pending-stuck", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;

    hold = true;
    REQUIRE(owner.host().testPostPendingObservation());
    std::optional<core::Error> terminal;
    for (int attempt = 0; attempt != 12; ++attempt) {
        const auto advanced = owner.tick(clock);
        if (advanced)
            continue;
        if (advanced.error().code() == "host.rpa.control_pending")
            continue;
        terminal = advanced.error();
        break;
    }
    REQUIRE(terminal.has_value());
    CHECK(terminal->code() == "host.rpa.control_pending_exhausted");
    CHECK(owner.host().failedUnrecovered());
    CHECK(owner.exitCode() != 0);
    release = true;
    hold = false;
    static_cast<void>(owner.close());
}

TEST_CASE("t14_s2_control_pending_drain_reply_failure_after_ack_does_not_latch_or_exhaust",
          "[player][realtime][owner][control-pending][s2]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.control-pending-drain-failure", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;

    // The reply is polled, acknowledged and the job slot cleared, but the drain still throws.
    // The job being empty means progress happened: it must not count toward exhaustion.
    owner.host().testFailNextDrainReplyAfterAck();
    REQUIRE(owner.host().testPostPendingObservation());
    const auto observed = owner.tick(clock);
    REQUIRE_FALSE(observed);
    CHECK(observed.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(owner.host().testHasPendingSessionJob());
    CHECK_FALSE(owner.host().failedUnrecovered());
    CHECK_FALSE(owner.failed());

    const auto progressed = owner.tick(clock);
    REQUIRE(progressed);
    CHECK_FALSE(owner.host().failedUnrecovered());
    CHECK(owner.exitCode() == 0);
    static_cast<void>(owner.close());
}

// R13: owner-level P-slot assertions. The same app-internal test probe the host case units use is
// applied to the PlayerRealtimeOwner lifecycle: start owns the one slot, take/return moves the same
// owning buffer, Stop returns it, an explicit Quit/close relinquishes it, a full session capacity
// rejection keeps it, and Quit never synthesizes a second result.
TEST_CASE("t14_r13_realtime_owner_p_slot_round_trip_relinquishes_on_close",
          "[player][realtime][owner][p-slot][r13]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.p-slot", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));

    // The load reply hands the unique P slot to the owner before the first run step.
    REQUIRE(player::HostSettlementTestAccess::owns(owner.host()));
    CHECK(player::HostSettlementTestAccess::recoveryCount(owner.host()) == 0);

    // Take and return the same owning buffer: the slot is empty in between and the returned buffer
    // is the same allocation, not a fresh replacement.
    auto taken = player::HostSettlementTestAccess::take(owner.host());
    const auto* bufferIdentity = &taken.dictionary();
    CHECK_FALSE(player::HostSettlementTestAccess::owns(owner.host()));
    auto held = std::make_shared<playback::GameplaySettlementBuffer>(std::move(taken));
    player::HostSettlementTestAccess::give(owner.host(), held);
    REQUIRE(player::HostSettlementTestAccess::owns(owner.host()));
    auto returned = player::HostSettlementTestAccess::take(owner.host());
    CHECK(&returned.dictionary() == bufferIdentity);
    auto returnedOwned = std::make_shared<playback::GameplaySettlementBuffer>(std::move(returned));
    player::HostSettlementTestAccess::give(owner.host(), returnedOwned);
    REQUIRE(player::HostSettlementTestAccess::owns(owner.host()));

    // Close (the caller's explicit Quit path) must relinquish the P slot instead of dropping the
    // owning buffer. The injected close attempt observes the host after its own cleanup.
    std::optional<bool> ownsAfterCloseCleanup;
    std::optional<std::size_t> recoveryAfterCloseCleanup;
    owner.testSetCloseAttempt([&]() -> core::Result<void> {
        auto closed = owner.host().close();
        if (closed) {
            ownsAfterCloseCleanup = player::HostSettlementTestAccess::owns(owner.host());
            recoveryAfterCloseCleanup =
                player::HostSettlementTestAccess::recoveryCount(owner.host());
        }
        return closed;
    });
    REQUIRE(owner.close());
    owner.testSetCloseAttempt({});
    CHECK(owner.closed());
    REQUIRE(ownsAfterCloseCleanup.has_value());
    CHECK_FALSE(*ownsAfterCloseCleanup);
    REQUIRE(recoveryAfterCloseCleanup.has_value());
    CHECK(*recoveryAfterCloseCleanup == 0);
    CHECK(owner.exitCode() == 0);
}

TEST_CASE("t14_r13_realtime_owner_stop_returns_p_slot_and_quit_delivers_no_second_result",
          "[player][realtime][owner][p-slot][quit][r13]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::optional<detail::CompletedRun> completed;
    int finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](detail::CompletedRun&& run) {
        REQUIRE_FALSE(completed.has_value());
        ++finished;
        completed = std::move(run);
    };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.p-slot-quit", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));

    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE(owner.tick(clock));
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE(owner.host().capture(event));

    const auto stopSource = [&](const HostContext& context) {
        auto sample = fixture.clock();
        sample.segment = context.clockSegment;
        sample.publicationSequence = 2;
        sample.sampleMonotonicUs = nowUs();
        sample.validUntilMonotonicUs = sample.sampleMonotonicUs + 1000000;
        sample.source = {6000000, 1000000};
        sample.presented = sample.source;
        return core::Result<ClockObservation>{sample};
    };
    REQUIRE(owner.stop(stopSource));
    CHECK(owner.stopped());
    CHECK(finished == 1);
    REQUIRE(completed.has_value());
    // Stop returns the Stop settlement buffer to the single owner P slot instead of losing it, so a
    // later run step could still take it (no second run exists here, but the slot is not leaked).
    CHECK(player::HostSettlementTestAccess::owns(owner.host()));
    CHECK(player::HostSettlementTestAccess::recoveryCount(owner.host()) == 0);

    // Explicit Quit after Stop: close is not a second terminal and must not re-deliver a result.
    std::optional<bool> ownsAfterCloseCleanup;
    owner.testSetCloseAttempt([&]() -> core::Result<void> {
        auto closed = owner.host().close();
        if (closed) {
            ownsAfterCloseCleanup = player::HostSettlementTestAccess::owns(owner.host());
        }
        return closed;
    });
    REQUIRE(owner.close());
    owner.testSetCloseAttempt({});
    CHECK(finished == 1);
    CHECK(owner.completedRun().has_value() == false);
    CHECK(owner.exitCode() == 0);
    REQUIRE(ownsAfterCloseCleanup.has_value());
    CHECK_FALSE(*ownsAfterCloseCleanup);
}

TEST_CASE("t14_r13_realtime_owner_full_session_capacity_keeps_p_slot",
          "[player][realtime][owner][p-slot][capacity][r13]") {
    CompiledRealtimeFixture fixture;
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto settings = options();
    settings.replyDeadline = std::chrono::seconds{2};
    settings.session.capacity = 8;
    settings.session.controlReserve = 1;
    settings.session.stepCapacity = 8;
    settings.session.stepReserve = 1;
    settings.session.receiptCapacity = 16;
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.p-slot-full", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(owner.host()));

    auto clock = fixture.clock();
    clock.segment = owner.host().context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = owner.tick(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == GameplayAdvanceDisposition::Waiting);
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE(owner.host().capture(event));

    // Fill every non-control session slot without acknowledging so the settlement post that the
    // capture delivery needs is refused by the real worker.
    std::vector<std::uint64_t> fills;
    const auto slots = settings.session.capacity - settings.session.controlReserve;
    for (std::size_t i = 0; i < slots; ++i) {
        auto posted =
            player::HostSettlementTestAccess::worker(owner.host()).post(detail::SessionInspect{});
        REQUIRE(posted);
        fills.push_back(*posted);
    }
    auto flushClock = clock;
    flushClock.publicationSequence = clock.publicationSequence + 1;
    flushClock.sampleMonotonicUs = nowUs();
    flushClock.validUntilMonotonicUs = flushClock.sampleMonotonicUs + 1000000;
    flushClock.source = {8000000, 1000000};
    flushClock.presented = flushClock.source;
    auto failed = owner.tick(flushClock);
    REQUIRE_FALSE(failed);
    CHECK(failed.error().code() == "host.rpa.capacity_exceeded");
    CHECK(player::HostSettlementTestAccess::owns(owner.host()));
    CHECK(player::HostSettlementTestAccess::recoveryCount(owner.host()) == 0);
    CHECK(owner.failed());
    CHECK(owner.exitCode() != 0);

    for (const auto id : fills) {
        player::HostSettlementTestAccess::worker(owner.host())
            .waitForReply(id, std::chrono::seconds{1});
        static_cast<void>(player::HostSettlementTestAccess::worker(owner.host()).acknowledge(id));
    }
    static_cast<void>(owner.close());
}

TEST_CASE("t14_t15_compiled_realtime_retry_reuses_A_and_starts_a_fresh_run",
          "[player][realtime][owner][retry]") {
    const auto audioBeforeRetry =
        GENERATE(audio::PlaybackState::Playing, audio::PlaybackState::Ended);
    CAPTURE(audioBeforeRetry);
    class RetryAudioDevice final : public detail::OwnedAudioDevice {
      public:
        RetryAudioDevice(audio::AudioClipStore& store, std::atomic<int>& advanceMs)
            : transport_(store), advanceMs_(advanceMs) {}
        auto transport() noexcept -> audio::IAudioTransport& override {
            return transport_;
        }
        auto isolateCallbacks() -> core::Result<bool> override {
            return transport_.snapshot().source.state != audio::PlaybackState::Playing;
        }
        auto recheckDevice() -> core::Result<void> override {
            // Advance on the audio owner. Like SDL, this transport rejects pause at EOF.
            return transport_.advance(advanceMs_.exchange(0));
        }

      private:
        test_support::FakeAudioTransport transport_;
        std::atomic<int>& advanceMs_;
    };
    class CountingProvider final : public content::IContentProvider {
      public:
        explicit CountingProvider(content::IContentProvider& delegate) : delegate_(delegate) {}
        auto readBlob(const content::ContentRequest& request)
            -> core::Result<content::ContentBlob> override {
            ++reads;
            if (deny)
                return core::unexpected(core::Error{"test.read_denied", "A is no longer readable"});
            return delegate_.readBlob(request);
        }
        std::atomic<unsigned> reads{};
        std::atomic<bool> deny{};

      private:
        content::IContentProvider& delegate_;
    };
    CompiledRealtimeFixture fixture{true};
    auto provider = std::make_shared<CountingProvider>(*fixture.provider);
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<int> advanceAudioMs{};
    auto wired = ports(pumps);
    wired.audioDevice = [&](audio::AudioClipStore& store)
        -> core::Result<std::unique_ptr<detail::OwnedAudioDevice>> {
        return std::unique_ptr<detail::OwnedAudioDevice>{
            std::make_unique<RetryAudioDevice>(store, advanceAudioMs)};
    };
    std::vector<detail::CompletedRun> completed;
    completed.reserve(2);
    wired.onRunFinished = [&](detail::CompletedRun&& run) { completed.push_back(std::move(run)); };
    unsigned aHits = 0, bHits = 0;
    HostContext a;
    wired.onSettlement = [&](GameplayRunKey run, GameplaySettlementEvent event, const auto&) {
        if (event.outcome == GameplayOutcome::Hit)
            ++(run.runEpoch == a.runEpoch ? aHits : bHits);
    };
    auto settings = options();
    settings.sourceMode = PlaybackMode::HostClock;
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    std::mutex audioCommandsMutex;
    std::vector<detail::AudioWorkerCommandKind> audioCommands;
    settings.audio.beforeDispatchForTest = [&](std::uint64_t, const auto& command) {
        const std::lock_guard lock{audioCommandsMutex};
        audioCommands.push_back(command.kind);
    };
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    auto started = owner.start(ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.retry", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, provider, GameplayPrepareIntent::Presentation)));
    if (!started) {
        UNSCOPED_INFO(started.error().code() << ": " << started.error().message());
        for (const auto& entry : started.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(started);
    REQUIRE(owner.host().hasAudio());
    const auto waitForAudio = [&](audio::PlaybackState state, double positionMs) {
        const auto deadline = nowUs() + 500000;
        auto publication = ok(owner.host().audioPublication());
        while ((publication.clock.source.state != state ||
                publication.clock.source.positionMs != positionMs) &&
               nowUs() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
            publication = ok(owner.host().audioPublication());
        }
        REQUIRE(publication.clock.source.state == state);
        REQUIRE(publication.clock.source.positionMs == positionMs);
        return publication.sequence;
    };
    waitForAudio(audio::PlaybackState::Playing, 0);
    a = owner.host().context();
    const auto initialReads = provider->reads.load();
    REQUIRE(initialReads > 0);
    provider->deny = true;
    const auto clockAt = [&](std::uint64_t sequence, std::int64_t position) {
        auto clock = fixture.clock();
        clock.segment = owner.host().context().clockSegment;
        clock.publicationSequence = sequence;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
        clock.source = {position, 1000000};
        clock.presented = clock.source;
        return clock;
    };
    auto key = input();
    // At 123 BPM the compiled hold head at beat 1 targets 487805 us.
    key.observationTick = {487805};
    REQUIRE(owner.host().capture(key));
    REQUIRE(owner.tick(clockAt(1, 500000)));
    REQUIRE(owner.tick(clockAt(2, 650000)));
    REQUIRE(aHits > 0);
    CHECK(completed.empty());
    // Leave further old input on the capture route without flushing it.
    key.observationTick = {975610};
    key.sequence = 2;
    REQUIRE(owner.host().capture(key));

    // The fixture decoder supplies a two-second clip. Both variants restart from nonzero audio.
    const int oldAudioPositionMs = audioBeforeRetry == audio::PlaybackState::Ended ? 2000 : 650;
    advanceAudioMs.store(oldAudioPositionMs);
    const auto oldAudioSequence = waitForAudio(audioBeforeRetry, oldAudioPositionMs);
    std::size_t retryAudioStart{};
    {
        const std::lock_guard lock{audioCommandsMutex};
        retryAudioStart = audioCommands.size();
    }
    REQUIRE(owner.retry());
    std::vector<detail::AudioWorkerCommandKind> retryAudioCommands;
    {
        const std::lock_guard lock{audioCommandsMutex};
        retryAudioCommands.assign(audioCommands.begin() +
                                      static_cast<std::ptrdiff_t>(retryAudioStart),
                                  audioCommands.end());
    }
    CHECK(retryAudioCommands ==
          std::vector<detail::AudioWorkerCommandKind>{detail::AudioWorkerCommandKind::fence,
                                                      detail::AudioWorkerCommandKind::prepareActive,
                                                      detail::AudioWorkerCommandKind::activate});
    CHECK(waitForAudio(audio::PlaybackState::Playing, 0) > oldAudioSequence);
    const auto b = owner.host().context();
    CHECK(b.sessionScope == a.sessionScope);
    CHECK(b.runEpoch == a.runEpoch + 1);
    CHECK(b.clockSegment == a.clockSegment + 1);
    CHECK(b.controlSequence == a.controlSequence + 1);
    CHECK(b.contentIdentity == a.contentIdentity);
    CHECK(b.resourceGeneration == a.resourceGeneration);
    CHECK(provider->reads == initialReads);
    CHECK(owner.host().state() == detail::HostState::running);
    CHECK_FALSE(owner.completedRun());
    CHECK(player::HostSettlementTestAccess::owns(owner.host()));
    auto archive = owner.host().archive();
    REQUIRE_FALSE(archive);
    CHECK(archive.error().code() == "codec.version_unsupported");

    auto zero = clockAt(1, 0);
    zero.playback = ClockPlaybackState::Paused;
    auto ticks = owner.host().inputTicks(zero);
    REQUIRE(ticks);
    CHECK(ticks->observationTick == 0);
    CHECK(ticks->presentationTick == 0);
    auto first = owner.tick(clockAt(2, 1000));
    REQUIRE(first);
    CHECK(first->request.context.runEpoch == b.runEpoch);
    REQUIRE(owner.stop([&](const HostContext&) { return clockAt(3, 1000000); }));
    REQUIRE(completed.size() == 1);
    CHECK(completed.front().run == GameplayRunKey{b.sessionScope, b.runEpoch});
    CHECK(bHits == 0);
    const auto* score = std::get_if<GameplayNormalizedScoreResult>(&completed.front().result);
    REQUIRE(score);
    CHECK(score->score == 0);
    CHECK(score->j == 0);
    CHECK(score->c == 0);
    REQUIRE(owner.retry());
    CHECK(owner.host().context() == b);
    CHECK(completed.size() == 1);
    CHECK(provider->reads == initialReads);
    REQUIRE(owner.close());
    CHECK(owner.exitCode() == 0);
}

TEST_CASE("t15_window_pause_polls_original_audio_fence_before_retry",
          "[player][realtime][owner][audio][f525][retry]") {
    CompiledRealtimeFixture fixture{true};
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> armed{}, release{};
    std::atomic<std::uint64_t> entered{};
    auto settings = options();
    settings.sourceMode = PlaybackMode::HostClock;
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    settings.audio.beforeDispatchForTest = [&](std::uint64_t id, const auto& command) {
        if (command.kind != detail::AudioWorkerCommandKind::fence || !armed.exchange(false))
            return;
        entered = id;
        const auto limit = nowUs() + 2'000'000;
        while (!release && nowUs() < limit)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
    };
    auto wired = ports(pumps);
#if !defined(NDEBUG)
    unsigned acknowledgements{};
    wired.audioAcknowledgedForTest = [&](std::uint64_t id) {
        if (entered == id)
            ++acknowledgements;
    };
#endif
    player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
    REQUIRE(owner.start(ok(cuexis::playback::experimental::fromGameplayPacked(
        "owner.window-pause", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation))));
    auto& host = owner.host();
    REQUIRE(host.hasAudio());
    const auto initial = host.context();
    armed = true;
    REQUIRE(
        host.beginWindowPause([&](const HostContext& context) -> core::Result<ClockObservation> {
            auto clock = fixture.clock();
            clock.segment = context.clockSegment;
            clock.source = ClockFramePosition{0, 1000000};
            clock.presented = clock.source;
            clock.sampleMonotonicUs = nowUs();
            clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
            return clock;
        }));
    const auto job = host.windowPauseJob();
    REQUIRE(job);
    const auto deadline = nowUs() + 1'000'000;
    while (!entered && nowUs() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    REQUIRE(entered.load() == *job);
    const auto accepted = host.context();
    CHECK(accepted.runEpoch == initial.runEpoch);
    const auto pumpCount = host.pumpCount();
    for (unsigned i = 0; i < 3; ++i) {
        const auto pending = host.pollWindowPause();
        REQUIRE(pending);
        CHECK_FALSE(*pending);
        CHECK(host.windowPauseJob() == job);
        CHECK(host.context() == accepted);
        CHECK(host.pumpCount() == pumpCount);
    }
    const auto refused = owner.retry();
    REQUIRE_FALSE(refused);
    CHECK(refused.error().code() == "host.rpa.control_pending");
    CHECK(host.context() == accepted);
    CHECK_FALSE(owner.failed());
#if !defined(NDEBUG)
    CHECK(acknowledgements == 0);
#endif
    release = true;
    const auto until = nowUs() + 2'000'000;
    while (host.windowPauseJob() && nowUs() < until) {
        const auto done = host.pollWindowPause();
        REQUIRE(done);
        if (!*done)
            host.waitFor(std::chrono::milliseconds{1});
    }
    REQUIRE_FALSE(host.windowPauseJob());
    REQUIRE(host.state() == detail::HostState::paused);
    REQUIRE(owner.retry());
    const auto restarted = host.context();
    CHECK(restarted.runEpoch == initial.runEpoch + 1);
    CHECK(restarted.sessionScope == initial.sessionScope);
    CHECK_FALSE(host.pollWindowPause());
    CHECK(host.context() == restarted);
    CHECK_FALSE(owner.completedRun());
    REQUIRE(owner.close());
    CHECK(owner.exitCode() == 0);
#if !defined(NDEBUG)
    CHECK(acknowledgements == 1);
#endif
}

TEST_CASE("t15_f525_close_budget_exhausted_before_late_audio_fence",
          "[player][realtime][owner][audio][f525][close][budget]") {
    constexpr auto kHostReplyDeadline = std::chrono::seconds{5};
    constexpr std::int64_t kCloseClockPastBudgetUs = 1'100'000;
    constexpr std::uint32_t kOwnerCloseBudget = 64;
    static_assert(
        kCloseClockPastBudgetUs <
        std::chrono::duration_cast<std::chrono::microseconds>(kHostReplyDeadline).count());

    struct AudioCounters final {
        std::atomic<unsigned> created{};
        std::atomic<unsigned> destroyed{};
        std::atomic<unsigned> pauseCalls{};
    };
    class TrackedAudioDevice final : public detail::OwnedAudioDevice {
      public:
        class TrackedTransport final : public audio::IAudioTransport {
          public:
            TrackedTransport(audio::AudioClipStore& store, std::atomic<unsigned>& pauseCalls)
                : inner_{store}, pauseCalls_{pauseCalls} {}
            auto load(audio::AudioClipHandle handle) -> core::Result<void> override {
                return inner_.load(handle);
            }
            auto play() -> core::Result<void> override {
                return inner_.play();
            }
            auto pause() -> core::Result<void> override {
                auto paused = inner_.pause();
                if (paused)
                    pauseCalls_.fetch_add(1, std::memory_order_release);
                return paused;
            }
            auto stop() -> core::Result<void> override {
                return inner_.stop();
            }
            auto seekMs(double positionMs) -> core::Result<void> override {
                return inner_.seekMs(positionMs);
            }
            auto unload() -> core::Result<void> override {
                return inner_.unload();
            }
            auto service() -> core::Result<void> override {
                return inner_.service();
            }
            auto snapshot() const noexcept -> audio::AudioClockSnapshot override {
                return inner_.snapshot();
            }
            auto metrics() const noexcept -> audio::AudioMetricsSnapshot override {
                return inner_.metrics();
            }
            auto effectiveSettings() const noexcept -> audio::EffectiveAudioSettings override {
                return inner_.effectiveSettings();
            }

          private:
            test_support::FakeAudioTransport inner_;
            std::atomic<unsigned>& pauseCalls_;
        };

        TrackedAudioDevice(audio::AudioClipStore& store, AudioCounters& counters)
            : transport_{store, counters.pauseCalls}, counters_{counters} {}
        ~TrackedAudioDevice() override {
            counters_.destroyed.fetch_add(1, std::memory_order_release);
        }
        auto transport() noexcept -> audio::IAudioTransport& override {
            return transport_;
        }
        auto isolateCallbacks() -> core::Result<bool> override {
            return transport_.snapshot().source.state != audio::PlaybackState::Playing;
        }
        auto recheckDevice() -> core::Result<void> override {
            return {};
        }

      private:
        TrackedTransport transport_;
        AudioCounters& counters_;
    };

    struct CloseFenceGate final {
        enum class Mode { idle, holdFence, holdForPump };

        std::mutex mutex;
        std::condition_variable cv;
        Mode mode{Mode::idle};
        bool fenceEntered{};
        bool pumpPermit{};
        std::atomic<unsigned> fenceDispatches{};
        std::atomic<unsigned> stopDispatches{};

        void armFence() {
            const std::lock_guard lock{mutex};
            fenceEntered = false;
            pumpPermit = false;
            mode = Mode::holdFence;
        }
        [[nodiscard]] auto waitForFence(std::chrono::milliseconds timeout) -> bool {
            std::unique_lock lock{mutex};
            return cv.wait_for(lock, timeout, [&] { return fenceEntered; });
        }
        void dispatch(detail::AudioWorkerCommandKind kind) {
            if (kind == detail::AudioWorkerCommandKind::fence)
                fenceDispatches.fetch_add(1, std::memory_order_relaxed);
            else if (kind == detail::AudioWorkerCommandKind::stop)
                stopDispatches.fetch_add(1, std::memory_order_relaxed);
            std::unique_lock lock{mutex};
            if (kind == detail::AudioWorkerCommandKind::fence && mode == Mode::holdFence) {
                fenceEntered = true;
                cv.notify_all();
                static_cast<void>(cv.wait_for(lock, std::chrono::seconds{3},
                                              [&] { return mode != Mode::holdFence; }));
                return;
            }
            if (mode == Mode::holdForPump) {
                static_cast<void>(cv.wait_for(lock, std::chrono::seconds{3}, [&] {
                    return pumpPermit || mode != Mode::holdForPump;
                }));
                if (pumpPermit)
                    pumpPermit = false;
            }
        }
        [[nodiscard]] auto releaseFence() -> bool {
            const std::lock_guard lock{mutex};
            if (mode != Mode::holdFence)
                return false;
            mode = Mode::holdForPump;
            cv.notify_all();
            return true;
        }
        [[nodiscard]] auto holdingForPump() -> bool {
            const std::lock_guard lock{mutex};
            return mode == Mode::holdForPump;
        }
        [[nodiscard]] auto permitOneAudio() -> bool {
            const std::lock_guard lock{mutex};
            if (mode != Mode::holdForPump)
                return false;
            pumpPermit = true;
            cv.notify_all();
            return true;
        }
        void abort() {
            const std::lock_guard lock{mutex};
            mode = Mode::idle;
            pumpPermit = true;
            cv.notify_all();
        }
    };
    struct GateRelease final {
        CloseFenceGate& gate;
        ~GateRelease() {
            gate.abort();
        }
    };

    CompiledRealtimeFixture fixture{true};
    OwnerRenderer renderer;
    std::atomic<unsigned> pumps{};
    AudioCounters counters;
    CloseFenceGate gate;
    std::atomic<std::int64_t> closeClockAdvanceUs{};
    std::atomic<unsigned> completedRuns{};
    unsigned fenceDispatchesAtStart{};
    unsigned stopDispatchesAtStart{};
    unsigned pauseCallsAtStart{};
#if !defined(NDEBUG)
    std::atomic<unsigned> audioAcknowledgements{};
    std::atomic<unsigned> fenceAcknowledgements{};
    std::atomic<std::uint64_t> fenceJob{};
    unsigned audioAcksAtStart{};
#endif

    {
        player::ExecutionHost* hostPtr{};
        auto settings = options();
        settings.sourceMode = PlaybackMode::HostClock;
        settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
        settings.deviceWaitUnbounded = false;
        // The Host's ordinary transaction budget is 5 s. The Player's 0/150/2000 ms observation
        // windows are separate and do not shorten or cancel this fence transaction; the 3 s waits
        // below are only bounded test guards.
        settings.replyDeadline = kHostReplyDeadline;
        settings.session.monotonicNow = nowUs;
        settings.session.capabilities = fixture.caps();
        settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                         fixture.mapping(),
                                                         GameplayExecutionContext{1, 1, 1},
                                                         "test.clock"};
        settings.audio.beforeDispatchForTest = [&](std::uint64_t, const auto& command) {
            gate.dispatch(command.kind);
        };

        auto wired = ports(pumps);
        wired.now = [] { return std::chrono::steady_clock::now(); };
        wired.closeNow = [&] {
            // Logical Close time moves forward only at the cleanup boundary and never rewinds.
            return std::chrono::steady_clock::now() +
                   std::chrono::microseconds{closeClockAdvanceUs.load(std::memory_order_acquire)};
        };
        wired.audioDevice = [&](audio::AudioClipStore& store)
            -> core::Result<std::unique_ptr<detail::OwnedAudioDevice>> {
            counters.created.fetch_add(1, std::memory_order_relaxed);
            return std::unique_ptr<detail::OwnedAudioDevice>{
                std::make_unique<TrackedAudioDevice>(store, counters)};
        };
        wired.onRunFinished = [&](detail::CompletedRun&&) {
            completedRuns.fetch_add(1, std::memory_order_relaxed);
        };
        wired.beforeClosePhase = [&](player::ExecutionClosePhase phase) -> core::Result<void> {
            if (phase == player::ExecutionClosePhase::cleanup) {
                // Close computes its fixed 1000 ms deadline before this boundary. Move only 1.1 s:
                // this expires Close while staying well inside the fence's ordinary 5 s Host
                // transaction budget. Player observation windows are not part of this Host path.
                closeClockAdvanceUs.store(kCloseClockPastBudgetUs, std::memory_order_release);
            }
            return {};
        };
        wired.pumpMain = [&]() -> core::Result<void> {
            if (!hostPtr || !gate.holdingForPump())
                return {};
            if (hostPtr->testHasPendingAudioJob()) {
                static_cast<void>(gate.permitOneAudio());
                hostPtr->waitFor(std::chrono::milliseconds{3000});
            } else if (hostPtr->testHasPendingSessionJob()) {
                hostPtr->waitFor(std::chrono::milliseconds{3000});
            } else {
                hostPtr->waitFor(std::chrono::milliseconds{10});
            }
            return {};
        };
#if !defined(NDEBUG)
        wired.audioAcknowledgedForTest = [&](std::uint64_t id) {
            audioAcknowledgements.fetch_add(1, std::memory_order_relaxed);
            if (id == fenceJob.load(std::memory_order_acquire))
                fenceAcknowledgements.fetch_add(1, std::memory_order_relaxed);
        };
#endif

        player::PlayerRealtimeOwner owner(renderer, settings, std::move(wired));
        GateRelease gateRelease{gate};
        auto started = owner.start(ok(cuexis::playback::experimental::fromGameplayPacked(
            "owner.f525-close-budget", "gameplay/realtime", fixture.realtimeBytes,
            fixture.configuration, fixture.descriptors, fixture.provider,
            GameplayPrepareIntent::Presentation)));
        if (!started) {
            UNSCOPED_INFO(started.error().code() << ": " << started.error().message());
            for (const auto& entry : started.error().context())
                UNSCOPED_INFO(entry.key << "=" << entry.value);
        }
        REQUIRE(started);
        hostPtr = &owner.host();
        auto& host = *hostPtr;
        REQUIRE(host.hasAudio());
        const auto initial = host.context();
        fenceDispatchesAtStart = gate.fenceDispatches.load(std::memory_order_relaxed);
        stopDispatchesAtStart = gate.stopDispatches.load(std::memory_order_relaxed);
        pauseCallsAtStart = counters.pauseCalls.load(std::memory_order_relaxed);
#if !defined(NDEBUG)
        audioAcksAtStart = audioAcknowledgements.load(std::memory_order_relaxed);
#endif

        gate.armFence();
        REQUIRE(host.beginWindowPause(
            [&](const HostContext& context) -> core::Result<ClockObservation> {
                auto clock = fixture.clock();
                clock.segment = context.clockSegment;
                clock.source = ClockFramePosition{0, 1000000};
                clock.presented = clock.source;
                clock.sampleMonotonicUs = nowUs();
                clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
                return clock;
            }));
        const auto job = host.windowPauseJob();
        REQUIRE(job);
        REQUIRE(gate.waitForFence(std::chrono::milliseconds{3000}));
#if !defined(NDEBUG)
        fenceJob.store(*job, std::memory_order_release);
#endif
        CHECK(host.windowPauseJob() == job);
        CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);
#if !defined(NDEBUG)
        CHECK(audioAcknowledgements.load(std::memory_order_relaxed) == audioAcksAtStart);
#endif

        const auto pumpsBeforeOwnerClose = host.pumpCount();
        const auto firstClose = owner.close();
        REQUIRE_FALSE(firstClose);
        CHECK(firstClose.error().code() == "host.rpa.control_pending");
        CHECK(owner.testCloseAttempts() == kOwnerCloseBudget);
        CHECK(host.pumpCount() == pumpsBeforeOwnerClose + kOwnerCloseBudget);
        CHECK_FALSE(owner.closed());
        CHECK(owner.failed());
        CHECK(owner.exitCode() != 0);
        REQUIRE(owner.testFirstCloseError().has_value());
        CHECK(owner.testFirstCloseError()->code() == "host.rpa.control_pending");
        CHECK(host.state() == detail::HostState::closing);
        CHECK(host.closePhase() == player::ExecutionClosePhase::cleanup);
        CHECK(host.closeBudgetExceeded());
        REQUIRE(host.closeFirstError().has_value());
        CHECK(host.closeFirstError()->code() == "host.rpa.control_pending");
        CHECK(host.testHasPendingAudioJob());
        CHECK(host.windowPauseJob() == job);
        CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);
        CHECK(gate.stopDispatches.load(std::memory_order_relaxed) == stopDispatchesAtStart);
        CHECK(counters.pauseCalls.load(std::memory_order_acquire) == pauseCallsAtStart);
        CHECK(completedRuns.load(std::memory_order_relaxed) == 0);
#if !defined(NDEBUG)
        CHECK(audioAcknowledgements.load(std::memory_order_relaxed) == audioAcksAtStart);
        CHECK(fenceAcknowledgements.load(std::memory_order_relaxed) == 0);
#endif

        // The lifetime-scoped Owner budget is spent: repeated close must not restart Host work.
        const auto pumpsAfterOwnerClose = host.pumpCount();
        const auto repeatedClose = owner.close();
        REQUIRE_FALSE(repeatedClose);
        CHECK(repeatedClose.error().code() == "host.rpa.control_pending");
        CHECK(owner.testCloseAttempts() == kOwnerCloseBudget);
        CHECK(host.pumpCount() == pumpsAfterOwnerClose);
        CHECK(host.testHasPendingAudioJob());
        CHECK(host.windowPauseJob() == job);
        CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);

        // Return the original fence after Close budget exhaustion. The terminal reply must remain
        // owned and unacknowledged until a Close retry polls the original transaction id.
        REQUIRE(gate.releaseFence());
        host.waitFor(std::chrono::milliseconds{3000});
        CHECK(counters.pauseCalls.load(std::memory_order_acquire) == pauseCallsAtStart + 1);
        CHECK(host.testHasPendingAudioJob());
        CHECK(host.windowPauseJob() == job);
        CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);
        CHECK(gate.stopDispatches.load(std::memory_order_relaxed) == stopDispatchesAtStart);
        CHECK(completedRuns.load(std::memory_order_relaxed) == 0);
#if !defined(NDEBUG)
        CHECK(audioAcknowledgements.load(std::memory_order_relaxed) == audioAcksAtStart);
        CHECK(fenceAcknowledgements.load(std::memory_order_relaxed) == 0);
#endif

        // One explicit Host Close retry must reclaim the original late reply by its transaction
        // id. The Close budget is already spent, so the retry still reports control_pending; it
        // must not restart the budget, re-issue the fence, or repeat the transport pause.
        const auto lateHostRetry = host.close();
        REQUIRE_FALSE(lateHostRetry);
        CHECK(lateHostRetry.error().code() == "host.rpa.control_pending");
        CHECK(host.closeBudgetExceeded());
        REQUIRE(host.closeFirstError().has_value());
        CHECK(host.closeFirstError()->code() == "host.rpa.control_pending");
        CHECK(host.context().runEpoch == initial.runEpoch);
        CHECK(host.context().sessionScope == initial.sessionScope);
        CHECK(host.windowPauseJob() != job);
        CHECK(counters.pauseCalls.load(std::memory_order_acquire) == pauseCallsAtStart + 1);
        CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);
        CHECK(completedRuns.load(std::memory_order_relaxed) == 0);
        CHECK(counters.created.load(std::memory_order_relaxed) == 1);
        CHECK(owner.testCloseAttempts() == kOwnerCloseBudget);
        CHECK(owner.failed());
        CHECK(owner.exitCode() != 0);
        CHECK_FALSE(owner.completedRun().has_value());
#if !defined(NDEBUG)
        CHECK(fenceAcknowledgements.load(std::memory_order_relaxed) == 1);
        CHECK(audioAcknowledgements.load(std::memory_order_relaxed) >= audioAcksAtStart + 1);
#endif
    }

    // Leaving the owner scope exercises the bounded final teardown: any remaining Host Close,
    // shutdown, and worker joins must release the single audio device exactly once.
    CHECK(counters.created.load(std::memory_order_relaxed) == 1);
    CHECK(counters.destroyed.load(std::memory_order_acquire) == 1);
    CHECK(counters.pauseCalls.load(std::memory_order_acquire) == pauseCallsAtStart + 1);
    CHECK(gate.fenceDispatches.load(std::memory_order_relaxed) == fenceDispatchesAtStart + 1);
    CHECK(completedRuns.load(std::memory_order_relaxed) == 0);
#if !defined(NDEBUG)
    CHECK(fenceAcknowledgements.load(std::memory_order_relaxed) == 1);
    CHECK(audioAcknowledgements.load(std::memory_order_relaxed) >= audioAcksAtStart + 1);
#endif
}
