#pragma once

#include <atomic>
#include <chrono>
#include <future>
#include <thread>

TEST_CASE("R3 Host Seek verifies origin state and target frame across cuts and hints",
          "[rpa][b5][seek-matrix]") {
    const auto records = GENERATE(33U, 129U);
    // Include partial targets inside the first long record, before any native anchor.
    const auto cutKind = GENERATE(0U, 1U, 2U, 3U, 4U);
    const bool externalSource = GENERATE(false, true);
    const auto hintKind = GENERATE(0U, 1U, 2U); // none, checkpoint, uncertified copy
    test_support::SessionTestContent fixture;
    const ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    test_support::rpa(fixture, mapping);
    const auto content = fixture.content();
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    const bool forceClosePending =
        records == 33U && cutKind == 1U && externalSource && hintKind == 2U;
    std::atomic<bool> closeAcceptEntered{};
    std::atomic<unsigned> closeAccepts{}, closeRetires{}, closeConfirms{};
    std::promise<void> closeAcceptPromise;
    auto closeAcceptReady = closeAcceptPromise.get_future().share();
    bool closeAcceptReleased{}, closeClockShifted{};
    std::int64_t closeLogicalUs{};
    auto settings = options();
    settings.seekIdentity = player::SeekIdentityPolicy::owningSource;
    settings.realtime =
        SessionRealtimeStart{{1000000, 10, 128, "", true}, mapping, {}, "r3.matrix"};
    if (forceClosePending) {
        settings.session.beforeDispatch = [&](std::uint64_t, const SessionCommand& command) {
            if (const auto* value = std::get_if<SessionAcceptControl>(&command);
                value && value->request.kind == ControlKind::close) {
                ++closeAccepts;
                closeAcceptEntered = true;
                closeAcceptReady.wait();
            }
            if (std::holds_alternative<SessionSoftwareRetire>(command))
                ++closeRetires;
            if (const auto* value = std::get_if<SessionConfirmControl>(&command);
                value && value->proof.request.kind == ControlKind::close)
                ++closeConfirms;
        };
    }
    auto wired = ports(pumps);
    if (forceClosePending) {
        wired.closeNow = [&] {
            return std::chrono::steady_clock::time_point{std::chrono::microseconds{closeLogicalUs}};
        };
        wired.beforeClosePhase = [&](player::ExecutionClosePhase phase) -> core::Result<void> {
            if (!closeClockShifted && phase == player::ExecutionClosePhase::awaitAcceptance) {
                const auto guard = std::chrono::steady_clock::now() + std::chrono::seconds{5};
                while (!closeAcceptEntered.load() && std::chrono::steady_clock::now() < guard)
                    std::this_thread::yield();
                REQUIRE(closeAcceptEntered.load());
                // Cross the fixed 1000 ms Close budget while the first Close accept is
                // blocked in dispatch. This uses the real owner closeNow path and avoids a
                // wall-clock sleep that can poll before the deadline.
                closeLogicalUs = 1000001;
                closeClockShifted = true;
            }
            return {};
        };
    }
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    struct CloseAcceptRelease {
        std::promise<void>& promise;
        bool& released;
        ~CloseAcceptRelease() {
            if (!released) {
                released = true;
                promise.set_value();
            }
        }
    } closeAcceptRelease{closeAcceptPromise, closeAcceptReleased};
    REQUIRE(host->load(test_support::presentation(), content));
    std::int64_t target = 1103;
    std::uint64_t sequence{};
    player::ExecutionHost::ClockSource clock =
        [&](const HostContext& context) -> core::Result<ClockObservation> {
        ClockObservation result{};
        result.monotonicDomain = "r3.matrix";
        result.segment = context.clockSegment;
        result.publicationSequence = ++sequence;
        result.sampleMonotonicUs = std::chrono::duration_cast<std::chrono::microseconds>(
                                       std::chrono::steady_clock::now().time_since_epoch())
                                       .count();
        result.validUntilMonotonicUs = result.sampleMonotonicUs + 1000000;
        result.presented = ClockFramePosition{target, 1000000};
        result.source = result.maximumPresented = result.presented;
        result.playback = ClockPlaybackState::Playing;
        result.quality = ClockQuality::Exact;
        return result;
    };
    for (unsigned i = 0; i < records; ++i) {
        target = 1103 + 2 * i;
        auto observation = clock(host->context());
        REQUIRE(observation);
        REQUIRE(host->advance(*observation));
    }
    auto original = host->archive();
    REQUIRE(original);
    auto encoded = original->toBytes();
    REQUIRE(encoded);
    auto decoded =
        GameplayReplay::fromBytes(*encoded, content, {encoded->size(), 10000, 10000000, true});
    REQUIRE(decoded);
    const auto archive = externalSource ? *decoded : *original;
    const std::int64_t horizon = cutKind == 1   ? target
                                 : cutKind == 3 ? 902
                                 : cutKind == 4 ? 5
                                                : 1103 + 2 * (records / 2) + (cutKind == 2);

    // A distinct external owner has no native checkpoint index: the oracle takes origin replay.
    const auto* basis = GameplayAccess::content(content);
    const auto* external = GameplayAccess::replay(*decoded);
    REQUIRE(basis);
    REQUIRE(external);
    auto reference = judgement::JudgementSession::create();
    REQUIRE(reference);
    REQUIRE(reference->configure(basis->configuration));
    REQUIRE(reference->prepare(basis->capsule.gameplay));
    const auto oracleCut = judgement::replayCutAt(external->archive, judgement::Tick{horizon});
    auto oracle = reference->forkForSeek(external->archive, judgement::Tick{horizon}, oracleCut);
    REQUIRE(oracle);
    auto expected = oracle->snapshot();
    REQUIRE(expected);
    auto expectedBytes = judgement::encodeSnapshot(*expected);
    REQUIRE(expectedBytes);
    std::vector<GameplayCheckpoint> checkpoints;
    std::uint64_t expectedRestoredRecords{};
    if (hintKind) {
        const auto* source = GameplayAccess::replay(archive);
        REQUIRE(source);
        auto checkpoint =
            judgement::JudgementSession::checkpoint(source->archive, judgement::Tick{1103});
        REQUIRE(checkpoint);
        if (hintKind == 1 && !externalSource && checkpoint->horizon <= judgement::Tick{horizon} &&
            checkpoint->cut.completeRecords <= oracleCut.completeRecords)
            expectedRestoredRecords = checkpoint->cut.completeRecords;
        if (hintKind == 2) {
            // Rebuilding the public carrier deliberately omits its private certificate.
            checkpoint = judgement::ReplayCheckpoint{checkpoint->archive, checkpoint->cut,
                                                     checkpoint->horizon, checkpoint->state};
        }
        checkpoints.push_back(GameplayAccess::checkpoint(std::move(*checkpoint)));
    }
    REQUIRE(host->pause(clock));
    target = horizon;
    const auto requestStart = std::chrono::steady_clock::now();
    auto cut = host->replayCut(archive, {horizon});
    REQUIRE(cut);
    CHECK(cut->partialHorizon.has_value() == (cutKind >= 2));
    auto sought = host->seek(archive, *cut, {horizon}, clock, checkpoints);
    INFO((sought
              ? ""
              : std::string{sought.error().code()} + ": " + std::string{sought.error().message()}));
    REQUIRE(sought);
    const auto ready = std::chrono::steady_clock::now();
    CHECK(host->state() == HostState::running);
    auto frame = host->sample(
        horizon, {static_cast<double>(horizon) / 1000.0, 0, host->context().clockSegment}, false);
    REQUIRE(frame);
    CHECK(frame->presentationTick == std::optional<std::int64_t>{horizon});
    CHECK(frame->context == host->context());
    auto receipt = host->present(*frame);
    REQUIRE(receipt);
    const auto presented = std::chrono::steady_clock::now();
    CHECK(receipt->status == PresentStatus::succeeded);
    CHECK(receipt->context == frame->context);
    CHECK(receipt->frameId == frame->frameId);
    CHECK(receipt->projectionScope == frame->projectionScope);
    auto actual = host->snapshotGameplay();
    REQUIRE(actual);
    auto actualBytes = actual->toBytes();
    REQUIRE(actualBytes);
    CHECK(*actualBytes == *expectedBytes);
    std::cout
        << "{\"event\":\"r3.seek.matrix\",\"records\":" << records << ",\"cut_kind\":" << cutKind
        << ",\"external\":" << externalSource << ",\"hint_kind\":" << hintKind
        << ",\"request_to_ready_us\":"
        << std::chrono::duration_cast<std::chrono::microseconds>(ready - requestStart).count()
        << ",\"request_to_present_us\":"
        << std::chrono::duration_cast<std::chrono::microseconds>(presented - requestStart).count()
        << ",\"renderer\":\"cpu-test\",\"formal\":false}\n";
    const auto beforeClose = host->context();
    CAPTURE(records, cutKind, externalSource, hintKind);
    const auto closeStarted = std::chrono::steady_clock::now();
    auto closed = host->close();
    const auto closeUs = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - closeStarted)
                             .count();
    INFO("close_us=" << closeUs << " close_phase=" << static_cast<int>(host->closePhase())
                     << " close_budget_exceeded=" << host->closeBudgetExceeded()
                     << " host_state=" << static_cast<int>(host->state()));
    INFO((host->closeFirstError() ? std::string{host->closeFirstError()->code()} + ": " +
                                        std::string{host->closeFirstError()->message()}
                                  : std::string{"none"}));
    INFO((closed
              ? ""
              : std::string{closed.error().code()} + ": " + std::string{closed.error().message()}));
    if (forceClosePending) {
        // The first Close is deliberately held in dispatch while logical time crosses the
        // fixed budget. This must return the real pending result, then the same Close
        // lifecycle must drain after the dispatcher is released.
        REQUIRE_FALSE(closed);
        REQUIRE(closed.error().code() == "host.rpa.control_pending");
        CHECK(host->state() == HostState::closing);
        CHECK(host->closePhase() == player::ExecutionClosePhase::awaitAcceptance);
        CHECK(host->closeBudgetExceeded());
        CHECK(closeClockShifted);
        closeAcceptReleased = true;
        closeAcceptPromise.set_value();
        unsigned closeRetries{};
        const auto closeGuard = std::chrono::steady_clock::now() + std::chrono::seconds{5};
        while (!closed && host->state() == HostState::closing &&
               std::chrono::steady_clock::now() < closeGuard) {
            host->waitFor(std::chrono::milliseconds{1});
            ++closeRetries;
            closed = host->close();
            if (!closed && host->state() != HostState::closed) {
                INFO("close_retry_code=" << closed.error().code()
                                         << " message=" << closed.error().message());
                REQUIRE(closed.error().code() == "host.rpa.control_pending");
            }
        }
        // The transition call can mark the host closed and still report the expired budget.
        // One terminal call proves the facade is reusable and the same lifecycle has converged.
        if (!closed && host->state() == HostState::closed)
            closed = host->close();
        INFO("close_retries=" << closeRetries);
        std::cout << "{\"event\":\"r3.seek.close_retry\",\"records\":" << records
                  << ",\"cut_kind\":" << cutKind << ",\"external\":" << externalSource
                  << ",\"hint_kind\":" << hintKind << ",\"retries\":" << closeRetries
                  << ",\"initial_close_us\":" << closeUs
                  << ",\"final_state\":" << static_cast<int>(host->state()) << "}\n";
        REQUIRE(closed);
        CHECK(host->state() == HostState::closed);
        CHECK(host->closeOwnersExited());
        CHECK(host->context().controlSequence == beforeClose.controlSequence + 1);
        CHECK(closeAccepts == 1);
        CHECK(closeRetires == 1);
        CHECK(closeConfirms == 1);
        REQUIRE(host->closeFirstError());
        CHECK(host->closeFirstError()->code() == "host.rpa.control_pending");
    } else {
        REQUIRE(closed);
        CHECK(host->state() == HostState::closed);
    }
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    if (hintKind || externalSource) {
        namespace rpa = cuexis::internal::execution_diagnostics::rpa;
        const auto& work =
            host->rpaSeekObservation().work[static_cast<std::size_t>(rpa::SeekPhase::s3Validation)];
        CHECK(work.actualRecords == cut->completeRecords - expectedRestoredRecords);
    }
#else
    static_cast<void>(expectedRestoredRecords);
#endif
}
