#include "../../app/player/src/execution_host_units_internal.hpp"
#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "advance_testing.hpp"
#include "execution_testing.hpp"
#include "playback_settlement_internal.hpp"
#include "rr_host_settlement_test_access.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
#include <cuexis/playback/execution_host_access.hpp>
#include <limits>
#include <mutex>
#include <thread>

namespace {
using namespace cuexis;
using namespace cuexis::playback;

class CompiledCapabilityRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    CompiledCapabilityRenderer() {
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
} // namespace

TEST_CASE("rr_s4_3_realtime_host_compiled_p_slot_and_capture_seal",
          "[rpa][host][rr][settlement][s4-3][realtime]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    // The compiled fixture's windowCloseThreshold is 3 ticks. A fixed 1000us lead on the
    // injectable worker clock puts the waiting horizon beyond the exclusive frontier even when
    // host and worker sample the same real instant; no timing depends on thread scheduling.
    constexpr std::int64_t workerClockLeadUs = 1000;
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto finished = 0;
    auto scoreSeen = false;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        ++finished;
        if (auto* result = std::get_if<GameplayResult>(&run.result)) {
            auto score = result->score();
            scoreSeen = score.has_value();
        } else if (std::holds_alternative<GameplayNormalizedScoreResult>(run.result)) {
            scoreSeen = true;
        }
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);

    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.compiled", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    auto loaded = (*host)->load(std::move(source));
    if (!loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        for (const auto& entry : loaded.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(loaded);
    // The realtime start reply owns the unique P slot.
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto slot = player::HostSettlementTestAccess::take(**host);
    player::HostSettlementTestAccess::give(
        **host, std::make_shared<pb::GameplaySettlementBuffer>(std::move(slot)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{2000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto first = (*host)->advance(clock);
    if (!first) {
        UNSCOPED_INFO(first.error().code() << ": " << first.error().message());
        for (const auto& entry : first.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(first);
    CHECK(first->disposition == GameplayAdvanceDisposition::Waiting);
    REQUIRE(first->verifiedExclusive);
    const auto inputTick = first->verifiedExclusive->value;
    REQUIRE(first->request.horizon.value >= inputTick);
    CHECK(first->request.horizon.value - inputTick >= workerClockLeadUs);
    // Equality is an admitted capture frontier: the scheduler rejects a closed batch only when
    // its original tick is strictly below verifiedExclusive. Equal-tick occurrences stay distinct:
    // press and release have different actions and receive sourceLocalPosition 0 and 1.
    auto event = input();
    event.observationTick = {inputTick};
    event.sequence = 1;
    auto captured = (*host)->capture(event);
    if (!captured) {
        UNSCOPED_INFO(captured.error().code() << ": " << captured.error().message());
        for (const auto& entry : captured.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(captured);
    auto released = input();
    released.action = pb::GameplayInputAction::Release;
    released.observationTick = {inputTick};
    released.sequence = 2;
    REQUIRE((*host)->capture(released));
    auto secondClock = clock;
    secondClock.publicationSequence = clock.publicationSequence + 1;
    secondClock.sampleMonotonicUs = nowUs();
    secondClock.validUntilMonotonicUs = secondClock.sampleMonotonicUs + 1000000;
    secondClock.source = pb::ClockFramePosition{5000000, 1000000};
    secondClock.presented = secondClock.source;
    // capture() is a Result<void>; the decision it produces is retained on the host after the
    // capture settlement flush. Assert that retained decision directly, not only the next advance.
    auto captureDecision = player::HostSettlementTestAccess::flushCapture(**host, secondClock);
    REQUIRE(captureDecision);
    CHECK(captureDecision->disposition == GameplayAdvanceDisposition::Executed);
    auto second = (*host)->advance(secondClock);
    if (!second) {
        UNSCOPED_INFO(second.error().code() << ": " << second.error().message());
        for (const auto& entry : second.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(second);
    CHECK(second->disposition == GameplayAdvanceDisposition::Executed);
    CHECK(finished == 0);
    CHECK_FALSE(scoreSeen);
    REQUIRE((*host)->naturalSettled());
    // takeSettlement returned the owning P slot; a later advance can take it again.
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto terminalSlot = player::HostSettlementTestAccess::take(**host);
    player::HostSettlementTestAccess::give(
        **host, std::make_shared<pb::GameplaySettlementBuffer>(std::move(terminalSlot)));

    // The P slot came back from the terminal settlement: a later advance can reuse it.
    auto thirdClock = secondClock;
    thirdClock.publicationSequence = clock.publicationSequence + 2;
    thirdClock.sampleMonotonicUs = nowUs();
    thirdClock.validUntilMonotonicUs = thirdClock.sampleMonotonicUs + 1000000;
    thirdClock.source = pb::ClockFramePosition{6000000, 1000000};
    thirdClock.presented = thirdClock.source;
    auto third = (*host)->advance(thirdClock);
    REQUIRE(third);
    CHECK(finished == 0);
    REQUIRE((*host)->finishNatural());
    CHECK(scoreSeen);
    CHECK(finished == 1);
    REQUIRE((*host)->close());
}

TEST_CASE("rr_s4_3_realtime_host_settlement_timeout_keeps_slot_recoverable",
          "[rpa][host][rr][settlement][s4-3][realtime][timeout]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::mutex gateMutex;
    std::condition_variable gateSignal;
    bool gateEntered = false;
    bool gateOpen = false;
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.replyDeadline = std::chrono::milliseconds{50};
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    settings.session.beforeDispatch = [&](std::uint64_t,
                                          const playback::detail::SessionCommand& command) {
        if (!std::holds_alternative<std::shared_ptr<playback::detail::GameplaySettlementCommand>>(
                command))
            return;
        std::unique_lock lock(gateMutex);
        gateEntered = true;
        gateSignal.notify_all();
        gateSignal.wait(lock, [&] { return gateOpen; });
    };
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.timeout", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{2000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto timedOut = (*host)->advance(clock);
    REQUIRE_FALSE(timedOut);
    CHECK(timedOut.error().code() == "host.rpa.control_pending");
    {
        std::unique_lock lock(gateMutex);
        CHECK(gateEntered);
        gateOpen = true;
    }
    gateSignal.notify_all();

    // The worker eventually seals the abandoned job. A later advance drains that reply and takes
    // the owning buffer back before posting a new settlement, so the P slot is not lost.
    auto recovered = false;
    for (auto attempt = 0; attempt != 40; ++attempt) {
        clock.publicationSequence = clock.publicationSequence + 1;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
        clock.source =
            pb::ClockFramePosition{static_cast<std::int64_t>(7000000 + attempt * 1000000), 1000000};
        clock.presented = clock.source;
        auto retried = (*host)->advance(clock);
        if (retried) {
            recovered = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    CHECK(recovered);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK(player::HostSettlementTestAccess::recoveryCount(**host) == 0);
    REQUIRE((*host)->close());
}

TEST_CASE("rr_s4_3_realtime_host_post_rejection_restores_owner_slot",
          "[rpa][host][rr][settlement][s4-3][realtime][rejection]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.capacity = 8;
    settings.session.controlReserve = 1;
    settings.session.stepCapacity = 8;
    settings.session.stepReserve = 1;
    settings.session.receiptCapacity = 16;
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.rejection", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    // Fill every non-control slot without acknowledging so settlement admission is refused.
    std::vector<std::uint64_t> fills;
    const auto slots = settings.session.capacity - settings.session.controlReserve;
    for (std::size_t i = 0; i < slots; ++i) {
        auto posted =
            player::HostSettlementTestAccess::worker(**host).post(pb::detail::SessionInspect{});
        REQUIRE(posted);
        fills.push_back(*posted);
    }
    auto context = (*host)->context();
    pb::detail::GameplaySettlementCommand command{
        player::HostSettlementTestAccess::take(**host),
        pb::detail::SessionCaptureDelivery{
            {{context.sessionScope, context.clockSegment, context.runEpoch}, 0, closedBatch()},
            fixture.clock()}};
    std::optional<core::Error> rejection;
    try {
        static_cast<void>(player::HostSettlementTestAccess::post(**host, command));
    } catch (const player::Failure& failure) {
        rejection = failure.error;
    }
    REQUIRE(rejection);
    CHECK(rejection->code() == "host.rpa.capacity_exceeded");
    CHECK(player::HostSettlementTestAccess::owns(**host));

    for (const auto id : fills) {
        player::HostSettlementTestAccess::worker(**host).waitForReply(id, std::chrono::seconds{1});
        REQUIRE(player::HostSettlementTestAccess::worker(**host).acknowledge(id));
    }

    auto clock = fixture.clock();
    clock.segment = context.clockSegment;
    clock.publicationSequence = clock.publicationSequence + 1;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    clock.source = pb::ClockFramePosition{8000000, 1000000};
    clock.presented = clock.source;
    auto reused = (*host)->advance(clock);
    REQUIRE(reused);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->close());
}

TEST_CASE("rr_s4_3_realtime_host_capture_post_failure_propagates",
          "[rpa][host][rr][settlement][s4-3][realtime][failure]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.replyDeadline = std::chrono::seconds{2};
    settings.session.capacity = 8;
    settings.session.controlReserve = 1;
    settings.session.stepCapacity = 8;
    settings.session.stepReserve = 1;
    settings.session.receiptCapacity = 16;
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.capture-failure", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    std::vector<std::uint64_t> fills;
    const auto slots = settings.session.capacity - settings.session.controlReserve;
    for (std::size_t i = 0; i < slots; ++i) {
        auto posted =
            player::HostSettlementTestAccess::worker(**host).post(pb::detail::SessionInspect{});
        REQUIRE(posted);
        fills.push_back(*posted);
    }
    auto input = cuexis::playback::GameplayInput{{7000000},
                                                 1,
                                                 cuexis::playback::GameplayInputAction::Press,
                                                 "lane.one",
                                                 "domain.binding.one",
                                                 "keyboard",
                                                 {}};
    REQUIRE((*host)->capture(input));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    clock.source = pb::ClockFramePosition{8000000, 1000000};
    clock.presented = clock.source;
    auto failed = (*host)->advance(clock);
    REQUIRE_FALSE(failed);
    CHECK(failed.error().code() == "host.rpa.capacity_exceeded");
    CHECK(player::HostSettlementTestAccess::owns(**host));
    for (const auto id : fills) {
        player::HostSettlementTestAccess::worker(**host).waitForReply(id, std::chrono::seconds{1});
        static_cast<void>(player::HostSettlementTestAccess::worker(**host).acknowledge(id));
    }
    REQUIRE((*host)->close());
}

TEST_CASE("rr_s4_3_realtime_host_ack_retry_has_bound",
          "[rpa][host][rr][settlement][s4-3][realtime][recovery]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.session.capabilities = fixture.caps();
    auto wired = ports(pumps);
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.ack-bound", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    player::HostSettlementTestAccess::seedAckRetry(**host);
    for (auto attempt = 0; attempt != 64; ++attempt)
        player::HostSettlementTestAccess::drain(**host);
    // The 64th failed retry is still retryable; exhaustion starts on the 65th.
    CHECK_FALSE(player::HostSettlementTestAccess::exhausted(**host));
    CHECK(player::HostSettlementTestAccess::ackRetry(**host));
    player::HostSettlementTestAccess::drain(**host);
    CHECK(player::HostSettlementTestAccess::exhausted(**host));
    CHECK_FALSE(player::HostSettlementTestAccess::ackRetry(**host));
    REQUIRE((*host)->close());
}

TEST_CASE("rr_s4_3_realtime_host_capture_prepost_failure_restores_slot",
          "[rpa][host][rr][settlement][s4-3][realtime][failure]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.capture-prepop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto input = cuexis::playback::GameplayInput{{7000000},
                                                 1,
                                                 cuexis::playback::GameplayInputAction::Press,
                                                 "lane.one",
                                                 "domain.binding.one",
                                                 "keyboard",
                                                 {}};
    REQUIRE((*host)->capture(input));
    player::HostSettlementTestAccess::seedExhausted(**host);
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{8000000, 1000000};
    clock.presented = clock.source;
    CHECK_FALSE(player::HostSettlementTestAccess::flush(**host, clock));
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->close());
}
TEST_CASE("rr_s4_3_realtime_host_recovery_error_propagates",
          "[rpa][host][rr][settlement][s4-3][realtime][recovery]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.recovery-error", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto context = (*host)->context();
    const auto clock = fixture.clock();
    auto valid = player::HostSettlementTestAccess::take(**host);
    auto held = std::move(valid);
    pb::detail::GameplaySettlementCommand command{
        std::move(valid),
        pb::detail::SessionCaptureDelivery{
            {{context.sessionScope, context.clockSegment, context.runEpoch}, 0, closedBatch()},
            clock}};
    auto posted = player::HostSettlementTestAccess::worker(**host).postSettlement(command);
    REQUIRE(posted);
    player::HostSettlementTestAccess::worker(**host).waitForReply(*posted, std::chrono::seconds{1});
    player::HostSettlementTestAccess::seedRecoveryId(**host, *posted);
    auto clockObservation = clock;
    clockObservation.segment = context.clockSegment;
    clockObservation.source = pb::ClockFramePosition{3000000, 1000000};
    clockObservation.presented = clockObservation.source;
    auto failed = (*host)->advance(clockObservation);
    REQUIRE_FALSE(failed);
    CHECK(failed.error().code() == "host.rpa.clock_invalid");
    CHECK(player::HostSettlementTestAccess::recoveryCount(**host) == 0);
    REQUIRE((*host)->close());
}
TEST_CASE("rr_s4_3_realtime_host_capture_missing_decision_diagnostic",
          "[rpa][host][rr][settlement][s4-3][realtime][failure]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.session.capabilities = fixture.caps();
    auto wired = ports(pumps);
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    pb::detail::SessionSettlementReply missing;
    pb::GameplayAdvanceOutcome outcome;
    outcome.run = pb::GameplayRunKey{1, 1};
    missing.outcome = outcome;
    auto diagnostic = player::HostSettlementTestAccess::captureDecisionError(**host, missing, true);
    REQUIRE(diagnostic);
    CHECK(diagnostic->code() == "host.rpa.control_pending");
    CHECK(diagnostic->message() == "Capture settlement missing decision");
    missing.advance = pb::GameplayAdvanceDecision{};
    CHECK_FALSE(player::HostSettlementTestAccess::captureDecisionError(**host, missing, true));
    CHECK_FALSE(player::HostSettlementTestAccess::captureDecisionError(**host, missing, false));
}
TEST_CASE("t14_b2_realtime_host_stop_completes_once",
          "[rpa][host][rr][settlement][s4-3][realtime][stop]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::optional<playback::detail::CompletedRun> completed;
    int finished = 0;
    std::vector<pb::GameplaySettlementEvent> stopEvents;
    std::vector<std::string> stopOrder;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary&) {
        stopEvents.push_back(event);
        stopOrder.push_back("event");
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        REQUIRE_FALSE(completed.has_value());
        ++finished;
        completed = std::move(run);
        stopOrder.push_back("finished");
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.stop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto first = (*host)->advance(clock);
    REQUIRE(first);
    CHECK(first->disposition == GameplayAdvanceDisposition::Waiting);

    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));
    const auto stopSource = [&](const playback::HostContext& context) {
        auto value = fixture.clock();
        value.segment = context.clockSegment;
        value.publicationSequence = 2;
        value.sampleMonotonicUs = nowUs();
        value.validUntilMonotonicUs = value.sampleMonotonicUs + 1000000;
        value.source = pb::ClockFramePosition{6000000, 1000000};
        value.presented = value.source;
        return core::Result<pb::ClockObservation>{value};
    };
    auto stopped = (*host)->stop(playback::GameplayTick{5000000}, stopSource);
    if (!stopped) {
        UNSCOPED_INFO(stopped.error().code() << ": " << stopped.error().message());
        for (const auto& entry : stopped.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(stopped);
    REQUIRE(completed);
    // Stop delivers the sealed cut prefix first and the one completed score afterwards.
    REQUIRE_FALSE(stopEvents.empty());
    REQUIRE(stopOrder.size() == stopEvents.size() + 1);
    CHECK(stopOrder.back() == "finished");
    for (std::size_t index = 0; index + 1 < stopOrder.size(); ++index)
        CHECK(stopOrder[index] == "event");
    CHECK(finished == 1);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->completedRun().has_value());
    CHECK(completed->run.sessionScope != 0);
    CHECK(std::holds_alternative<pb::GameplayNormalizedScoreResult>(completed->result));
    if (std::holds_alternative<pb::GameplayNormalizedScoreResult>(completed->result)) {
        const auto& score = std::get<pb::GameplayNormalizedScoreResult>(completed->result);
        CHECK(score.mj + score.mc == 100);
        CHECK(score.j <= score.jMax);
        CHECK(score.c <= score.cMax);
        CHECK(score.score == 0);
    }
    auto again = (*host)->stop(playback::GameplayTick{3000000});
    CHECK_FALSE(again);
    // A later EOF or advance cannot re-settle the completed run.
    auto eof = clock;
    eof.publicationSequence = clock.publicationSequence + 1;
    eof.playback = pb::ClockPlaybackState::EndOfStream;
    auto after = (*host)->advance(eof);
    CHECK_FALSE(after);
    CHECK((*host)->completedRun().has_value());
    CHECK(finished == 1);
    REQUIRE((*host)->completedRun().has_value());
    REQUIRE((*host)->close());
    CHECK(finished == 1);
}

TEST_CASE("t14_s1_host_stop_query_failure_restores_owning_p_slot",
          "[rpa][host][rr][settlement][stop][s1]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.session.testFailStopQuery = true;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.stop-query-failure", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    // The injected worker failure reaches the host as a SessionStopResult carrying the moved P
    // buffer. The host must put it back rather than strand it with the rejected command.
    auto stopped = (*host)->stop(pb::GameplayTick{4000000});
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error().code() == "host.rpa.test.stop.query_failed");
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK_NOTHROW(player::HostSettlementTestAccess::take(**host));
}
TEST_CASE("t14_s1_host_stop_dispatch_exception_restores_owning_p_slot",
          "[rpa][host][rr][settlement][stop][exception][s1]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.session.beforeDispatch = [](std::uint64_t,
                                         const playback::detail::SessionCommand& command) {
        if (std::holds_alternative<playback::detail::SessionStop>(command))
            throw std::runtime_error{"Injected Stop dispatch exception"};
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.stop-dispatch-exception", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    // The command and its moved P buffer die in the worker dispatch exception path; the host's own
    // fallback owner must return that buffer to the P slot instead of leaving it lost.
    auto stopped = (*host)->stop(pb::GameplayTick{4000000});
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error().code() == "host.rpa.capacity_exceeded");
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK_NOTHROW(player::HostSettlementTestAccess::take(**host));
}

TEST_CASE("t14_b3_realtime_host_compiled_pause_settlement_then_resume_keeps_run",
          "[rpa][host][rr][settlement][pause][resume][b3][compile-pause]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    std::atomic<bool> resumeSettlementSeen{};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (std::holds_alternative<detail::SessionResumeSettlement>(command))
            resumeSettlementSeen = true;
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.pause-resume", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto first = (*host)->advance(clock);
    REQUIRE(first);
    CHECK(first->disposition == GameplayAdvanceDisposition::Waiting);
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = (*host)->pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    CHECK((*host)->state() == player::HostState::paused);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    const auto before = (*host)->context();

    auto resumeClock = pauseClock;
    resumeClock.segment = pauseClock.segment + 1;
    resumeClock.publicationSequence = pauseClock.publicationSequence + 1;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = pb::ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    auto resumed = (*host)->resume(player::ExecutionHost::ClockSource{
        [&](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
            return resumeClock;
        }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    UNSCOPED_INFO("resumeSettlementSeen=" << resumeSettlementSeen.load());
    REQUIRE(resumed);
    CHECK(resumeSettlementSeen);
    const auto after = (*host)->context();
    CHECK(after.sessionScope == before.sessionScope);
    CHECK(after.runEpoch == before.runEpoch);
    CHECK(after.clockSegment == before.clockSegment + 1);
    CHECK(after.controlSequence > before.controlSequence);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    // One Hold gesture spans the Pause/Resume: the Press was captured before Pause, the matching
    // Release is delivered after Resume so the drained settlement keeps a single held occurrence.
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {6500000};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));
    REQUIRE((*host)->close());
}
TEST_CASE("CLK-02 StopCut query upper bound is used before advance",
          "[compiled-clock][rpa][host][rr][settlement][stop][clk-02]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.clk02-stop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));
    auto first = input();
    first.observationTick = {4000000};
    first.sequence = 1;
    REQUIRE((*host)->capture(first));
    auto second = input();
    second.observationTick = {4500000};
    second.sequence = 2;
    REQUIRE((*host)->capture(second));
    const auto stopSource = [&](const playback::HostContext& context) {
        auto value = fixture.clock();
        value.segment = context.clockSegment;
        value.publicationSequence = 2;
        value.sampleMonotonicUs = nowUs();
        value.validUntilMonotonicUs = value.sampleMonotonicUs + 1000000;
        value.source = pb::ClockFramePosition{6000000, 1000000};
        value.presented = value.source;
        return core::Result<pb::ClockObservation>{value};
    };
    auto stopped = (*host)->stop(playback::GameplayTick{5000000}, stopSource);
    if (!stopped) {
        UNSCOPED_INFO(stopped.error().code() << ": " << stopped.error().message());
        for (const auto& entry : stopped.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(stopped);
    REQUIRE((*host)->completedRun().has_value());
    CHECK((*host)->completedRun()->run.sessionScope != 0);
    REQUIRE((*host)->close());
}
TEST_CASE("t14_b3_host_compiled_pause_dispatch_failure_restores_p_slot",
          "[rpa][host][rr][settlement][pause][fallback][b3]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    std::atomic<unsigned> pauseDispatchSeen{};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (std::holds_alternative<detail::SessionPauseSettlement>(command)) {
            ++pauseDispatchSeen;
            throw std::runtime_error{"Injected Pause settlement dispatch failure"};
        }
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.pause-fallback", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{100000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));
    auto event = input();
    event.observationTick = {487805};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));
    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.source = pb::ClockFramePosition{600000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = (*host)->pause(pauseClock);
    REQUIRE_FALSE(paused);
    CHECK(paused.error().code() == "host.rpa.capacity_exceeded");
    CHECK(pauseDispatchSeen.load() == 1);
    CHECK(player::HostSettlementTestAccess::owns(**host));
}
TEST_CASE("t14_b3_host_compiled_resume_dispatch_failure_restores_p_slot",
          "[rpa][host][rr][settlement][resume][fallback][b3]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    std::atomic<bool> failResume{};
    std::atomic<unsigned> resumeDispatchSeen{};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (failResume.load() && std::holds_alternative<detail::SessionResumeSettlement>(command)) {
            ++resumeDispatchSeen;
            throw std::runtime_error{"Injected Resume settlement dispatch failure"};
        }
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.resume-fallback", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{100000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));
    auto event = input();
    event.observationTick = {487805};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));
    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.source = pb::ClockFramePosition{600000, 1000000};
    pauseClock.presented = pauseClock.source;
    REQUIRE((*host)->pause(pauseClock));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    failResume = true;
    auto resumeClock = pauseClock;
    resumeClock.segment = pauseClock.segment + 1;
    resumeClock.publicationSequence = pauseClock.publicationSequence + 2;
    resumeClock.source = pb::ClockFramePosition{800000, 1000000};
    resumeClock.presented = resumeClock.source;
    auto resumed = (*host)->resume(player::ExecutionHost::ClockSource{
        [&](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
            return resumeClock;
        }});
    REQUIRE_FALSE(resumed);
    CHECK(resumed.error().code() == "host.rpa.capacity_exceeded");
    CHECK(resumeDispatchSeen.load() == 1);
    CHECK(player::HostSettlementTestAccess::owns(**host));
}

TEST_CASE("CLK-02 rejects a capture upper bound change between query and advance",
          "[compiled-clock][rpa][host][rr][settlement][stop][clk-02][negative]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    const GameplayExecutionContext execution{1, 1, 1};
    std::atomic<unsigned> recheckMutations{};
    settings.session.stopRecheckAcceptedThrough =
        [&](std::optional<std::uint64_t>& acceptedThrough) {
            ++recheckMutations;
            acceptedThrough = std::uint64_t{7000000};
        };
    settings.realtime = detail::SessionRealtimeStart{
        {100000000, 100, 64, "", true}, fixture.mapping(), execution, "test.clock"};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.clk02-negative", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));
    auto stopped = (*host)->stop(playback::GameplayTick{5000000});
    REQUIRE_FALSE(stopped);
    CHECK(recheckMutations.load() == 1);
    CHECK(stopped.error().code() == "host.rpa.clock_invalid");
    CHECK(player::HostSettlementTestAccess::owns(**host));
}

TEST_CASE("CLK-03 realtime startup enforces the W over I admission inequality",
          "[compiled-clock][rpa][host][clk-03][admission]") {
    const auto beginWithCompensation = [](RealtimeRational compensation) -> core::Result<void> {
        CompiledRealtimeFixture fixture;
        pb::PlaybackSession session{fixture.caps()};
        auto mapping = fixture.mapping();
        mapping.inputCompensationUs = compensation;
        fixture.configuration.calibration = ok(pb::RealtimeClock::calibrationIdentity(mapping));
        fixture.load(session);
        return cuexis::playback::experimental::beginRealtimeGameplay(
            session, {1000, 100, 64, "", true}, mapping, GameplayExecutionContext{1, 1, 1},
            "test.clock");
    };

    // The fixture's measured W is 3. Exact unreduced I=4/2 is admissible; odd I=6/2 needs W>4.
    REQUIRE(beginWithCompensation({4, 2}));
    const auto rejected = beginWithCompensation({6, 2});
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "host.rpa.profile_incomplete");
    const auto fractional = beginWithCompensation({3, 2});
    REQUIRE_FALSE(fractional);
    CHECK(fractional.error().code() == "host.rpa.profile_incomplete");
    bool fieldPath = false;
    for (const auto& entry : rejected.error().context())
        fieldPath =
            fieldPath || (entry.key == "fieldPath" && entry.value == "/clock/inputCompensationUs");
    CHECK(fieldPath);
}

TEST_CASE("CLK-02 a Stop from Paused completes and delivers one score",
          "[compiled-clock][rpa][host][rr][settlement][stop][pause][clk-02]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::vector<pb::GameplaySettlementEvent> events;
    std::vector<std::string> order;
    unsigned finished = 0;
    std::optional<playback::detail::CompletedRun> completed;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary&) {
        events.push_back(event);
        order.push_back("event");
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        ++finished;
        completed = std::move(run);
        order.push_back("finished");
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.clk02-paused-stop", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    // Stay below the fixture's natural terminal horizon: the Pause must seal a prefix of a run that
    // is still live, otherwise the kernel has already latched its completed score.
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    clock.source = pb::ClockFramePosition{1000000, 1000000};
    clock.presented = clock.source;
    REQUIRE((*host)->advance(clock));
    // One closed batch is pending when the Pause cuts the capture route. The input tick stays
    // behind the Pause cut so the route can close it instead of rejecting the cut.
    auto first = input();
    first.observationTick = {1050000};
    first.sequence = 1;
    auto captured = (*host)->capture(first);
    if (!captured) {
        UNSCOPED_INFO(captured.error().code() << ": " << captured.error().message());
        for (const auto& entry : captured.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(captured);

    // Pause first closes the capture route and seals the prefix through the owning P slot, before
    // the run reaches its natural terminal horizon; the run is then stopped from the paused state.
    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{1100000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = (*host)->pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    CHECK((*host)->state() == playback::detail::HostState::paused);
    const auto pausedCut = (*host)->pausedCut();
    REQUIRE(pausedCut);

    // The Pause froze the capture frontier at its cut. A Stop cutoff behind that frozen frontier
    // would be a time reversal, so the Stop asks for the ordinary terminal cutoff past it.
    auto stopped = (*host)->stop(playback::GameplayTick{2000000});
    if (!stopped) {
        UNSCOPED_INFO(stopped.error().code() << ": " << stopped.error().message());
        for (const auto& entry : stopped.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(stopped);
    CHECK((*host)->pausedCut() == pausedCut);
    REQUIRE(completed);
    CHECK(finished == 1);
    // Everything the StopCut delivers arrives before the one completed score. Stop advances the
    // gameplay settlement cutoff without replacing the Pause's frozen capture frontier.
    CHECK(order.size() >= 2);
    CHECK(order.back() == "finished");
    for (std::size_t index = 0; index + 1 < order.size(); ++index)
        CHECK(order[index] == "event");
    CHECK(events.size() == order.size() - 1);
    CHECK_FALSE(events.empty());
    CHECK(player::HostSettlementTestAccess::owns(**host));

    auto again = (*host)->stop(playback::GameplayTick{3000000});
    CHECK_FALSE(again);
    CHECK(finished == 1);
    // Close retires the route with the frozen Pause cut rather than the later scoring cutoff.
    const auto closed = (*host)->close();
    if (!closed) {
        UNSCOPED_INFO(closed.error().code() << ": " << closed.error().message());
        for (const auto& context : closed.error().context())
            UNSCOPED_INFO(context.key << "=" << context.value);
    }
    REQUIRE(closed);
    CHECK((*host)->state() == playback::detail::HostState::closed);
}

namespace {
struct DeliveredSettlement final {
    pb::GameplayRunKey run;
    pb::GameplaySettlementEvent event;
    pb::GameplaySettlementDictionary dictionary;
};
auto bufferedEvents(const playback::GameplaySettlementBuffer& buffer)
    -> std::vector<pb::GameplaySettlementEvent> {
    std::vector<pb::GameplaySettlementEvent> events;
    for (std::size_t index = 0;; ++index) {
        const auto event = buffer.at(index);
        if (!event)
            break;
        events.push_back(*event);
    }
    return events;
}
void checkSameEvent(const pb::GameplaySettlementEvent& actual,
                    const pb::GameplaySettlementEvent& expected) {
    CHECK(actual.tick.value == expected.tick.value);
    CHECK(actual.phaseIndex == expected.phaseIndex);
    CHECK(actual.gradeIndex == expected.gradeIndex);
    CHECK(actual.outcome == expected.outcome);
    CHECK(actual.error == expected.error);
    CHECK(actual.direction == expected.direction);
}
} // namespace

TEST_CASE("t14_events_realtime_host_delivers_sealed_advance_events_before_score",
          "[rpa][host][rr][settlement][events][on-settlement]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    // The fixture's compiled windowCloseThreshold is 3 ticks. A fixed 1000us lead on the
    // injectable worker clock puts the waiting horizon past the exclusive frontier even when host
    // and worker sample the same real instant.
    constexpr std::int64_t workerClockLeadUs = 1000;
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::vector<DeliveredSettlement> delivered;
    std::vector<std::string> order;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
        order.push_back("event");
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&&) { order.push_back("finished"); };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-advance", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto key =
        pb::GameplayRunKey{(*host)->context().sessionScope, (*host)->context().runEpoch};

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = (*host)->advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == pb::GameplayAdvanceDisposition::Waiting);
    REQUIRE(waiting->verifiedExclusive);
    const auto firstInputTick = waiting->verifiedExclusive->value;
    REQUIRE(waiting->request.horizon.value >= firstInputTick);
    CHECK(waiting->request.horizon.value - firstInputTick >= workerClockLeadUs);
    // Waiting carries no settlement: no event and no completed score may be fabricated here.
    CHECK(delivered.empty());
    CHECK(order.empty());

    // Equality is an admitted capture frontier: the scheduler rejects a closed batch only when
    // its original tick is strictly below verifiedExclusive. Press and release may share this tick
    // because their sequences and actions differ; CaptureRouteOwner assigns sourceLocalPosition 0
    // and 1, and both occurrences remain within the waiting horizon that the sealed capture
    // settles.
    auto press = input();
    press.observationTick = {firstInputTick};
    press.sequence = 1;
    auto captured = (*host)->capture(press);
    if (!captured) {
        UNSCOPED_INFO(captured.error().code() << ": " << captured.error().message());
        for (const auto& entry : captured.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(captured);
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {firstInputTick};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));
    CHECK(delivered.empty());

    auto sealedClock = clock;
    sealedClock.publicationSequence = clock.publicationSequence + 1;
    sealedClock.sampleMonotonicUs = nowUs();
    sealedClock.validUntilMonotonicUs = sealedClock.sampleMonotonicUs + 1000000;
    sealedClock.source = pb::ClockFramePosition{5000000, 1000000};
    sealedClock.presented = sealedClock.source;
    auto executed = (*host)->advance(sealedClock);
    REQUIRE(executed);
    CHECK(executed->disposition == pb::GameplayAdvanceDisposition::Executed);

    // The sealed prefix is visible before the outer end can publish the retained score.
    REQUIRE(order.size() == delivered.size());
    CHECK_FALSE((*host)->completedRun());
    REQUIRE((*host)->finishNatural());
    REQUIRE_FALSE(delivered.empty());
    REQUIRE(order.size() == delivered.size() + 1);
    CHECK(order.back() == "finished");
    for (std::size_t index = 0; index + 1 < order.size(); ++index)
        CHECK(order[index] == "event");
    for (const auto& record : delivered) {
        CHECK(record.run == key);
        REQUIRE(record.event.phaseIndex < record.dictionary.phases.size());
        CHECK((record.event.gradeIndex == std::numeric_limits<std::uint32_t>::max() ||
               record.event.gradeIndex < record.dictionary.grades.size()));
    }

    // The delivered values are exactly the owning P slot's `[0,written)` prefix, field for field
    // and in the same order, and the dictionary borrow was usable during the callback.
    auto buffer = player::HostSettlementTestAccess::take(**host);
    const auto buffered = bufferedEvents(buffer);
    REQUIRE(delivered.size() == buffered.size());
    for (std::size_t index = 0; index < buffered.size(); ++index)
        checkSameEvent(delivered[index].event, buffered[index]);

    // A reply for another run is reclaimed without reaching the observer; the same buffer prefix
    // under the active key still delivers, so the gate is identity rather than an empty buffer.
    auto foreignKey = key;
    ++foreignKey.runEpoch;
    pb::GameplayAdvanceOutcome foreign;
    foreign.run = foreignKey;
    foreign.written = buffered.size();
    const auto beforeForeign = delivered.size();
    player::HostSettlementTestAccess::deliverEvents(**host, foreignKey, foreign, buffer);
    CHECK(delivered.size() == beforeForeign);
    pb::GameplayAdvanceOutcome active;
    active.run = key;
    active.written = buffered.size();
    player::HostSettlementTestAccess::deliverEvents(**host, key, active, buffer);
    CHECK(delivered.size() == beforeForeign + buffered.size());
    player::HostSettlementTestAccess::give(
        **host, std::make_shared<playback::GameplaySettlementBuffer>(std::move(buffer)));
    REQUIRE((*host)->close());
}

TEST_CASE("t14_events_compiled_pause_drain_delivers_prefix_and_completed_score",
          "[rpa][host][rr][settlement][events][pause][resume][on-settlement]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::vector<DeliveredSettlement> delivered;
    std::vector<std::string> order;
    std::optional<playback::detail::CompletedRun> completed;
    unsigned finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
        order.push_back("event");
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        ++finished;
        completed = std::move(run);
        order.push_back("finished");
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-pause", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto key =
        pb::GameplayRunKey{(*host)->context().sessionScope, (*host)->context().runEpoch};

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{3000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));

    // Pause the waiting run before any capture delivery: the drain is the only possible seal in
    // this call, so every delivered event provably comes from the Pause reply.
    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    REQUIRE((*host)->pause(pauseClock));
    CHECK((*host)->state() == playback::detail::HostState::paused);
    REQUIRE((*host)->naturalSettled());
    CHECK(finished == 0);
    CHECK_FALSE(completed);
    CHECK_FALSE((*host)->completedRun());
    CHECK_FALSE((*host)->finishNatural());
    REQUIRE(order.size() == delivered.size());
    auto pauseBuffer = player::HostSettlementTestAccess::take(**host);
    const auto pauseBuffered = bufferedEvents(pauseBuffer);
    // The drain sealed exactly the three prefix facts the card and the evidence record; this is a
    // hard count, not only an equality with the buffer.
    REQUIRE(pauseBuffered.size() == 3);
    REQUIRE(delivered.size() == 3);
    for (const auto& record : delivered) {
        CHECK(record.run == key);
        REQUIRE(record.event.phaseIndex < record.dictionary.phases.size());
    }
    // The drain prefix in the owner P slot is exactly what the observer received, in order.
    REQUIRE(delivered.size() == pauseBuffered.size());
    for (std::size_t index = 0; index < pauseBuffered.size(); ++index)
        checkSameEvent(delivered[index].event, pauseBuffered[index]);
    player::HostSettlementTestAccess::give(
        **host, std::make_shared<playback::GameplaySettlementBuffer>(std::move(pauseBuffer)));

    // A successful plain Resume with no new fact is a zero-write seal: no new event is delivered.
    auto resumeClock = pauseClock;
    resumeClock.segment = pauseClock.segment + 1;
    resumeClock.publicationSequence = pauseClock.publicationSequence + 2;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = pb::ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    const auto pauseDelivered = delivered.size();
    const auto resumed = (*host)->resume(player::ExecutionHost::ClockSource{
        [&](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
            return resumeClock;
        }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
    }
    REQUIRE(resumed);
    CHECK(delivered.size() == pauseDelivered);
    CHECK(finished == 0);
    CHECK_FALSE((*host)->completedRun());
    REQUIRE((*host)->naturalSettled());
    REQUIRE((*host)->finishNatural());
    CHECK(finished == 1);
    REQUIRE(order.size() == delivered.size() + 1);
    CHECK(order.back() == "finished");
    for (std::size_t index = 0; index + 1 < order.size(); ++index)
        CHECK(order[index] == "event");
    REQUIRE(completed.has_value());
    CHECK(completed->run == key);
    REQUIRE((*host)->completedRun().has_value());
    CHECK((*host)->completedRun()->run == key);
    const auto* score = std::get_if<pb::GameplayNormalizedScoreResult>(&completed->result);
    REQUIRE(score);
    CHECK(score->mj + score->mc == 100);
    CHECK(score->j <= score->jMax);
    CHECK(score->c <= score->cMax);
    CHECK(score->score == 0);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->close());
    CHECK(finished == 1);

    // No observer is a valid assembly: the controller still consumes and reclaims the P slot.
    CompiledCapabilityRenderer silentRenderer;
    auto silentWired = ports(pumps);
    silentWired.now = [] { return std::chrono::steady_clock::now(); };
    auto silentHost =
        player::ExecutionHost::create(silentRenderer, settings, std::move(silentWired));
    REQUIRE(silentHost);
    auto silentSource = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-pause-silent", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    auto silentLoaded = (*silentHost)->load(std::move(silentSource));
    if (!silentLoaded) {
        UNSCOPED_INFO(silentLoaded.error().code() << ": " << silentLoaded.error().message());
        for (const auto& entry : silentLoaded.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(silentLoaded);
    auto silentPause = pauseClock;
    silentPause.segment = (*silentHost)->context().clockSegment;
    REQUIRE((*silentHost)->pause(silentPause));
    CHECK(player::HostSettlementTestAccess::owns(**silentHost));
    auto silentResume = resumeClock;
    silentResume.segment = silentPause.segment + 1;
    REQUIRE((*silentHost)
                ->resume(player::ExecutionHost::ClockSource{
                    [&](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
                        return silentResume;
                    }}));
    CHECK(player::HostSettlementTestAccess::owns(**silentHost));
    REQUIRE((*silentHost)->close());
}

TEST_CASE("t14_events_post_ack_failure_still_delivers_the_sealed_pause_prefix",
          "[rpa][host][rr][settlement][events][pause][failure][on-settlement]") {
    CompiledRealtimeFixture fixture;
    enum class Fault { None, AfterAck, PauseSync };
    const auto runPause = [&](Fault fault) {
        CompiledCapabilityRenderer renderer;
        std::atomic<unsigned> pumps{};
        const auto nowUs = [] {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        };
        auto settings = options();
        settings.session.monotonicNow = [nowUs] { return nowUs(); };
        settings.session.capabilities = fixture.caps();
        settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
        settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                         fixture.mapping(),
                                                         GameplayExecutionContext{1, 1, 1},
                                                         "test.clock"};
        if (fault == Fault::PauseSync) {
            settings.session.beforeSettlementForTest = [](PlaybackSession&,
                                                          const detail::SessionCommand& command) {
                const auto* pause = std::get_if<detail::SessionPauseSettlement>(&command);
                if (pause && pause->buffer)
                    detail::GameplaySettlementAccess::injectPauseSyncFailureForTest(*pause->buffer);
            };
        }
        std::vector<DeliveredSettlement> delivered;
        player::ExecutionHost* hostPointer = nullptr;
        unsigned finished{};
        auto wired = ports(pumps);
        wired.onRunFinished = [&](detail::CompletedRun&&) { ++finished; };
        wired.now = [] { return std::chrono::steady_clock::now(); };
        wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                                 const pb::GameplaySettlementDictionary& dictionary) {
            delivered.push_back({run, event, dictionary});
            // The drain is sealed before the terminal ACK. Inject the reply failure after that ACK
            // on the same session job: the already delivered prefix must survive the reported
            // failure.
            if (fault == Fault::AfterAck && hostPointer != nullptr) {
                hostPointer->testFailNextDrainReplyAfterAck();
            }
        };
        auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
        REQUIRE(created);
        auto host = std::move(*created);
        hostPointer = host.get();
        auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
            "host.events-pause-failure", "gameplay/realtime", fixture.realtimeBytes,
            fixture.configuration, fixture.descriptors, fixture.provider,
            pb::GameplayPrepareIntent::Presentation));
        REQUIRE(host->load(std::move(source)));
        const pb::GameplayRunKey run{host->context().sessionScope, host->context().runEpoch};

        auto clock = fixture.clock();
        clock.segment = host->context().clockSegment;
        clock.source = pb::ClockFramePosition{3000000, 1000000};
        clock.presented = clock.source;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
        const auto waiting = host->advance(clock);
        REQUIRE(waiting);
        REQUIRE(waiting->disposition == pb::GameplayAdvanceDisposition::Waiting);
        REQUIRE(delivered.empty());

        auto pauseClock = clock;
        pauseClock.publicationSequence = clock.publicationSequence + 1;
        pauseClock.sampleMonotonicUs = nowUs();
        pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
        pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
        pauseClock.presented = pauseClock.source;
        const auto paused = host->pause(pauseClock);
        // The prefix survives a post-ACK diagnostic. Only a normal seal retains a score;
        // neither Pause nor cleanup constitutes the outer end of the run.
        CHECK(host->naturalSettled() == (fault != Fault::PauseSync));
        if (fault == Fault::None) {
            REQUIRE(paused);
        } else {
            REQUIRE_FALSE(paused);
            CHECK(paused.error().code() == (fault == Fault::AfterAck
                                                ? "host.rpa.control_pending"
                                                : "playback.gameplay.invalid"));
        }
        REQUIRE(delivered.size() == 3);
        for (const auto& record : delivered)
            CHECK(record.run == run);
        CHECK(finished == 0);
        REQUIRE(player::HostSettlementTestAccess::owns(*host));
        static_cast<void>(host->close());
        REQUIRE(delivered.size() == 3);
        CHECK(finished == 0);
        return delivered;
    };
    const auto normal = runPause(Fault::None);
    auto fault = Fault::AfterAck;
    SECTION("host drain reply fails after ACK") {
        fault = Fault::AfterAck;
    }
    SECTION("worker Pause synchronization fails after sealing") {
        fault = Fault::PauseSync;
    }
    const auto faulted = runPause(fault);
    for (std::size_t i = 0; i < normal.size(); ++i) {
        CAPTURE(i);
        checkSameEvent(faulted[i].event, normal[i].event);
        const auto phase = normal[i].event.phaseIndex;
        REQUIRE(phase < normal[i].dictionary.phases.size());
        REQUIRE(phase < faulted[i].dictionary.phases.size());
        CHECK(faulted[i].dictionary.phases[phase].phase ==
              normal[i].dictionary.phases[phase].phase);
        CHECK(faulted[i].dictionary.phases[phase].requirement ==
              normal[i].dictionary.phases[phase].requirement);
        CHECK(faulted[i].dictionary.grades == normal[i].dictionary.grades);
    }
}

TEST_CASE("p4_12_compiled_worker_preserves_faulted_pause_resume_and_stop_prefixes",
          "[p4-12][rpa][host][settlement][failure]") {
    enum class Seal { Pause, PauseSyncFailure, Resume, Stop };
    auto seal = Seal::Pause;
    SECTION("Pause drain") {
        seal = Seal::Pause;
    }
    SECTION("Pause sync failure") {
        seal = Seal::PauseSyncFailure;
    }
    SECTION("Resume release") {
        seal = Seal::Resume;
    }
    SECTION("StopCut") {
        seal = Seal::Stop;
    }

    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::atomic<bool> faultArmed{};
    std::atomic<std::uint64_t> sealingJob{};
    std::atomic<std::size_t> traceSize{};
    auto isSealingJob = [seal](const detail::SessionCommand& command) {
        switch (seal) {
        case Seal::Pause:
        case Seal::PauseSyncFailure:
            return std::holds_alternative<detail::SessionPauseSettlement>(command);
        case Seal::Resume:
            return std::holds_alternative<detail::SessionResumeSettlement>(command);
        case Seal::Stop:
            return std::holds_alternative<detail::SessionStop>(command);
        }
        return false;
    };
    settings.session.beforeDispatch = [&](std::uint64_t id, const detail::SessionCommand& cmd) {
        if (isSealingJob(cmd))
            sealingJob = id;
    };
    settings.session.beforeSettlementForTest = [&](PlaybackSession& session,
                                                   const detail::SessionCommand& cmd) {
        if (!isSealingJob(cmd))
            return;
        if (seal == Seal::PauseSyncFailure) {
            const auto* pause = std::get_if<detail::SessionPauseSettlement>(&cmd);
            if (pause && pause->buffer) {
                detail::GameplaySettlementAccess::injectPauseSyncFailureForTest(*pause->buffer);
                faultArmed = true;
            }
            return;
        }
        if (const auto* resume = std::get_if<detail::SessionResumeSettlement>(&cmd))
            traceSize = resume->reconciliation.trace.size();
        auto* kernel = detail::GameplaySettlementAccess::sessionForTest(session);
        if (kernel != nullptr) {
            using cuexis::judgement::runtime::detail::AdvanceFaultPoint;
            faultArmed =
                cuexis::judgement::detail::KernelTestAccess::injectAdvance(
                    *kernel, static_cast<std::uint8_t>(AdvanceFaultPoint::afterSealFold), 1, {})
                    .has_value();
        }
    };
    std::vector<pb::GameplaySettlementEvent> events;
    events.reserve(8);
    std::size_t eventsAtAck{};
    bool sawAck{};
    settings.session.replyAcknowledged = [&](std::uint64_t id) {
        if (id == sealingJob) {
            eventsAtAck = events.size();
            sawAck = true;
        }
    };
    unsigned finished{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary&) { events.push_back(event); };
    wired.onRunFinished = [&](detail::CompletedRun&&) { ++finished; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.p412.fold", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE(host->load(std::move(source)));
    auto clock = fixture.clock();
    clock.segment = host->context().clockSegment;
    auto setClock = [&](std::int64_t position) {
        ++clock.publicationSequence;
        clock.source = {position, 1000000};
        clock.presented = clock.source;
        clock.sampleMonotonicUs = nowUs();
        clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    };
    setClock(100000);
    auto waiting = host->advance(clock);
    REQUIRE(waiting);
    REQUIRE(waiting->disposition == GameplayAdvanceDisposition::Waiting);
    auto press = input();
    press.observationTick = {487805};
    press.sequence = 1;
    REQUIRE(host->capture(press));
    setClock(600000);
    std::size_t before{};
    auto old = host->context();
    const auto failed = [&]() -> core::Result<void> {
        if (seal == Seal::Pause || seal == Seal::PauseSyncFailure)
            return host->pause(clock);
        if (seal == Seal::Stop)
            return host->stop({600000}, [&](const HostContext&) -> core::Result<ClockObservation> {
                return clock;
            });
        REQUIRE(host->pause(clock));
        REQUIRE(events.size() == 1);
        CHECK(events.front().outcome == pb::GameplayOutcome::Hit);
        before = events.size();
        old = host->context();
        auto release = press;
        release.action = pb::GameplayInputAction::Release;
        release.sequence = 2;
        REQUIRE(host->pausedCut());
        release.observationTick = {*host->pausedCut()};
        REQUIRE(host->capture(release));
        ++clock.segment;
        setClock(800000);
        return host->resume(
            [&](const HostContext&) -> core::Result<ClockObservation> { return clock; });
    }();
    REQUIRE(faultArmed.load());
    REQUIRE_FALSE(failed);
    CHECK(failed.error().code() == (seal == Seal::PauseSyncFailure
                                        ? "playback.gameplay.invalid"
                                        : "host.rpa.settlement_faulted"));
    REQUIRE(events.size() > before);
    CHECK(sawAck);
    CHECK(eventsAtAck == events.size());
    CHECK(host->failedUnrecovered());
    CHECK(host->context().runEpoch == old.runEpoch);
    CHECK(host->context().clockSegment == old.clockSegment);
    CHECK(finished == 0);
    CHECK_FALSE(host->completedRun());
    REQUIRE(player::HostSettlementTestAccess::owns(*host));
    auto buffer = player::HostSettlementTestAccess::take(*host);
    const auto prefix = bufferedEvents(buffer);
    REQUIRE(prefix.size() == events.size() - before);
    for (std::size_t i = 0; i < prefix.size(); ++i)
        checkSameEvent(events[before + i], prefix[i]);
    if (seal == Seal::Resume) {
        CHECK(traceSize.load() == 1);
        for (const auto& event : prefix) {
            CHECK(event.outcome == pb::GameplayOutcome::Miss);
            CHECK(event.tick.value == *host->pausedCut());
        }
        REQUIRE(prefix.back().phaseIndex < buffer.dictionary().phases.size());
        CHECK(buffer.dictionary().phases[prefix.back().phaseIndex].phase ==
              pb::GameplayPhase::Tail);
        CHECK_FALSE(prefix.back().error);
        CHECK_FALSE(prefix.back().direction);
    }
    player::HostSettlementTestAccess::give(
        *host, std::make_shared<pb::GameplaySettlementBuffer>(std::move(buffer)));
    const auto delivered = events.size();
    CHECK_FALSE(host->stop({800000}));
    CHECK_FALSE(
        host->resume([&](const HostContext&) -> core::Result<ClockObservation> { return clock; }));
    static_cast<void>(host->close());
    CHECK(events.size() == delivered);
    CHECK(finished == 0);
}

TEST_CASE("t14_events_foreign_identity_completed_reply_delivers_no_event_or_score",
          "[rpa][host][rr][settlement][events][identity][on-settlement][negative]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::vector<DeliveredSettlement> delivered;
    std::vector<playback::detail::CompletedRun> finished;
    finished.reserve(2);
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        finished.push_back(std::move(run));
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-identity", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto context = (*host)->context();
    const auto key = pb::GameplayRunKey{context.sessionScope, context.runEpoch};
    const auto execution =
        pb::GameplayExecutionContext{context.sessionScope, context.clockSegment, context.runEpoch};

    // Pause before the fixture's natural terminal horizon: its drain is a live prefix with no
    // completed score, so the synthetic Completed reply below is the only score this test may
    // ever hand over.
    auto clock = fixture.clock();
    clock.segment = context.clockSegment;
    clock.source = pb::ClockFramePosition{100000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    const auto waiting = (*host)->advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == pb::GameplayAdvanceDisposition::Waiting);
    auto press = input();
    press.observationTick = {487805};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));
    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{600000, 1000000};
    pauseClock.presented = pauseClock.source;
    REQUIRE((*host)->pause(pauseClock));
    REQUIRE(delivered.size() == 1);
    CHECK(finished.empty());
    auto buffer = player::HostSettlementTestAccess::take(**host);
    const auto buffered = bufferedEvents(buffer);
    REQUIRE(buffered.size() == 1);
    CHECK(buffered.front().outcome == pb::GameplayOutcome::Hit);
    const auto deliveredBeforeCompletion = delivered.size();
    auto bufferHandle = std::make_shared<pb::GameplaySettlementBuffer>(std::move(buffer));

    // Distinct field values expose dropped or transposed fields in the result handoff.
    const pb::GameplayNormalizedScoreResult expectedScore{11,     17,     23, 29, 700000,
                                                          300000, 691886, 3,  5};
    const auto completedReply = [&](pb::GameplayRunKey run, pb::GameplayExecutionContext origin,
                                    std::uint64_t requestId = 20,
                                    std::uint64_t commandOrdinal = 9) {
        playback::detail::SessionSettlementReply reply;
        reply.buffer = bufferHandle;
        pb::GameplayAdvanceOutcome outcome;
        outcome.run = run;
        outcome.written = buffered.size();
        outcome.status = pb::GameplayAdvanceStatus::Completed;
        outcome.score = expectedScore;
        reply.outcome = outcome;
        reply.origin =
            playback::detail::RealtimeAdvanceOrigin{origin, requestId, commandOrdinal, 1};
        return reply;
    };
    // Install the expected advance identity at the host test seam. The injected reply still has
    // to pass the production host's identity gate before either callback can run.
    const pb::GameplayAdvanceRequest admitted{execution, 20, 9, {}};
    player::HostSettlementTestAccess::expectAdvance(**host, admitted);
    const auto checkCompletion = [&] {
        REQUIRE(delivered.size() == deliveredBeforeCompletion + buffered.size());
        for (std::size_t i = 0; i < buffered.size(); ++i) {
            CHECK(delivered[deliveredBeforeCompletion + i].run == key);
            checkSameEvent(delivered[deliveredBeforeCompletion + i].event, buffered[i]);
        }
        CHECK(finished.empty());
        REQUIRE((*host)->naturalSettled());
        REQUIRE((*host)->stop(pb::GameplayTick{600000}));
        REQUIRE(finished.size() == 1);
        CHECK(finished.front().run == key);
        const auto* score =
            std::get_if<pb::GameplayNormalizedScoreResult>(&finished.front().result);
        REQUIRE(score);
        CHECK(score->j == expectedScore.j);
        CHECK(score->jMax == expectedScore.jMax);
        CHECK(score->c == expectedScore.c);
        CHECK(score->cMax == expectedScore.cMax);
        CHECK(score->mj == expectedScore.mj);
        CHECK(score->mc == expectedScore.mc);
        CHECK(score->score == expectedScore.score);
        CHECK(score->combo == expectedScore.combo);
        CHECK(score->maxCombo == expectedScore.maxCombo);
    };

    SECTION("a sealed Completed score survives an independent later diagnostic") {
        auto reply = completedReply(key, execution);
        reply.error = core::Error{"host.rpa.projection_failed", "post-seal diagnostic failed"};
        player::HostSettlementTestAccess::consume(**host, reply);
        checkCompletion();
    }
    SECTION("a wrong RunKey Completed score is reclaimed without event or score") {
        auto foreignKey = key;
        ++foreignKey.runEpoch;
        // Keep the origin valid so only the outcome's RunKey can reject this reply.
        player::HostSettlementTestAccess::consume(**host, completedReply(foreignKey, execution));
        CHECK(delivered.size() == deliveredBeforeCompletion);
        CHECK(finished.empty());
        // The rejected reply did not occupy the one-shot completed-run latch: the identity-matching
        // reply below still reaches both rails exactly once.
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution));
        checkCompletion();
        // The result callback remains one-shot for a repeated reply.
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution));
        CHECK(finished.size() == 1);
    }
    SECTION("a wrong sealed segment or advance request delivers nothing") {
        auto wrongSegment = execution;
        ++wrongSegment.clockSegment;
        player::HostSettlementTestAccess::consume(**host, completedReply(key, wrongSegment));
        CHECK(delivered.size() == deliveredBeforeCompletion);
        CHECK(finished.empty());
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution, 21, 9));
        CHECK(delivered.size() == deliveredBeforeCompletion);
        CHECK(finished.empty());
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution, 20, 10));
        CHECK(delivered.size() == deliveredBeforeCompletion);
        CHECK(finished.empty());
    }

    player::HostSettlementTestAccess::give(**host, bufferHandle);
    REQUIRE((*host)->close());
}

