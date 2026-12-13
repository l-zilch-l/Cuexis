#include "../../app/player/src/execution_host_units_internal.hpp"
#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "rr_host_settlement_test_access.hpp"

#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <condition_variable>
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
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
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

    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    auto captured = (*host)->capture(event);
    if (!captured) {
        UNSCOPED_INFO(captured.error().code() << ": " << captured.error().message());
        for (const auto& entry : captured.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(captured);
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
    CHECK(finished == 1);
    CHECK(scoreSeen);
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
        "host.timeout", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    REQUIRE(player::HostSettlementTestAccess::owns(**host));

    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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

TEST_CASE("CLK-02 a Stop from Paused reuses the closed prefix and completes once",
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    // the run reaches its natural terminal horizon. The following Stop must reuse that frozen
    // prefix rather than cut the route a second time.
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
    const auto eventsAtPause = events.size();

    // The Pause froze the capture frontier at its cut. A Stop cutoff behind that frozen frontier
    // would be a time reversal, so the Stop asks for the ordinary terminal cutoff past it.
    auto stopped = (*host)->stop(playback::GameplayTick{2000000});
    if (!stopped) {
        UNSCOPED_INFO(stopped.error().code() << ": " << stopped.error().message());
        for (const auto& entry : stopped.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(stopped);
    REQUIRE(completed);
    CHECK(finished == 1);
    // Any StopCut events predate the one completed score, and the paused prefix is not delivered a
    // second time: every event that arrives with the Stop differs from the paused ones.
    REQUIRE(order.size() >= eventsAtPause + 1);
    CHECK(order.back() == "finished");
    for (std::size_t index = 0; index + 1 < order.size(); ++index)
        CHECK(order[index] == "event");
    CHECK(events.size() == order.size() - 1);
    // The paused prefix itself carries no sealed events for this fixture; the StopCut still must
    // deliver its own events before the one completed score, without replaying an earlier copy.
    CHECK_FALSE(events.empty());
    for (std::size_t later = eventsAtPause; later < events.size(); ++later) {
        for (std::size_t earlier = 0; earlier < eventsAtPause; ++earlier) {
            const bool duplicate = events[later].tick.value == events[earlier].tick.value &&
                                   events[later].phaseIndex == events[earlier].phaseIndex &&
                                   events[later].gradeIndex == events[earlier].gradeIndex &&
                                   events[later].outcome == events[earlier].outcome &&
                                   events[later].error == events[earlier].error &&
                                   events[later].direction == events[earlier].direction;
            CHECK_FALSE(duplicate);
        }
    }
    CHECK(player::HostSettlementTestAccess::owns(**host));

    auto again = (*host)->stop(playback::GameplayTick{3000000});
    CHECK_FALSE(again);
    CHECK(finished == 1);
    // Cleanup after a Stop from Paused is not part of this vector: the host `close()` currently
    // rejects the capture route with `host.rpa.context_stale` after this sequence, which is
    // registered as an unclosed product defect in the T-14 card. The owning host destructs here.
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
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    // Waiting carries no settlement: no event and no completed score may be fabricated here.
    CHECK(delivered.empty());
    CHECK(order.empty());

    auto press = input();
    press.observationTick = {4000000};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));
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

    // The capture-triggered seal delivered its whole prefix before the one completed score.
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

TEST_CASE("t14_events_compiled_pause_drain_delivers_prefix_without_score",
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
    unsigned finished = 0;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&&) { ++finished; };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    // Pause may seal the drain prefix but it never consumes the normal completion score.
    CHECK(finished == 0);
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
    CHECK(player::HostSettlementTestAccess::owns(**host));
    REQUIRE((*host)->close());

    // No observer is a valid assembly: the controller still consumes and reclaims the P slot.
    CompiledCapabilityRenderer silentRenderer;
    auto silentWired = ports(pumps);
    silentWired.now = [] { return std::chrono::steady_clock::now(); };
    auto silentHost =
        player::ExecutionHost::create(silentRenderer, settings, std::move(silentWired));
    REQUIRE(silentHost);
    auto silentSource = ok(pb::PlaybackSource::fromGameplayPacked(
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
    player::ExecutionHost* hostPointer = nullptr;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary& dictionary) {
        delivered.push_back({run, event, dictionary});
        // The drain is sealed before the terminal ACK. Inject the reply failure after that ACK on
        // the same session job: the already delivered prefix must survive the reported failure.
        if (hostPointer != nullptr) {
            hostPointer->testFailNextDrainReplyAfterAck();
        }
    };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    hostPointer = host.get();
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
        "host.events-pause-failure", "gameplay/realtime", fixture.realtimeBytes,
        fixture.configuration, fixture.descriptors, fixture.provider,
        pb::GameplayPrepareIntent::Presentation));
    REQUIRE(host->load(std::move(source)));

    auto clock = fixture.clock();
    clock.segment = host->context().clockSegment;
    clock.source = pb::ClockFramePosition{3000000, 1000000};
    clock.presented = clock.source;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE(host->advance(clock));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    const auto paused = host->pause(pauseClock);
    REQUIRE_FALSE(paused);
    CHECK(paused.error().code() == "host.rpa.control_pending");
    // The sealed drain prefix was delivered first; the failure is reported afterwards and the
    // owning P slot is still reclaimed.
    REQUIRE_FALSE(delivered.empty());
    for (const auto& record : delivered) {
        REQUIRE(record.event.phaseIndex < record.dictionary.phases.size());
    }
    CHECK(player::HostSettlementTestAccess::owns(*host));
    static_cast<void>(host->close());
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
    unsigned finished = 0;
    std::optional<pb::GameplayRunKey> finishedRun;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
        "host.events-identity", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto context = (*host)->context();
    const auto key = pb::GameplayRunKey{context.sessionScope, context.runEpoch};
    const auto execution =
        pb::GameplayExecutionContext{context.sessionScope, context.clockSegment, context.runEpoch};

    // A Pause drain seals a real three-fact prefix without consuming the normal completion score,
    // so the synthetic Completed reply below is the only score this test may ever hand over.
    auto clock = fixture.clock();
    clock.segment = context.clockSegment;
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
    REQUIRE((*host)->pause(pauseClock));
    REQUIRE(delivered.size() == 3);
    CHECK(finished == 0);
    auto buffer = player::HostSettlementTestAccess::take(**host);
    const auto buffered = bufferedEvents(buffer);
    REQUIRE(buffered.size() == 3);
    auto bufferHandle = std::make_shared<pb::GameplaySettlementBuffer>(std::move(buffer));

    const auto completedReply = [&](pb::GameplayRunKey run, pb::GameplayExecutionContext origin,
                                    std::uint64_t requestId = 20,
                                    std::uint64_t commandOrdinal = 9) {
        playback::detail::SessionSettlementReply reply;
        reply.buffer = bufferHandle;
        pb::GameplayAdvanceOutcome outcome;
        outcome.run = run;
        outcome.written = buffered.size();
        outcome.status = pb::GameplayAdvanceStatus::Completed;
        outcome.score = pb::GameplayNormalizedScoreResult{1, 3, 0, 0, 1, 0, 0, 1, 1};
        reply.outcome = outcome;
        reply.origin =
            playback::detail::RealtimeAdvanceOrigin{origin, requestId, commandOrdinal, 1};
        return reply;
    };
    // The host admitted advance #20 / command 9 in this run and segment; a synthetic reply has to
    // name it exactly before anything is delivered.
    const pb::GameplayAdvanceRequest admitted{execution, 20, 9, {}};
    player::HostSettlementTestAccess::expectAdvance(**host, admitted);

    SECTION("a wrong RunKey Completed score is reclaimed without event or score") {
        auto foreignKey = key;
        ++foreignKey.runEpoch;
        auto foreignExecution = execution;
        ++foreignExecution.runEpoch;
        player::HostSettlementTestAccess::consume(**host,
                                                  completedReply(foreignKey, foreignExecution));
        CHECK(delivered.size() == 3);
        CHECK(finished == 0);
        // The rejected reply did not occupy the one-shot completed-run latch: the identity-matching
        // reply below still reaches both rails exactly once.
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution));
        CHECK(delivered.size() == 3 + buffered.size());
        CHECK(finished == 1);
        REQUIRE(finishedRun.has_value());
        CHECK(*finishedRun == key);
        // A repeated reply cannot reopen the closed rails.
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution));
        CHECK(finished == 1);
    }
    SECTION("a wrong sealed segment or advance request delivers nothing") {
        auto wrongSegment = execution;
        ++wrongSegment.clockSegment;
        player::HostSettlementTestAccess::consume(**host, completedReply(key, wrongSegment));
        CHECK(delivered.size() == 3);
        CHECK(finished == 0);
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution, 21, 9));
        CHECK(delivered.size() == 3);
        CHECK(finished == 0);
        player::HostSettlementTestAccess::consume(**host, completedReply(key, execution, 20, 10));
        CHECK(delivered.size() == 3);
        CHECK(finished == 0);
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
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
    // Every sealed fact reached the port (the throw is caught per event) and the controller kept
    // ownership of the P slot instead of treating the observer as a host fault.
    CHECK(callbackAttempts == 3);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK_FALSE((*host)->failedUnrecovered());
    CHECK(finished == 0);
    REQUIRE((*host)->close());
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
    std::atomic<bool> gateEnabled{false};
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
        if (!gateEnabled.load(std::memory_order_acquire))
            return;
        if (!std::holds_alternative<std::shared_ptr<playback::detail::GameplaySettlementCommand>>(
                command))
            return;
        std::unique_lock lock(gateMutex);
        gateEntered = true;
        gateSignal.notify_all();
        gateSignal.wait(lock, [&] { return gateOpen; });
    };
    std::vector<DeliveredSettlement> delivered;
    unsigned finished = 0;
    std::optional<pb::GameplayRunKey> finishedRun;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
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
    auto source = ok(pb::PlaybackSource::fromGameplayPacked(
        "host.events-recovery", "gameplay/realtime", fixture.realtimeBytes, fixture.configuration,
        fixture.descriptors, fixture.provider, pb::GameplayPrepareIntent::Presentation));
    REQUIRE((*host)->load(std::move(source)));
    const auto context = (*host)->context();
    const auto key = pb::GameplayRunKey{context.sessionScope, context.runEpoch};

    auto clock = fixture.clock();
    clock.segment = context.clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    REQUIRE((*host)->advance(clock));
    auto press = input();
    press.observationTick = {4000000};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));

    // The capture envelope that would seal the waiting advance is dispatched only after the host
    // timed out and retained the job id; its terminal is the only place its prefix exists.
    gateEnabled.store(true, std::memory_order_release);
    auto sealedClock = clock;
    sealedClock.publicationSequence = clock.publicationSequence + 1;
    sealedClock.sampleMonotonicUs = nowUs();
    sealedClock.validUntilMonotonicUs = sealedClock.sampleMonotonicUs + 1000000;
    sealedClock.source = pb::ClockFramePosition{5000000, 1000000};
    sealedClock.presented = sealedClock.source;
    const auto timedOut = (*host)->advance(sealedClock);
    REQUIRE_FALSE(timedOut);
    CHECK(timedOut.error().code() == "host.rpa.control_pending");
    CHECK(delivered.empty());
    {
        std::unique_lock lock(gateMutex);
        CHECK(gateEntered);
        gateOpen = true;
    }
    gateSignal.notify_all();
    gateEnabled.store(false, std::memory_order_release);

    // A later advance first drains the retained terminal: the sealed prefix is delivered from that
    // recovered reply, then the ordinary job continues.
    auto recovered = false;
    for (auto attempt = 0; attempt != 40; ++attempt) {
        sealedClock.publicationSequence = sealedClock.publicationSequence + 1;
        sealedClock.sampleMonotonicUs = nowUs();
        sealedClock.validUntilMonotonicUs = sealedClock.sampleMonotonicUs + 1000000;
        sealedClock.source =
            pb::ClockFramePosition{static_cast<std::int64_t>(6000000 + attempt * 1000000), 1000000};
        sealedClock.presented = sealedClock.source;
        auto retried = (*host)->advance(sealedClock);
        if (retried) {
            recovered = true;
            break;
        }
        CHECK(retried.error().code() == "host.rpa.control_pending");
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    CHECK(recovered);
    REQUIRE(delivered.size() == 3);
    // The repaired terminal carries the sealed prefix and the one completed score; the drain hands
    // both over before the ordinary advance continues.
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
