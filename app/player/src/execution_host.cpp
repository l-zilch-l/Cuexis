#include "execution_host.hpp"

#include "execution_host_units_internal.hpp"
#include <cuexis/playback/replay_identity.hpp>

#include <algorithm>
#include <cuexis_internal/execution_diagnostics.hpp>
#include <cuexis_internal/presentation_metrics.hpp>
#include <limits>
#include <thread>

namespace cuexis::player {

using namespace playback;
using namespace playback::detail;

#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
namespace rpa = cuexis::internal::execution_diagnostics::rpa;
#endif

ExecutionHost::ExecutionHost(presentation_renderer::IPresentationRenderer& renderer,
                             ExecutionHostOptions options, ExecutionHostPorts ports,
                             std::unique_ptr<SessionWorker> session)
    : renderer_(renderer), options_(std::move(options)), ports_(std::move(ports)),
      session_(std::move(session)) {
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    rpaSeek_.timerCostNs = rpa::calibrateTimer();
#endif
}
auto ExecutionHost::create(presentation_renderer::IPresentationRenderer& renderer,
                           ExecutionHostOptions options, ExecutionHostPorts ports)
    -> core::Result<std::unique_ptr<ExecutionHost>> try {
    if (!options.session.testOnly || !options.audio.testOnly ||
        (!options.deviceWaitUnbounded && options.replyDeadline.count() < 1) ||
        options.hostCapacity < 2 || options.captureCapacity <= options.captureReserve ||
        !options.captureReserve || options.captureCapacity < 3 || !options.viewport.width ||
        !options.viewport.height)
        return core::unexpected(error("profile_incomplete"));
    auto worker = SessionWorker::create(options.session);
    if (!worker)
        return core::unexpected(worker.error());
    return std::unique_ptr<ExecutionHost>{
        new ExecutionHost{renderer, std::move(options), std::move(ports), std::move(*worker)}};
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}
ExecutionHost::~ExecutionHost() {
    if (!closed_ && owner_.isCurrent()) {
        auto result = close();
        if (!result)
            suspended_ = true;
    }
    // Workers never wait for main-thread calls. Applications explicitly close while pumping first.
    // Emergency destruction still retires GPU ownership on main before joining local-only owners.
    if (rendererOwner_) {
        auto retired = renderer_.rebuild();
        if (!retired)
            suspended_ = true;
        rendererOwner_.reset();
    }
    if (audio_)
        audio_->requestShutdown();
    if (session_)
        session_->requestShutdown();
}
void ExecutionHost::checkOwner() const {
    if (!owner_.isCurrent())
        throw Failure{error("owner_mismatch")};
    if (closed_)
        throw Failure{error("owner_closed")};
}
ExecutionHostLifetime::~ExecutionHostLifetime() {
    // Match the realtime owner's retry bound. A persistent close fault must still reach the
    // host's emergency retirement while callback captures are alive.
    constexpr unsigned maxAttempts = 64;
    for (unsigned attempt = 0;
         host_ && host_->state() != HostState::closed && attempt < maxAttempts; ++attempt) {
        const auto result = host_->close();
        if (result || host_->state() == HostState::closed)
            break;
        host_->waitFor(std::chrono::milliseconds{1});
    }
    host_.reset();
}
void ExecutionHost::pump(std::chrono::steady_clock::time_point deadline) {
    if (pumpCount_ == UINT64_MAX)
        throw Failure{error("capacity_exceeded")};
    ++pumpCount_;
    if (ports_.pumpMain)
        take(ports_.pumpMain());
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    if (closePhase_ != ExecutionClosePhase::idle && !rpaClose_.closedFlag) {
        ++rpaClose_.pumpSamples;
        const auto observedState =
            host_ ? static_cast<std::uint8_t>(host_->state()) : std::uint8_t{};
        if (observedState == static_cast<std::uint8_t>(HostState::closing))
            ++rpaClose_.pumpClosing;
        else if (observedState == static_cast<std::uint8_t>(HostState::closed))
            ++rpaClose_.pumpClosed;
    }
#endif
    auto duration = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::milliseconds{1});
    if (deadline != std::chrono::steady_clock::time_point::max()) {
        const auto now = closeNow();
        if (now >= deadline)
            return;
        duration = std::min(deadline - now, duration);
    }
    if (sessionJob_)
        session_->waitForReply(*sessionJob_, duration);
    else if (audioJob_)
        audio_->waitForReply(*audioJob_, duration);
}
auto ExecutionHost::sessionCommand(SessionCommand command, bool control) -> SessionReply {
    if (sessionJob_)
        throw Failure{error("control_pending")};
    sessionJob_ = take(session_->post(std::move(command), control));
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    settlementJobPending_ = false;
#endif
    sessionDeadline_ = replyDeadline();
    return awaitSession();
}
auto ExecutionHost::replyDeadline() const -> std::chrono::steady_clock::time_point {
    if (options_.deviceWaitUnbounded)
        return std::chrono::steady_clock::time_point::max();
    return closeNow() + options_.replyDeadline;
}
auto ExecutionHost::closeNow() const -> std::chrono::steady_clock::time_point {
    if (closePhase_ != ExecutionClosePhase::idle && ports_.closeNow)
        return ports_.closeNow();
    if (ports_.now)
        return ports_.now();
    return std::chrono::steady_clock::now();
}
void ExecutionHost::closeBoundary(ExecutionClosePhase phase) {
    if (ports_.beforeClosePhase)
        take(ports_.beforeClosePhase(phase));
}
auto ExecutionHost::awaitSession() -> SessionReply {
    internal::execution_diagnostics::Trace diagnostic{"awaitSession", 0, 0,
                                                      sessionJob_.value_or(0)};
    if (!sessionJob_)
        throw Failure{error("control_pending")};
    const auto deadline = closePhase_ == ExecutionClosePhase::idle
                              ? sessionDeadline_
                              : std::min(sessionDeadline_, closeDeadline_);
    for (;;) {
        auto result = take(session_->poll(*sessionJob_));
        if (result) {
            if (closePhase_ == ExecutionClosePhase::awaitAcceptance)
                closeBoundary(ExecutionClosePhase::acceptReplyReady);
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            // The sealed Pause/Resume/Stop prefix belongs to the reply being taken. Deliver it
            // before the terminal ACK: a later cleanup/ACK failure cannot retract an already sealed
            // event.
            if (*result && consumedSessionSettlementJob_ != sessionJob_) {
                consumedSessionSettlementJob_ = sessionJob_;
                consumeSessionReply(**result);
            }
#endif
            take(session_->acknowledge(*sessionJob_));
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            settlementJobPending_ = false;
#endif
            sessionJob_.reset();
            if (!*result)
                pendingControlAccept_ = false;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            if (testFailDrainReplyAfterAck_) {
                testFailDrainReplyAfterAck_ = false;
                throw Failure{core::Error{"host.rpa.control_pending",
                                          "Injected drain reply failure after ACK"}};
            }
#endif
            return take(std::move(*result));
        }
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
        const auto waitStarted = rpa::nowUs();
#endif
        if (closeNow() >= deadline) {
            pump(deadline);
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
            rpa::seekWait(rpa::seekPhaseSink,
                          rpa::seekWaitReply | rpa::seekWaitDeadline |
                              (session_->exited() ? rpa::seekWaitExited : 0),
                          rpa::nowUs() - waitStarted);
#endif
            diagnostic.emit("deadline");
            diagnostic.emit(session_->exited() ? "worker-exited" : "worker-running");
            throw Failure{error("control_pending")};
        }
        pump(deadline);
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
        rpa::seekWait(rpa::seekPhaseSink, rpa::seekWaitReply | rpa::seekWaitPump,
                      rpa::nowUs() - waitStarted);
#endif
        // A Player that chose no device-wait deadline must still not hang on a worker that exited
        // without ever answering. Every bounded wait already fails on its own deadline above.
        if (closePhase_ == ExecutionClosePhase::idle && options_.deviceWaitUnbounded &&
            session_->exited()) {
            diagnostic.emit("worker-exited");
            throw Failure{error("control_pending")};
        }
    }
}
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto ExecutionHost::takeSettlementBuffer() -> playback::GameplaySettlementBuffer {
    if (recoveredSettlementBuffer_) {
        auto buffer = std::move(*recoveredSettlementBuffer_);
        recoveredSettlementBuffer_.reset();
        return buffer;
    }
    if (!settlementBuffer_)
        throw Failure{error("capacity_exceeded")};
    auto buffer = std::move(*settlementBuffer_);
    settlementBuffer_.reset();
    return buffer;
}
bool ExecutionHost::tryReturnSettlementBuffer(
    std::shared_ptr<playback::GameplaySettlementBuffer> buffer) noexcept {
    if (!buffer || settlementBuffer_)
        return false;
    try {
        settlementBuffer_.emplace(std::move(*buffer));
        return true;
    } catch (...) {
        return false;
    }
}
void ExecutionHost::restoreSettlementBuffer(playback::GameplaySettlementBuffer&& buffer) noexcept {
    if (!settlementBuffer_) {
        try {
            settlementBuffer_.emplace(std::move(buffer));
            return;
        } catch (...) {
        }
    }
    if (!recoveredSettlementBuffer_) {
        try {
            recoveredSettlementBuffer_.emplace(std::move(buffer));
        } catch (...) {
        }
    }
}
void ExecutionHost::returnSettlementBuffer(
    std::shared_ptr<playback::GameplaySettlementBuffer> buffer) {
    if (!buffer)
        throw Failure{error("capacity_exceeded")};
    if (settlementBuffer_)
        throw Failure{error("capacity_exceeded")};
    settlementBuffer_.emplace(std::move(*buffer));
}
void ExecutionHost::recoverSettlementJob() noexcept {
    if (!sessionJob_)
        return;
    const auto id = *sessionJob_;
    try {
        auto taken = session_->takeSettlement(id);
        if (taken && *taken) {
            auto reply =
                std::make_shared<playback::detail::SessionSettlementReply>(std::move(**taken));
            // A timed-out settlement can become terminal later; that reply is the only place its
            // sealed prefix and score exist. Deliver them before the retried ACK.
            consumeSettlementReply(*reply);
            if (reply->buffer && !tryReturnSettlementBuffer(reply->buffer) &&
                !recoveredSettlementBuffer_) {
                try {
                    recoveredSettlementBuffer_.emplace(std::move(*reply->buffer));
                } catch (...) {
                }
            }
            if (reply->error)
                recoveredSettlementError_ = *reply->error;
            try {
                if (!session_->acknowledge(id))
                    settlementAckRetryId_ = id;
            } catch (...) {
                settlementAckRetryId_ = id;
            }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            settlementJobPending_ = false;
#endif
            sessionJob_.reset();
            return;
        }
        // A non-terminal (or still unavailable) reply owns the buffer in the worker. Keep the id so
        // a later drain can take it; never ACK/drop it while the job can still become terminal.
        settlementRecoveryId_ = id;
    } catch (...) {
        settlementRecoveryId_ = id;
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    settlementJobPending_ = false;
#endif
    sessionJob_.reset();
}
void ExecutionHost::drainSettlementRecovery() noexcept {
    if (settlementAckRetryId_) {
        auto acknowledged = false;
        try {
            acknowledged = static_cast<bool>(session_->acknowledge(*settlementAckRetryId_));
        } catch (...) {
        }
        if (acknowledged) {
            settlementAckRetryId_.reset();
            settlementRecoveryAttempts_ = 0;
        } else if (++settlementRecoveryAttempts_ > 64) {
            // ACK retries share the same bound as terminal-reply retries; an id that can never be
            // acknowledged is dropped only after the explicit limit is reached.
            settlementAckRetryId_.reset();
            settlementRecoveryExhausted_ = true;
            return;
        }
    }
    if (!settlementRecoveryId_ || settlementRecoveryExhausted_)
        return;
    // A worker that never reaches a terminal reply must not keep the host in an unbounded retry
    // loop: after this bound the host drops the retained id and rejects settlement work.
    if (++settlementRecoveryAttempts_ > 64) {
        settlementRecoveryId_.reset();
        settlementRecoveryExhausted_ = true;
        return;
    }
    try {
        auto taken = session_->takeSettlement(*settlementRecoveryId_);
        if (!taken || !*taken)
            return;
        auto reply = std::make_shared<playback::detail::SessionSettlementReply>(std::move(**taken));
        consumeSettlementReply(*reply);
        if (reply->buffer) {
            if (!tryReturnSettlementBuffer(reply->buffer) && !recoveredSettlementBuffer_)
                recoveredSettlementBuffer_.emplace(std::move(*reply->buffer));
        }
        if (reply->error)
            recoveredSettlementError_ = *reply->error;
        const auto id = *settlementRecoveryId_;
        settlementRecoveryId_.reset();
        settlementRecoveryAttempts_ = 0;
        try {
            if (!session_->acknowledge(id))
                settlementAckRetryId_ = id;
        } catch (...) {
            settlementAckRetryId_ = id;
        }
    } catch (...) {
    }
}
auto ExecutionHost::settlementCommand(playback::detail::GameplaySettlementCommand& command)
    -> std::shared_ptr<playback::detail::SessionSettlementReply> {
    drainSettlementRecovery();
    auto restoreOnThrow = [&] { restoreSettlementBuffer(std::move(command.buffer)); };
    if (recoveredSettlementError_) {
        const auto failure = *recoveredSettlementError_;
        recoveredSettlementError_.reset();
        restoreOnThrow();
        throw Failure{failure};
    }
    if (settlementRecoveryExhausted_) {
        restoreOnThrow();
        throw Failure{
            core::Error{"host.rpa.control_pending", "Settlement recovery limit exceeded"}};
    }
    if (settlementRecoveryId_ || settlementAckRetryId_) {
        restoreOnThrow();
        throw Failure{error("control_pending")};
    }
    if (sessionJob_) {
        restoreOnThrow();
        throw Failure{error("control_pending")};
    }
    // Record the exact advance this envelope may settle. An immediate advance must echo the posted
    // request; a capture delivery may only settle the advance that was already waiting. A capture
    // with no waiting advance has nothing it may deliver, so the expectation stays empty and any
    // sealed prefix in its reply is reclaimed as foreign. The value is captured before the post
    // moves the command into the worker.
    const auto expectedSettlement = [&]() -> std::optional<playback::GameplayAdvanceRequest> {
        if (const auto* advance =
                std::get_if<playback::detail::SessionCoherentAdvance>(&command.operation))
            return playback::GameplayAdvanceRequest{
                advance->context, advance->requestId, advance->commandOrdinal, {}};
        if (waitingAdvance_ && waitingRequest_)
            return *waitingRequest_;
        return std::nullopt;
    }();
    auto posted = session_->postSettlement(command);
    if (!posted) {
        settlementBuffer_.emplace(std::move(command.buffer));
        throw Failure{posted.error()};
    }
    sessionJob_ = *posted;
    expectedSettlementRequest_ = expectedSettlement;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    settlementJobPending_ = true;
#endif
    sessionDeadline_ = replyDeadline();
    try {
        return awaitSettlement();
    } catch (...) {
        recoverSettlementJob();
        throw;
    }
}
auto ExecutionHost::awaitSettlement() -> std::shared_ptr<playback::detail::SessionSettlementReply> {
    if (!sessionJob_)
        throw Failure{error("control_pending")};
    const auto deadline = closePhase_ == ExecutionClosePhase::idle
                              ? sessionDeadline_
                              : std::min(sessionDeadline_, closeDeadline_);
    for (;;) {
        auto projected = session_->pollProjected(*sessionJob_);
        if (!projected) {
            const auto failure = projected.error();
            recoverSettlementJob();
            throw Failure{failure};
        }
        if (projected->terminal) {
            auto published = session_->poll(*sessionJob_);
            if (!published) {
                const auto failure = published.error();
                recoverSettlementJob();
                throw Failure{failure};
            }
            if (*published) {
                if (!**published) {
                    const auto failure = (**published).error();
                    recoverSettlementJob();
                    throw Failure{failure};
                }
                auto taken = session_->takeSettlement(*sessionJob_);
                if (!taken) {
                    const auto failure = taken.error();
                    recoverSettlementJob();
                    throw Failure{failure};
                }
                if (!*taken) {
                    recoverSettlementJob();
                    throw Failure{error("capacity_exceeded")};
                }
                auto reply =
                    std::make_shared<playback::detail::SessionSettlementReply>(std::move(**taken));
                // The first-read payload is ours now. Deliver its sealed prefix and the one
                // completed score before the ACK: the values are taken by value and stay valid
                // even if the terminal ACK below fails and the reply has to be recovered.
                consumeSettlementReply(*reply);
                auto acknowledged = session_->acknowledge(*sessionJob_);
                if (!acknowledged) {
                    settlementAckRetryId_ = *sessionJob_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                    settlementJobPending_ = false;
#endif
                    sessionJob_.reset();
                    if (reply->buffer && !tryReturnSettlementBuffer(reply->buffer) &&
                        !recoveredSettlementBuffer_) {
                        recoveredSettlementBuffer_.emplace(std::move(*reply->buffer));
                    }
                    throw Failure{acknowledged.error()};
                }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                settlementJobPending_ = false;
#endif
                sessionJob_.reset();
                return reply;
            }
        }
        if (closeNow() >= deadline) {
            pump(deadline);
            recoverSettlementJob();
            throw Failure{error("control_pending")};
        }
        pump(deadline);
        if (closePhase_ == ExecutionClosePhase::idle && options_.deviceWaitUnbounded &&
            session_->exited()) {
            recoverSettlementJob();
            throw Failure{error("control_pending")};
        }
    }
}
auto ExecutionHost::settlementRunIsActive(playback::GameplayRunKey run) const noexcept -> bool {
    return run.sessionScope == context_.sessionScope && run.runEpoch == context_.runEpoch;
}
auto ExecutionHost::settlementStepMatchesControl(const playback::StepRequest& request,
                                                 playback::ControlKind kind) const noexcept
    -> bool {
    // The reply must answer the control transaction that is still pending on this call: the same
    // operation, the same software commit step and the exact target the owner prepared. The Resume
    // alternative is additionally checked by its run identity in the delivery helper; comparing the
    // receipt against the pending control proves the old context/target rather than only the
    // post-switch segment.
    return control_.kind == kind && request.key.sessionScope == context_.sessionScope &&
           request.key.operationId == control_.operationId &&
           request.key.participant == playback::Participant::software &&
           request.key.phase == playback::StepPhase::softwareCommit &&
           request.target == control_.target;
}
auto ExecutionHost::settlementReplyIsDeliverable(
    const playback::detail::SessionSettlementReply& reply) const noexcept -> bool {
    if (!reply.outcome || !settlementRunIsActive(reply.outcome->run))
        return false;
    const auto* origin = std::get_if<playback::detail::RealtimeAdvanceOrigin>(&reply.origin);
    if (origin == nullptr || !expectedSettlementRequest_)
        return false;
    const auto& expected = *expectedSettlementRequest_;
    // The sealed segment comes from the origin context and must be the active one. The request id,
    // command ordinal and context must be exactly the advance this host admitted: a capture
    // reply that seals another request, an old segment or a Retry-era run cannot deliver here.
    return origin->context == playback::GameplayExecutionContext{expected.context.sessionScope,
                                                                 expected.context.clockSegment,
                                                                 expected.context.runEpoch} &&
           origin->context.sessionScope == context_.sessionScope &&
           origin->context.runEpoch == context_.runEpoch &&
           origin->context.clockSegment == context_.clockSegment &&
           origin->requestId == expected.requestId &&
           origin->commandOrdinal == expected.commandOrdinal;
}
auto ExecutionHost::stopSettlementIsDeliverable(
    const playback::detail::SessionStopResult& stopped) const noexcept -> bool {
    if (!stopped.outcome || !expectedStopCutoff_)
        return false;
    if (!settlementRunIsActive(stopped.proof.run) || stopped.proof.run != stopped.outcome->run)
        return false;
    // The proof already carries the worker-reported ingress upper bound; the host only verifies
    // that this reply answers the Stop it posted for the active run at the requested cutoff.
    return stopped.proof.cutoff.value == expectedStopCutoff_->value;
}
void ExecutionHost::deliverSettlementEvents(
    playback::GameplayRunKey run, const playback::GameplayAdvanceOutcome& outcome,
    const playback::GameplaySettlementBuffer& buffer) noexcept {
    if (!ports_.onSettlement || !settlementRunIsActive(run))
        return;
    const auto& dictionary = buffer.dictionary();
    for (std::size_t index = 0; index < outcome.written; ++index) {
        const auto event = buffer.at(index);
        if (!event)
            continue;
        try {
            ports_.onSettlement(run, *event, dictionary);
        } catch (...) {
            // A receiver that throws violates the port contract. The sealed prefix and the host
            // state stay authoritative, so the remaining events are still consumed and reclaimed.
        }
    }
}
void ExecutionHost::consumeSettlementReply(
    const playback::detail::SessionSettlementReply& reply) noexcept {
    if (!reply.buffer || !reply.outcome)
        return;
    // The whole reply passes one identity gate before any value reaches the active run: wrong run,
    // segment or advance request only reclaims the slot/buffer (render-player-writer.md:333,
    // runtime-timing.md:315/317). A rejected reply must also not occupy the one-shot completed-run
    // latch, so the gate runs before both the event rail and the score rail.
    if (!settlementReplyIsDeliverable(reply))
        return;
    deliverSettlementEvents(reply.outcome->run, *reply.outcome, *reply.buffer);
    retainSettlementRun(*reply.outcome);
}
void ExecutionHost::consumeSessionReply(const playback::detail::SessionReply& reply) noexcept {
    if (const auto* paused = std::get_if<playback::detail::SessionPauseResult>(&reply)) {
        if (paused->buffer && paused->settlement &&
            settlementStepMatchesControl(paused->receipt.request, playback::ControlKind::pause) &&
            paused->settlement->run == paused->settlement->outcome.run &&
            settlementRunIsActive(paused->settlement->run)) {
            deliverSettlementEvents(paused->settlement->run, paused->settlement->outcome,
                                    *paused->buffer);
            retainSettlementRun(paused->settlement->outcome);
        }
        return;
    }
    if (const auto* resumed = std::get_if<playback::detail::SessionResumeResult>(&reply)) {
        if (resumed->buffer && resumed->settlement &&
            settlementStepMatchesControl(resumed->receipt.request, playback::ControlKind::resume) &&
            resumed->settlement->run == resumed->settlement->outcome.run &&
            settlementRunIsActive(resumed->settlement->run))
            deliverSettlementEvents(resumed->settlement->run, resumed->settlement->outcome,
                                    *resumed->buffer);
        return;
    }
    if (const auto* stopped = std::get_if<playback::detail::SessionStopResult>(&reply)) {
        if (stopped->buffer && stopped->outcome && stopSettlementIsDeliverable(*stopped))
            deliverSettlementEvents(stopped->outcome->run, *stopped->outcome, *stopped->buffer);
    }
}
void ExecutionHost::retainSettlementRun(const playback::GameplayAdvanceOutcome& outcome) noexcept {
    if (!settlementRunIsActive(outcome.run) || naturalSettled() || resultDelivered_ ||
        outcome.status != playback::GameplayAdvanceStatus::Completed)
        return;
    // A missing payload is itself authoritative. Never fill it from a later terminal.
    natural_ = NaturalSettlement{outcome.run, outcome.score};
}
void ExecutionHost::deliverNatural() {
    if (!naturalSettled() || !ports_.onRunFinished || resultDelivered_)
        throw Failure{error("control_pending")};
    if (!natural_->score)
        throw Failure{core::Error{"player.session.result_unavailable",
                                  "Completed run is missing its normalized score"}
                          .withContext("reason", "missing_score")
                          .withContext("sessionScope", std::to_string(context_.sessionScope))
                          .withContext("runEpoch", std::to_string(context_.runEpoch))};
    auto& rail = resultRail();
    resultDelivered_ = true;
    if (!rail.deliver({natural_->run, *natural_->score})) {
        resultDelivered_ = false;
        throw Failure{error("control_pending")};
    }
}
auto ExecutionHost::resultRail() -> playback::detail::CompletedRunRail& {
    if (!runRail_) {
        runRail_.emplace([this](playback::detail::CompletedRun&& run) {
            completedRun_ = run;
            ports_.onRunFinished(std::move(run));
        });
    }
    return *runRail_;
}
#endif
void ExecutionHost::postAudio(AudioWorkerCommand command) {
    if (!audio_ || audioJob_)
        throw Failure{error("control_pending")};
    audioJob_ = take(audio_->post(std::move(command), true));
    audioDeadline_ = replyDeadline();
}
void ExecutionHost::acknowledgeAudio() {
    const auto id = *audioJob_;
    take(audio_->acknowledge(id));
    audioJob_.reset();
#if !defined(NDEBUG)
    if (ports_.audioAcknowledgedForTest)
        ports_.audioAcknowledgedForTest(id);
#endif
}
auto ExecutionHost::pollAudio() -> std::optional<AudioWorkerReply> {
    auto result = take(audio_->poll(*audioJob_));
    if (!result)
        return std::nullopt;
    acknowledgeAudio();
    return take(std::move(*result));
}
auto ExecutionHost::audio(AudioWorkerCommand command) -> AudioWorkerReply {
    postAudio(std::move(command));
    return awaitAudio();
}
auto ExecutionHost::awaitAudio() -> AudioWorkerReply {
    const auto deadline = closePhase_ == ExecutionClosePhase::idle
                              ? audioDeadline_
                              : std::min(audioDeadline_, closeDeadline_);
    for (;;) {
        if (auto result = pollAudio())
            return std::move(*result);
        if (closeNow() >= deadline) {
            pump(deadline);
            throw Failure{error("control_pending")};
        }
        pump(deadline);
        if (closePhase_ == ExecutionClosePhase::idle && options_.deviceWaitUnbounded &&
            audio_->exited()) {
            throw Failure{error("control_pending")};
        }
    }
}
void ExecutionHost::waitFor(std::chrono::milliseconds duration) {
    checkOwner();
    if (sessionJob_)
        session_->waitForReply(*sessionJob_, duration);
    else if (audioJob_)
        audio_->waitForReply(*audioJob_, duration);
    else
        session_->waitFor(duration);
}
auto ExecutionHost::proof() -> ControlReceipt {
    return take(host_->query(control_.operationId));
}
auto ExecutionHost::step(Participant participant, StepPhase phase) const -> StepRequest {
    return {{control_.context.sessionScope, control_.operationId, participant, phase, 0},
            control_.target,
            {},
            {}};
}
void ExecutionHost::begin(ControlKind kind, StepTarget target, std::array<bool, 4> participants) {
    const auto inspection = value<SessionInspection>(session(SessionInspect{}));
    prepareControl(kind, std::move(target), participants, inspection.generation);
    postControl();
    confirmControl(value<std::uint64_t>(awaitSession()));
}
void ExecutionHost::prepareControl(ControlKind kind, StepTarget target,
                                   std::array<bool, 4> participants, std::uint64_t generation) {
    const bool rebuild =
        kind != ControlKind::pause && kind != ControlKind::resume && kind != ControlKind::close;
    if (rebuild && projectionScope_ == UINT64_MAX)
        throw Failure{error("capacity_exceeded")};
    pendingFrame_.reset();
    if (rebuild || kind == ControlKind::close)
        retainedPresentation_ = {};
    softwareGeneration_ = generation;
    if (operation_ == UINT64_MAX || command_ == UINT64_MAX ||
        context_.controlSequence == UINT64_MAX)
        throw Failure{error("capacity_exceeded")};
    auto next = context_;
    ++next.controlSequence;
    target.context = next;
    target.commandOrdinal = command_;
    target.participantGenerations[0] = context_.runEpoch;
    target.participantGenerations[1] = softwareGeneration_;
    target.participantGenerations[2] = audioGeneration_;
    target.participantGenerations[3] = renderer_.identity().generation;
    control_ = {next, operation_, command_, kind, std::move(target), participants};
    if (!take(host_->preflight(control_)))
        throw Failure{error("control_pending")};
}
void ExecutionHost::postControl() {
    if (sessionJob_)
        throw Failure{error("control_pending")};
    sessionJob_ = take(session_->post(SessionAcceptControl{control_}, true));
    sessionDeadline_ = replyDeadline();
    pendingControlAccept_ = true;
    ++operation_;
}
void ExecutionHost::confirmControl(std::uint64_t decision) {
    auto accepted = take(host_->accept(control_, decision));
    if (accepted.status != ControlStatus::preparing)
        throw Failure{error("control_pending")};
    context_ = control_.context;
    ++command_;
    pendingControlAccept_ = false;
    if (earlyCut_) {
        auto cut = std::move(*earlyCut_);
        earlyCut_.reset();
        observed(cut);
    }
}
void ExecutionHost::observed(const StepReceipt& receipt) {
    take(host_->observe(receipt));
    if (receipt.request.key.participant == Participant::software)
        softwareGeneration_ = receipt.effects.generation;
    if (receipt.request.key.participant == Participant::audio)
        audioGeneration_ = receipt.effects.generation;
    if (receipt.status != StepStatus::applied)
        throw Failure{receipt.cause.value_or(error("device_pending"))};
}
auto ExecutionHost::audioStep(AudioWorkerCommandKind kind, StepPhase phase) -> StepReceipt {
    if (!control_.participants[2])
        return {};
    AudioWorkerCommand command;
    command.kind = kind;
    command.step = step(Participant::audio, phase);
    auto result = closePhase_ != ExecutionClosePhase::idle && audioJob_ ? awaitAudio()
                                                                        : audio(std::move(command));
    if (!result.step)
        throw Failure{error("message_conflict")};
    observed(*result.step);
    return *result.step;
}
void ExecutionHost::softwarePrepared() {
    observed(value<StepReceipt>(
        session(SessionSoftwarePrepare{step(Participant::software, StepPhase::prepare)})));
}
void ExecutionHost::finish() {
    take(host_->markSoftwareApplied());
    take(host_->finish());
    auto completed = proof();
    if (!completed.finalizedContext)
        throw Failure{error("message_conflict")};
    context_ = *completed.finalizedContext;
    const bool rebuild =
        control_.kind != ControlKind::pause && control_.kind != ControlKind::resume;
    static_cast<void>(session(SessionConfirmControl{completed, projectionScope_ + rebuild}));
    if (rebuild) {
        ++projectionScope_;
        invalidateRetained();
    }
    if (control_.kind != ControlKind::pause)
        frozenRedrawFromRequest_.reset();
}
void ExecutionHost::registerRenderer() {
    if (consumer_)
        return;
    auto layout = value<FrameDeliveryLayout>(session(SessionDeliveryLayout{}));
    if (layout.bytes > SIZE_MAX / 2 || registrationOperation_ == UINT64_MAX)
        throw Failure{error("capacity_exceeded")};
    ConsumerProfile profile{ConsumerMode::realtimeLatest,
                            true,
                            2,
                            layout.bytes * 2,
                            layout.bytes,
                            renderer_.identity().instance,
                            context_.rendererGeneration};
    consumer_ = value<ConsumerRegistration>(
        session(SessionRegisterConsumer{registrationOperation_++, context_, profile}));
    auto receipt =
        take(rendererGate_.activate(*consumer_, context_, renderer_.identity().instance));
    static_cast<void>(session(SessionConfirmConsumer{receipt, false}));
}
void ExecutionHost::retireRenderer() {
    if (!consumer_)
        return;
    auto retiring =
        value<ConsumerRegistration>(session(SessionRevokeConsumer{consumer_->consumerId}));
    auto receipt = take(rendererGate_.revoke(retiring));
    pendingFrame_.reset();
    retainedPresentation_ = {};
    static_cast<void>(session(SessionConfirmConsumer{receipt, true}));
    consumer_.reset();
}
void ExecutionHost::invalidateRetained() {
    if (!consumer_ || !retainedPresentation_.frame())
        return;
    const auto serial = retainedPresentation_.serial();
    if (!rendererGate_.revokeRetained(consumer_->consumerId, serial))
        throw Failure{error("context_stale")};
    if (pendingFrame_ && pendingFrame_->retainedSerial == serial)
        pendingFrame_.reset();
    retainedPresentation_ = {};
    static_cast<void>(session(SessionRevokeRetained{consumer_->consumerId, serial}));
    deliveryStatus_ = DeliveryStatus::noRetainedFrame;
}
auto ExecutionHost::revokeRetained() -> core::Result<void> try {
    checkOwner();
    Busy operation{busy_};
    invalidateRetained();
    return {};
} catch (const Failure& failure) {
    return core::unexpected(failure.error);
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}
void ExecutionHost::failed() noexcept {
    failedUnrecovered_ = true;
    if (closePhase_ != ExecutionClosePhase::idle)
        return;
    suspended_ = true;
    if (host_) {
        auto result = host_->suspend(control_.operationId);
        // The coordinator's fixed fault/state is available even if this diagnostic cannot publish.
        if (!result)
            suspended_ = true;
    }
}

} // namespace cuexis::player