TEST_CASE("t14_events_throwing_observer_is_swallowed_and_the_p_slot_is_reclaimed",
          "[rpa][host][rr][settlement][events][pause][exception][on-settlement]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    unsigned callbackAttempts = 0;
    unsigned finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent,
                             const pb::GameplaySettlementDictionary&) {
        ++callbackAttempts;
        // A receiver that violates the port contract must not turn the sealed terminal into a host
        // fault, and the controller must still consume and reclaim its P slot.
        throw std::runtime_error{"throwing settlement observer"};
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&&) { ++finished; };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-throwing", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{3000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    const auto paused = (*host)->pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
    }
    REQUIRE(paused);
    CHECK((*host)->state() == playback::detail::HostState::paused);
    // Every sealed fact reached the port (the throw is caught per event), the completed score
    // still reached its own rail, and the controller kept ownership of the P slot instead of
    // treating the observer as a host fault.
    CHECK(callbackAttempts == 3);
    CHECK(finished == 0);
    REQUIRE((*host)->naturalSettled());
    REQUIRE((*host)->stop(pb::GameplayTick{5000000}));
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK_FALSE((*host)->failedUnrecovered());
    CHECK(finished == 1);
    REQUIRE((*host)->completedRun().has_value());
    CHECK(
        std::holds_alternative<pb::GameplayNormalizedScoreResult>((*host)->completedRun()->result));
    REQUIRE((*host)->close());
    CHECK(finished == 1);
}

