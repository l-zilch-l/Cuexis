#include "player_realtime_owner.hpp"

#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "rr_host_settlement_test_access.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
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
} // namespace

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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
        "owner.close-exhaust", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, GameplayPrepareIntent::Presentation));
    REQUIRE(owner.start(std::move(source)));
    owner.testSetCloseAttempt([]() -> core::Result<void> {
        return core::unexpected(
            core::Error{"test.close.exhausted", "Injected permanent close failure"});
    });
    const auto closed = owner.close();
    CHECK_FALSE(closed);
    CHECK(owner.exitCode() != 0);
    owner.testSetCloseAttempt({});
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
    auto source = ok(PlaybackSource::fromGameplayPacked(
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
