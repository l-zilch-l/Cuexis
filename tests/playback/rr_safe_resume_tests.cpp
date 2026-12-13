// T-14 R14/R15: D-12 safe-resume negatives and D-14 Resume failure classification. The same real
// compiled carrier, production ExecutionHost and session worker are driven as the application; the
// fake audio device and an injected clock source provide the device-side facts. No window, GL
// context or real audio device is created.
//
// The conflicted settled-input-boundary vector (a paused capture the bound configuration cannot
// canonicalize) is deliberately absent: the compiled realtime Resume settlement path dereferences
// the absent legacy gameplay content while projecting the paused trace, so the production crash is
// reported as a T-14 stop point instead of being encoded as a passing vector. The accepted
// negatives here are the frozen-position hold during the device-confirmation wait and the
// bounded-wait fault classification.

#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "rr_host_settlement_test_access.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

namespace {
using namespace cuexis;
using namespace cuexis::playback;

class ResumeRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    ResumeRenderer() {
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

auto compiledOptions(const CompiledRealtimeFixture& fixture) -> player::ExecutionHostOptions {
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    return settings;
}

auto compiledSource(const CompiledRealtimeFixture& fixture, const char* id)
    -> core::Result<PlaybackSource> {
    return PlaybackSource::fromGameplayPacked(
        id, "gameplay/realtime", fixture.realtimeBytes, fixture.configuration, fixture.descriptors,
        fixture.provider, GameplayPrepareIntent::Presentation);
}

struct PausedRun final {
    std::optional<std::int64_t> cut;
    HostContext context;
    ClockObservation pauseClock;
};

// Loads the compiled run, drives one Waiting advance and pauses it. The returned pause clock is the
// exact observation that froze the host, so a Resume that replays it maps to the frozen tick.
auto pauseCompiledRun(player::ExecutionHost& host, const CompiledRealtimeFixture& fixture)
    -> PausedRun {
    auto clock = fixture.clock();
    clock.segment = host.context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = host.advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == GameplayAdvanceDisposition::Waiting);
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE(host.capture(event));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = host.pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    REQUIRE(host.state() == detail::HostState::paused);
    PausedRun frozen;
    frozen.cut = host.pausedCut();
    REQUIRE(frozen.cut.has_value());
    frozen.context = host.context();
    frozen.pauseClock = pauseClock;
    return frozen;
}

auto resumeClockAfter(const PausedRun& frozen) -> ClockObservation {
    auto resumeClock = frozen.pauseClock;
    resumeClock.segment = frozen.pauseClock.segment + 1;
    resumeClock.publicationSequence = frozen.pauseClock.publicationSequence + 1;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    return resumeClock;
}

auto frozenWaitClock(const PausedRun& frozen) -> ClockObservation {
    // Replaying a source position below the frozen tick maps to an observation tick that stays
    // under the cut: the Resume device wait must not treat it as a device confirmation.
    auto wait = frozen.pauseClock;
    wait.segment = frozen.pauseClock.segment + 1;
    wait.publicationSequence = frozen.pauseClock.publicationSequence + 1;
    wait.sampleMonotonicUs = nowUs();
    wait.validUntilMonotonicUs = wait.sampleMonotonicUs + 1000000;
    wait.source = ClockFramePosition{4000000, 1000000};
    wait.presented = wait.source;
    return wait;
}
} // namespace

TEST_CASE("t14_d12_frozen_position_holds_while_the_device_confirmation_is_missing",
          "[player][realtime][safe-resume][d12][r14]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    auto settings = compiledOptions(fixture);
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(ok(compiledSource(fixture, "host.d12.wait"))));
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

    const auto frozen = pauseCompiledRun(*host, fixture);
    const auto eventsAfterPause = events.load();
    const auto waitClock = frozenWaitClock(frozen);
    const auto resumeClock = resumeClockAfter(frozen);

    // The device clock stays at the frozen tick for the first three confirmations, then crosses the
    // cut once. While the confirmation is missing, the frozen position, clock segment and result
    // rail must not move.
    unsigned waits = 0;
    bool waitFactsHeld = true;
    auto source = player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            if (waits < 3) {
                ++waits;
                // The resume starts its device confirmation phase; it must not be an ordinary
                // running advance while the frozen tick is not crossed.
                // The resume starts its device confirmation phase; it must stay in the
                // resumeStarting stage while the frozen tick is not crossed.
                waitFactsHeld = waitFactsHeld && host->pausedCut() == frozen.cut &&
                                host->context().clockSegment == frozen.context.clockSegment &&
                                !host->completedRun().has_value() &&
                                events.load() == eventsAfterPause &&
                                host->state() == detail::HostState::resumeStarting;
                return waitClock;
            }
            return resumeClock;
        }};
    auto resumed = host->resume(source);
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(resumed);
    CHECK(waits == 3);
    CHECK(waitFactsHeld);
    CHECK_FALSE(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::running);
    CHECK(host->context().runEpoch == frozen.context.runEpoch);
    CHECK(host->context().clockSegment == frozen.context.clockSegment + 1);
    // A plain Resume without newly settled facts publishes no settlement event and no score.
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    REQUIRE(host->close());
}

TEST_CASE("t14_d14_resume_wait_deadline_is_a_fault_not_a_silent_pause",
          "[player][realtime][d14][resume][r15]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    auto settings = compiledOptions(fixture);
    settings.replyDeadline = std::chrono::milliseconds{150};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(ok(compiledSource(fixture, "host.d14.deadline"))));
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

    const auto frozen = pauseCompiledRun(*host, fixture);
    const auto eventsAfterPause = events.load();
    const auto waitClock = frozenWaitClock(frozen);
    // The Player's bounded device-wait: the clock never passes the cut, so the confirmation never
    // arrives. This is the "proof insufficient" class and must end in the existing failure/fault
    // path, not in a silently Paused run.
    auto resumed = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> { return waitClock; }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE_FALSE(resumed);
    CHECK(resumed.error().code() == "host.rpa.clock_invalid");
    CHECK(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(host->pausedCut() == frozen.cut);
    CHECK(host->context().clockSegment == frozen.context.clockSegment);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));

    // The unrecoverable wait failure refuses a later explicit Resume: the host does not fabricate a
    // second attempt or a completion on the held slot.
    auto repeated = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            return resumeClockAfter(frozen);
        }});
    REQUIRE_FALSE(repeated);
    CHECK(repeated.error().code() == "host.rpa.control_pending");
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    // The host is already in its failed/unrecovered state, so the cleanup outcome is not the
    // subject of this classification vector.
    static_cast<void>(host->close());
}