TEST_CASE("t14_p4_05_stop_after_natural_completion_cleans_without_stopcut_or_resend",
          "[rpa][host][rr][settlement][p4-05][stop][realtime]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    constexpr std::int64_t workerClockLeadUs = 1000;
    auto settings = options();
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::atomic<unsigned> stopDispatches{};
    settings.session.beforeDispatch = [&](std::uint64_t,
                                          const playback::detail::SessionCommand& command) {
        if (std::holds_alternative<playback::detail::SessionStop>(command))
            ++stopDispatches;
    };
    std::vector<playback::detail::CompletedRun> finished;
    std::vector<std::string> order;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent,
                             const pb::GameplaySettlementDictionary&) { order.push_back("event"); };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        finished.push_back(std::move(run));
        order.push_back("finished");
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.p4-05.natural-stop", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.source = pb::ClockFramePosition{2000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto first = (*host)->advance(clock);
    if (!first) {
        UNSCOPED_INFO(first.error().code() << ": " << first.error().message());
    }
    REQUIRE(first);
    CHECK(first->disposition == pb::GameplayAdvanceDisposition::Waiting);
    REQUIRE(first->verifiedExclusive);
    const auto inputTick = first->verifiedExclusive->value;
    auto press = input();
    press.observationTick = {inputTick};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {inputTick};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));

    auto completedClock = clock;
    completedClock.publicationSequence = clock.publicationSequence + 1;
    completedClock.sampleMonotonicUs = nowUs();
    completedClock.validUntilMonotonicUs = completedClock.sampleMonotonicUs + 1000000;
    completedClock.source = pb::ClockFramePosition{5000000, 1000000};
    completedClock.presented = completedClock.source;
    auto captureDecision = player::HostSettlementTestAccess::flushCapture(**host, completedClock);
    REQUIRE(captureDecision);
    CHECK(captureDecision->disposition == pb::GameplayAdvanceDisposition::Executed);
    auto completed = (*host)->advance(completedClock);
    if (!completed) {
        UNSCOPED_INFO(completed.error().code() << ": " << completed.error().message());
    }
    REQUIRE(completed);
    CHECK(completed->disposition == pb::GameplayAdvanceDisposition::Executed);
    CHECK(finished.empty());
    CHECK_FALSE((*host)->completedRun());
    REQUIRE((*host)->finishNatural());
    CHECK_FALSE((*host)->finishNatural());
    REQUIRE(finished.size() == 1);
    REQUIRE((*host)->completedRun().has_value());
    REQUIRE_FALSE(order.empty());
    CHECK(order.back() == "finished");
    const auto saved = *(*host)->completedRun();
    const auto savedOrderSize = order.size();
    CHECK(stopDispatches.load() == 0);

    // The run is already naturally Completed. Stop may close the capture route, but it must not
    // dispatch a second StopCut or invoke the completed-run port again.
    auto stopped =
        (*host)->stop(pb::GameplayTick{5000000},
                      player::ExecutionHost::ClockSource{
                          [&](const playback::HostContext&) -> core::Result<pb::ClockObservation> {
                              return completedClock;
                          }});
    if (!stopped) {
        UNSCOPED_INFO(stopped.error().code() << ": " << stopped.error().message());
    }
    REQUIRE(stopped);
    CHECK(stopDispatches.load() == 0);
    CHECK(finished.size() == 1);
    CHECK(order.size() == savedOrderSize);
    REQUIRE((*host)->completedRun().has_value());
    const auto& retained = *(*host)->completedRun();
    CHECK(retained.run == saved.run);
    const auto* beforeScore = std::get_if<pb::GameplayNormalizedScoreResult>(&saved.result);
    const auto* afterScore = std::get_if<pb::GameplayNormalizedScoreResult>(&retained.result);
    REQUIRE(beforeScore);
    REQUIRE(afterScore);
    CHECK(afterScore->j == beforeScore->j);
    CHECK(afterScore->jMax == beforeScore->jMax);
    CHECK(afterScore->c == beforeScore->c);
    CHECK(afterScore->cMax == beforeScore->cMax);
    CHECK(afterScore->mj == beforeScore->mj);
    CHECK(afterScore->mc == beforeScore->mc);
    CHECK(afterScore->score == beforeScore->score);
    CHECK(afterScore->combo == beforeScore->combo);
    CHECK(afterScore->maxCombo == beforeScore->maxCombo);
    CHECK((*host)->state() == playback::detail::HostState::suspended);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->close());
    CHECK(finished.size() == 1);
    CHECK(stopDispatches.load() == 0);
}

TEST_CASE("t14_p4_05_completed_without_score_reports_unavailable_and_skips_stopcut",
          "[rpa][host][rr][settlement][p4-05][missing-score]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::atomic<unsigned> stopDispatches{};
    settings.session.beforeDispatch = [&](std::uint64_t,
                                          const playback::detail::SessionCommand& command) {
        if (std::holds_alternative<playback::detail::SessionStop>(command))
            ++stopDispatches;
    };
    unsigned finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](playback::detail::CompletedRun&&) { ++finished; };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.p4-05.missing-score", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto context = (*host)->context();
    const auto key = pb::GameplayRunKey{context.sessionScope, context.runEpoch};
    const auto execution =
        pb::GameplayExecutionContext{context.sessionScope, context.clockSegment, context.runEpoch};

    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto taken = player::HostSettlementTestAccess::take(**host);
    auto bufferHandle = std::make_shared<pb::GameplaySettlementBuffer>(std::move(taken));
    player::HostSettlementTestAccess::give(**host, bufferHandle);

    const auto completedReply = [&](std::optional<pb::GameplayNormalizedScoreResult> score) {
        playback::detail::SessionSettlementReply reply;
        reply.buffer = bufferHandle;
        pb::GameplayAdvanceOutcome outcome;
        outcome.run = key;
        outcome.written = 0;
        outcome.status = pb::GameplayAdvanceStatus::Completed;
        outcome.score = score;
        reply.outcome = outcome;
        reply.origin = playback::detail::RealtimeAdvanceOrigin{execution, 20, 9, 1};
        return reply;
    };
    const pb::GameplayAdvanceRequest admitted{execution, 20, 9, {}};
    player::HostSettlementTestAccess::expectAdvance(**host, admitted);

    // The first Completed terminal has no score: it must not invoke the port, and a later
    // same-run Completed reply carrying a score must not fill the already-closed result rail.
    player::HostSettlementTestAccess::consume(**host, completedReply(std::nullopt));
    CHECK(finished == 0);
    CHECK_FALSE((*host)->completedRun().has_value());
    const pb::GameplayNormalizedScoreResult lateScore{1, 2, 3, 4, 5, 6, 7, 8, 9};
    player::HostSettlementTestAccess::consume(**host, completedReply(lateScore));
    CHECK(finished == 0);
    CHECK_FALSE((*host)->completedRun().has_value());
    CHECK(stopDispatches.load() == 0);
    REQUIRE((*host)->naturalSettled());

    // Stop after the naturally Completed run reports the missing score, never calls StopCut and
    // never synthesizes a zero-filled or late result.
    const auto stopped = (*host)->stop(pb::GameplayTick{1000000});
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error().code() == "player.session.result_unavailable");
    bool reasonMissing = false;
    bool sessionScopeSeen = false;
    bool runEpochSeen = false;
    for (const auto& entry : stopped.error().context()) {
        if (entry.key == "reason")
            reasonMissing = entry.value == "missing_score";
        if (entry.key == "sessionScope")
            sessionScopeSeen = entry.value == std::to_string(context.sessionScope);
        if (entry.key == "runEpoch")
            runEpochSeen = entry.value == std::to_string(context.runEpoch);
    }
    CHECK(reasonMissing);
    CHECK(sessionScopeSeen);
    CHECK(runEpochSeen);
    CHECK(finished == 0);
    CHECK_FALSE((*host)->completedRun().has_value());
    CHECK(stopDispatches.load() == 0);
    CHECK((*host)->state() == playback::detail::HostState::suspended);
    static_cast<void>((*host)->close());
    CHECK(finished == 0);
    CHECK(stopDispatches.load() == 0);
}

TEST_CASE("t14_events_recovery_drain_delivers_the_sealed_prefix",
          "[rpa][host][rr][settlement][events][recovery][on-settlement]") {
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::mutex gateMutex;
    std::condition_variable gateSignal;
    bool gateEntered = false;
    bool gateOpen = false;
    std::optional<std::uint64_t> gatedJob;
    std::atomic<bool> gateEnabled{false};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.replyDeadline = std::chrono::milliseconds{50};
    // The fixture's compiled windowCloseThreshold is 3 ticks. A fixed 1000us lead on the
    // injectable worker clock puts the waiting horizon past the exclusive frontier even when host
    // and worker sample the same real instant.
    constexpr std::int64_t workerClockLeadUs = 1000;
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    settings.session.beforeDispatch = [&](std::uint64_t id,
                                          const playback::detail::SessionCommand& command) {
        if (!gateEnabled.load(std::memory_order_acquire))
            return;
        const auto* settlement =
            std::get_if<std::shared_ptr<playback::detail::GameplaySettlementCommand>>(&command);
        if (settlement == nullptr || !*settlement)
            return;
        const auto* capture =
            std::get_if<playback::detail::SessionCaptureDelivery>(&(*settlement)->operation);
        if (capture == nullptr ||
            !std::holds_alternative<playback::GameplayCapturePrefix>(capture->delivery.payload))
            return;
        std::unique_lock lock(gateMutex);
        gatedJob = id;
        gateEntered = true;
        gateSignal.notify_all();
        gateSignal.wait(lock, [&] { return gateOpen; });
    };
    std::vector<DeliveredSettlement> delivered;
    unsigned finished = 0;
    std::optional<pb::GameplayRunKey> finishedRun;
    std::atomic<std::int64_t> logicalNs{};
    std::atomic<bool> advanceHostClock{false};
    auto wired = ports(pumps);
    const auto hostClockJumpNs =
        static_cast<std::int64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(settings.replyDeadline).count()) +
        1;
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{
            std::chrono::nanoseconds{logicalNs.load(std::memory_order_acquire)}};
    };
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        if (!advanceHostClock.load(std::memory_order_acquire))
            return {};
        bool entered = false;
        {
            std::lock_guard lock(gateMutex);
            entered = gateEntered;
        }
        if (entered)
            logicalNs.fetch_add(hostClockJumpNs, std::memory_order_acq_rel);
        return {};
    };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        ++finished;
        finishedRun = run.run;
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.events-recovery", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto context = (*host)->context();
    const auto key = pb::GameplayRunKey{context.sessionScope, context.runEpoch};

    auto clock = fixture.clock();
    clock.segment = context.clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = (*host)->advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == GameplayAdvanceDisposition::Waiting);
    REQUIRE(waiting->verifiedExclusive);
    const auto inputTick = waiting->verifiedExclusive->value;
    REQUIRE(waiting->request.horizon.value >= inputTick);
    CHECK(waiting->request.horizon.value - inputTick >= workerClockLeadUs);
    // Equality is an admitted capture frontier, and equal-tick press/release occurrences remain
    // distinct through their sequences/actions and sourceLocalPosition 0/1.
    auto press = input();
    press.observationTick = {inputTick};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {inputTick};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));

    // Only the capture prefix that seals the waiting advance is gated, while the closed batch
    // before it may complete normally. The host clock is frozen until the worker reaches that
    // prefix gate, then jumps past the reply deadline so the timeout cannot race dispatch.
    gateEnabled.store(true, std::memory_order_release);
    advanceHostClock.store(true, std::memory_order_release);
    auto sealedClock = clock;
    sealedClock.publicationSequence = clock.publicationSequence + 1;
    sealedClock.sampleMonotonicUs = nowUs();
    sealedClock.validUntilMonotonicUs = sealedClock.sampleMonotonicUs + 1000000;
    sealedClock.source = pb::ClockFramePosition{5000000, 1000000};
    sealedClock.presented = sealedClock.source;
    const auto timedOut = (*host)->advance(sealedClock);
    advanceHostClock.store(false, std::memory_order_release);
    bool entered = false;
    std::optional<std::uint64_t> retainedJob;
    {
        std::unique_lock lock(gateMutex);
        entered = gateEntered;
        retainedJob = gatedJob;
        gateOpen = true;
        gateEnabled.store(false, std::memory_order_release);
    }
    gateSignal.notify_all();
    REQUIRE_FALSE(timedOut);
    CHECK(timedOut.error().code() == "host.rpa.control_pending");
    CHECK(entered);
    CHECK(delivered.empty());
    REQUIRE(retainedJob.has_value());

    // Wait on the retained prefix job's terminal reply, then make one advance that drains that
    // recovered reply before continuing ordinary work.
    player::HostSettlementTestAccess::worker(**host).waitForReply(*retainedJob,
                                                                  std::chrono::seconds{5});
    auto recoveredClock = sealedClock;
    recoveredClock.publicationSequence = sealedClock.publicationSequence + 1;
    recoveredClock.sampleMonotonicUs = nowUs();
    recoveredClock.validUntilMonotonicUs = recoveredClock.sampleMonotonicUs + 1000000;
    recoveredClock.source = pb::ClockFramePosition{6000000, 1000000};
    recoveredClock.presented = recoveredClock.source;
    auto recovered = (*host)->advance(recoveredClock);
    if (!recovered) {
        UNSCOPED_INFO(recovered.error().code() << ": " << recovered.error().message());
        for (const auto& entry : recovered.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(recovered);
    REQUIRE(delivered.size() == 3);
    // Recovery seals the prefix without publishing the score until the outer completion.
    CHECK(finished == 0);
    REQUIRE((*host)->finishNatural());
    CHECK(finished == 1);
    REQUIRE(finishedRun.has_value());
    CHECK(*finishedRun == key);
    for (const auto& record : delivered) {
        CHECK(record.run == key);
        REQUIRE(record.event.phaseIndex < record.dictionary.phases.size());
    }
    auto recoveredBuffer = player::HostSettlementTestAccess::take(**host);
    const auto buffered = bufferedEvents(recoveredBuffer);
    REQUIRE(buffered.size() == 3);
    for (std::size_t index = 0; index < buffered.size(); ++index)
        checkSameEvent(delivered[index].event, buffered[index]);
    player::HostSettlementTestAccess::give(
        **host, std::make_shared<pb::GameplaySettlementBuffer>(std::move(recoveredBuffer)));
    REQUIRE((*host)->close());
}

TEST_CASE("p4_12_public_experimental_advance_rejects_a_real_sealed_fault",
          "[p4-12][playback][settlement][public-facade][fault]") {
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

    auto* kernel = pb::detail::GameplaySettlementAccess::sessionForTest(session);
    REQUIRE(kernel != nullptr);
    using cuexis::judgement::runtime::detail::AdvanceFaultPoint;
    REQUIRE(cuexis::judgement::detail::KernelTestAccess::injectAdvance(
                *kernel, static_cast<std::uint8_t>(AdvanceFaultPoint::afterSealFold), 1, {})
                .has_value());

    auto sealed = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    REQUIRE_FALSE(sealed);
    CHECK(sealed.error().code() == "host.rpa.settlement_faulted");
    REQUIRE(buffer.at(0).has_value());
    auto state = pb::experimental::gameplayState(session);
    REQUIRE(state);
    CHECK(*state == pb::GameplayState::Faulted);
}

namespace {
void checkFaultedPausePrefix(const std::optional<pb::GameplayStepSettlement>& prefix,
                             const pb::GameplaySettlementBuffer& buffer, pb::GameplayRunKey run,
                             const pb::GameplayPauseSettlementReply& normal,
                             const pb::GameplaySettlementBuffer& normalBuffer,
                             pb::GameplayRunKey normalRun, std::int64_t cut) {
    REQUIRE(prefix.has_value());
    REQUIRE(normal.settlement.has_value());
    const auto& outcome = prefix->outcome;
    const auto& normalOutcome = normal.settlement->outcome;
    CHECK(run != normalRun);
    CHECK(prefix->run == run);
    CHECK(outcome.run == run);
    CHECK(normal.settlement->run == normalRun);
    CHECK(normalOutcome.run == normalRun);
    CHECK(outcome.processedThrough == normalOutcome.processedThrough);
    // The cut settles every phase in this fixture. The settlement completes even though the
    // successful control operation leaves the playback session Paused.
    CHECK(normalOutcome.status == pb::GameplayAdvanceStatus::Completed);
    CHECK(outcome.status == pb::GameplayAdvanceStatus::Faulted);
    CHECK(outcome.fault.stage == pb::GameplayAdvanceFaultStage::Control);
    CHECK(outcome.fault.reason == pb::GameplayAdvanceFaultReason::Invariant);
    CHECK_FALSE(outcome.score.has_value());
    REQUIRE(normalOutcome.score.has_value());
    REQUIRE(outcome.written == 3);
    REQUIRE(normalOutcome.written == outcome.written);
    const auto events = bufferedEvents(buffer);
    const auto normalEvents = bufferedEvents(normalBuffer);
    REQUIRE(events.size() == outcome.written);
    REQUIRE(normalEvents.size() == normalOutcome.written);
    for (std::size_t i = 0; i < events.size(); ++i) {
        CAPTURE(i);
        checkSameEvent(events[i], normalEvents[i]);
        CHECK(events[i].tick.value <= cut);
        REQUIRE(events[i].phaseIndex < buffer.dictionary().phases.size());
    }
}
} // namespace

TEST_CASE("p4_12_pause_tail_action_failure_faults_the_sealed_outcome_and_keeps_prefix",
          "[p4-12][playback][settlement][pause][tail][failure]") {
    CompiledRealtimeFixture fixture;
    constexpr std::int64_t cut = 5'000'000;
    constexpr std::int64_t tailAnchor = 100;
    const auto preparePause = [&](pb::PlaybackSession& session) {
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));

        auto eof = fixture.clock();
        eof.source = pb::ClockFramePosition{cut, 1'000'000};
        eof.presented = eof.source;
        eof.maximumPresented = eof.presented;
        eof.playback = pb::ClockPlaybackState::EndOfStream;
        eof.sampleMonotonicUs = tailAnchor;
        eof.validUntilMonotonicUs = tailAnchor + 1'000;
        auto tail = pb::experimental::beginRealtimeTail(
            session, eof, 2, {{1, 1}, 9'000'000, 0, "p4-12-tail", true}, tailAnchor);
        if (!tail)
            UNSCOPED_INFO(tail.error().code() << ": " << tail.error().message());
        REQUIRE(tail);
        REQUIRE(tail->terminalHorizon > cut);

        const pb::GameplayExecutionContext execution{1, 2, 1};
        REQUIRE(pb::experimental::deliverGameplayCapture(
            session, {execution, 0, pb::GameplayEpochEnd{{cut}, 1}}, eof, tailAnchor + 1));
        REQUIRE(pb::experimental::acceptGameplayControl(session, execution, 0));
        return buffer;
    };
    pb::PlaybackSession normalSession{fixture.caps()};
    auto normalBuffer = preparePause(normalSession);
    const auto normalRun = ok(pb::experimental::queryGameplayStopCut(normalSession)).run;
    const auto normal = pb::experimental::pauseRealtimeGameplaySettlement(
        normalSession, tailAnchor + 1, normalBuffer);
    REQUIRE(normal);
    CHECK(ok(pb::experimental::gameplayState(normalSession)) == pb::GameplayState::Paused);
    pb::PlaybackSession session{fixture.caps()};
    auto buffer = preparePause(session);
    const auto run = ok(pb::experimental::queryGameplayStopCut(session)).run;

    // The epoch is confirmed at a valid tail sample. Only the later clock adoption receives the
    // deliberately invalid action timestamp, after the scheduler has sealed the cut.
    std::optional<pb::GameplayStepSettlement> prefix;
    auto paused =
        pb::detail::ExecutionHostAccess::pauseSettlement(session, tailAnchor - 1, buffer, prefix);
    REQUIRE_FALSE(paused);
    CHECK(paused.error().code() == "host.rpa.clock_invalid");
    CHECK(paused.error().message() == "Tail pause action rejected");
    checkFaultedPausePrefix(prefix, buffer, run, *normal, normalBuffer, normalRun, cut);
    auto state = pb::experimental::gameplayState(session);
    REQUIRE(state);
    CHECK(*state == pb::GameplayState::Faulted);
}

TEST_CASE("p4_12_pause_state_sync_failure_faults_the_sealed_outcome_and_keeps_prefix",
          "[p4-12][playback][settlement][pause][sync][failure]") {
    CompiledRealtimeFixture fixture;
    constexpr std::int64_t cut = 5'000'000;
    const auto preparePause = [&](pb::PlaybackSession& session) {
        startSession(session, fixture);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        const pb::GameplayExecutionContext execution{1, 1, 1};
        auto clock = fixture.clock();
        clock.source = pb::ClockFramePosition{cut, 1'000'000};
        clock.presented = clock.source;
        REQUIRE(pb::experimental::deliverGameplayCapture(
            session, {execution, 0, pb::GameplayEpochEnd{{cut}, 1}}, clock, 0));
        REQUIRE(pb::experimental::acceptGameplayControl(session, execution, 0));
        return buffer;
    };
    pb::PlaybackSession normalSession{fixture.caps()};
    auto normalBuffer = preparePause(normalSession);
    const auto normalRun = ok(pb::experimental::queryGameplayStopCut(normalSession)).run;
    const auto normal =
        pb::experimental::pauseRealtimeGameplaySettlement(normalSession, 0, normalBuffer);
    REQUIRE(normal);
    CHECK(ok(pb::experimental::gameplayState(normalSession)) == pb::GameplayState::Paused);
    pb::PlaybackSession session{fixture.caps()};
    auto buffer = preparePause(session);
    const auto run = ok(pb::experimental::queryGameplayStopCut(session)).run;
    pb::detail::GameplaySettlementAccess::injectPauseSyncFailureForTest(buffer);

    std::optional<pb::GameplayStepSettlement> prefix;
    auto paused = pb::detail::ExecutionHostAccess::pauseSettlement(session, 0, buffer, prefix);
    REQUIRE_FALSE(paused);
    CHECK(paused.error().code() == "playback.gameplay.invalid");
    CHECK(paused.error().message() == "Injected Pause settlement state synchronization failure");
    checkFaultedPausePrefix(prefix, buffer, run, *normal, normalBuffer, normalRun, cut);
    auto state = pb::experimental::gameplayState(session);
    REQUIRE(state);
    CHECK(*state == pb::GameplayState::Faulted);
}

TEST_CASE("t14_post_open_realtime_worker_failure_rolls_back_audio_and_preserves_errors",
          "[rpa][host][rr][settlement][realtime][failure][rollback]") {
    CompiledRealtimeFixture fixture{true};
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> deviceOpened{};
    std::atomic<bool> audioActivated{};
    std::atomic<bool> failureWasPostOpen{};
    std::atomic<bool> failureWasPostActivate{};
    std::atomic<bool> rollbackCloseInjected{};
    bool failRollbackClose = true;
    auto wired = ports(pumps);
    wired.audioDevice = [&](audio::AudioClipStore& store)
        -> core::Result<std::unique_ptr<playback::detail::OwnedAudioDevice>> {
        deviceOpened.store(true, std::memory_order_release);
        return std::unique_ptr<playback::detail::OwnedAudioDevice>{
            std::make_unique<rpa_b5_host_fixture::Device>(store)};
    };
    // The real rollback Close is invoked inside InitialLoadRollback. Fail it once at the cleanup
    // boundary so the error remains observable, then allow the caller's retry to finish teardown.
    wired.beforeClosePhase = [&](player::ExecutionClosePhase phase) -> core::Result<void> {
        if (phase == player::ExecutionClosePhase::cleanup && failRollbackClose) {
            failRollbackClose = false;
            rollbackCloseInjected.store(true, std::memory_order_release);
            return core::unexpected(
                core::Error{"test.rollback.close_failed", "Injected rollback Close failure"});
        }
        return {};
    };
    auto settings = options();
    settings.sourceMode = PlaybackMode::HostClock;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    settings.audio.openDeviceOnStart = true;
    settings.audio.beforeDispatchForTest = [&](std::uint64_t,
                                               const detail::AudioWorkerCommand& command) {
        if (command.kind == detail::AudioWorkerCommandKind::activate)
            audioActivated.store(true, std::memory_order_release);
    };
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (!std::holds_alternative<detail::SessionRealtimeStart>(command))
            return;
        failureWasPostOpen.store(deviceOpened.load(std::memory_order_acquire),
                                 std::memory_order_release);
        failureWasPostActivate.store(audioActivated.load(std::memory_order_acquire),
                                     std::memory_order_release);
        throw std::runtime_error{"Injected post-open realtime worker failure"};
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.post-open", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    auto loaded = (*host)->load(std::move(source));
    REQUIRE_FALSE(loaded);
    CHECK(loaded.error().code() == "host.rpa.capacity_exceeded");
    CHECK(deviceOpened.load());
    CHECK(audioActivated.load());
    CHECK(failureWasPostOpen.load());
    CHECK(failureWasPostActivate.load());
    CHECK(rollbackCloseInjected.load());
    CHECK((*host)->hasAudio());
    CHECK((*host)->state() == playback::detail::HostState::closing);
    CHECK((*host)->failedUnrecovered());
    REQUIRE((*host)->closeFirstError().has_value());
    CHECK((*host)->closeFirstError()->code() == "test.rollback.close_failed");

    REQUIRE((*host)->close());
    CHECK((*host)->state() == playback::detail::HostState::closed);
    CHECK((*host)->failedUnrecovered());
    REQUIRE((*host)->closeFirstError().has_value());
    CHECK((*host)->closeFirstError()->code() == "test.rollback.close_failed");
    auto publication = (*host)->audioPublication();
    REQUIRE(publication);
    CHECK(publication->clock.source.state == audio::PlaybackState::Empty);
    REQUIRE((*host)->close());
    CHECK((*host)->state() == playback::detail::HostState::closed);
}

TEST_CASE("t14_post_host_no_audio_failure_retires_created_host",
          "[rpa][host][rr][settlement][realtime][failure][rollback][no-audio]") {
    // The default compiled fixture has no audio track. Fail the realtime start after the host
    // coordinator and renderer owner have been created, then prove the initial-load guard closes
    // that host even though no AudioWorker was ever opened.
    CompiledRealtimeFixture fixture;
    CompiledCapabilityRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> deviceOpened{};
    std::atomic<bool> failureWasPostHost{};
    std::atomic<bool> rollbackCloseInjected{};
    bool failRollbackClose = true;
    auto wired = ports(pumps);
    wired.audioDevice = [&](audio::AudioClipStore& store)
        -> core::Result<std::unique_ptr<playback::detail::OwnedAudioDevice>> {
        deviceOpened.store(true, std::memory_order_release);
        return std::unique_ptr<playback::detail::OwnedAudioDevice>{
            std::make_unique<rpa_b5_host_fixture::Device>(store)};
    };
    wired.beforeClosePhase = [&](player::ExecutionClosePhase phase) -> core::Result<void> {
        if (phase == player::ExecutionClosePhase::cleanup && failRollbackClose) {
            failRollbackClose = false;
            rollbackCloseInjected.store(true, std::memory_order_release);
            return core::unexpected(core::Error{"test.no_audio.rollback.close_failed",
                                                "Injected no-audio rollback Close failure"});
        }
        return {};
    };
    auto settings = options();
    settings.sourceMode = PlaybackMode::ChartClock;
    settings.session.capabilities = fixture.caps();
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.no-audio"};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (!std::holds_alternative<detail::SessionRealtimeStart>(command))
            return;
        failureWasPostHost.store(true, std::memory_order_release);
        throw std::runtime_error{"Injected no-audio post-host initial load failure"};
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(cuexis::playback::experimental::fromGameplayPacked(
        "host.no-audio", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    auto loaded = (*host)->load(std::move(source));
    REQUIRE_FALSE(loaded);
    // The rollback guard must preserve the initial Load error, not replace it with a Close error.
    CHECK(loaded.error().code() == "host.rpa.capacity_exceeded");
    CHECK(failureWasPostHost.load());
    CHECK_FALSE(deviceOpened.load());
    CHECK(rollbackCloseInjected.load());
    CHECK_FALSE((*host)->hasAudio());
    CHECK((*host)->state() == playback::detail::HostState::closing);
    CHECK((*host)->failedUnrecovered());
    REQUIRE((*host)->closeFirstError().has_value());
    CHECK((*host)->closeFirstError()->code() == "test.no_audio.rollback.close_failed");
    REQUIRE((*host)->close());
    CHECK((*host)->state() == playback::detail::HostState::closed);
    CHECK((*host)->failedUnrecovered());
    REQUIRE((*host)->closeFirstError().has_value());
    CHECK((*host)->closeFirstError()->code() == "test.no_audio.rollback.close_failed");
    REQUIRE((*host)->close());
    CHECK((*host)->state() == playback::detail::HostState::closed);
}
