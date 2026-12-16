#include "execution_host.hpp"

#include "execution_host_units_internal.hpp"
#include "session_control_policy.hpp"
#include <cuexis/playback/replay_identity.hpp>

#include <algorithm>
#include <cuexis_internal/execution_diagnostics.hpp>
#include <cuexis_internal/presentation_metrics.hpp>
#include <limits>
#include <string>
#include <thread>

namespace cuexis::player {

using namespace playback;
using namespace playback::detail;

#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
namespace rpa = cuexis::internal::execution_diagnostics::rpa;
#endif

auto ExecutionHost::load(PlaybackSource source, std::optional<GameplayContent> gameplay,
                         bool startSilent) -> core::Result<void> try {
    // The realtime player owns startup cleanup even without audio. A standalone presentation
    // host keeps its suspended transaction for the caller's independent Close, unless an
    // opened audio worker needs immediate rollback. Preserve the original Load error.
    struct InitialLoadRollback final {
        ExecutionHost& host;
        bool armed{};
        ~InitialLoadRollback() noexcept {
            if (!armed)
                return;
            host.failed();
            try {
                auto closed = host.close();
                // Keep the rollback error observable through closeFirstError(); the catch below
                // still returns this Load's original failure and D-16 stays failed.
                if (!closed && !host.closeFirstError_)
                    host.closeFirstError_ = closed.error();
            } catch (...) {
            }
        }
    };
    InitialLoadRollback initialLoadRollback{*this};
    checkOwner();
    Busy operation{busy_};
    if (host_)
        throw Failure{error("control_pending")};
    natural_.reset();
    runRail_.reset();
    completedRun_.reset();
    resultDelivered_ = false;
    resumePolicy_ = options_.resumePolicy;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    settlementBuffer_.reset();
    settlementRecoveryId_.reset();
    settlementAckRetryId_.reset();
    recoveredSettlementBuffer_.reset();
    recoveredSettlementError_.reset();
    settlementRecoveryAttempts_ = 0;
    settlementRecoveryExhausted_ = false;
#endif
    SessionPrepareSource request;
    // This application supplies RuntimeFrame time, including its independent audio owner.
    request.mode = options_.sourceMode;
    request.source = std::move(source);
    request.gameplay = std::move(gameplay);
    request.presentation.enableDebugPass = options_.showFps;
    request.capabilities = renderer_.capabilities();
    request.rendererInstance = renderer_.identity().instance;
    request.rendererGeneration = renderer_.identity().generation;
    request.controlSequence = 1;
    candidate_ = value<PresentationCandidateInput>(session(std::move(request)));
    context_ = candidate_->context;
    context_.controlSequence = 0;
    frameTarget_ = playback::experimental::FrameTarget{
        options_.viewport,
        {0, 0, options_.viewport.width, options_.viewport.height},
        playback::experimental::FrameRotation::Deg0};
    if (options_.frameLayout && options_.frameLayout->valid())
        preparedFramings_ = value<std::vector<playback::experimental::FrameFraming>>(
            session(playback::detail::SessionPreparedFramings{}));
    softwareGeneration_ = candidate_->mutationGeneration;
    host_.emplace(take(HostCoordinator::create(context_, options_.hostCapacity, 0, resumePolicy_)));
    initialLoadRollback.armed = options_.realtime.has_value();
    rendererOwner_.emplace(take(RendererOwner<presentation_renderer::IPresentationRenderer>::create(
        context_.sessionScope, renderer_, options_.session.stepCapacity,
        options_.session.stepReserve)));
    const auto* track = candidate_->audio ? &candidate_->audio->encoded : nullptr;
#if !defined(NDEBUG)
    if (!track && options_.audio.testOnly && !ports_.testAudioTrack.empty())
        track = &ports_.testAudioTrack;
#endif
    if (track) {
        auto audioOptions = options_.audio;
        audioOptions.sessionScope = context_.sessionScope;
        audio_ = take(AudioWorker::start(audioOptions, ports_.audioDevice, ports_.decode));
        initialLoadRollback.armed = true;
        AudioWorkerCommand decode;
        decode.kind = AudioWorkerCommandKind::decode;
        decode.candidateId = candidate_->candidateId;
        decode.encoded = *track;
        clip_ = audio(std::move(decode)).clip;
        if (!clip_)
            throw Failure{error("device_failed")};
    }
    StepTarget target;
    target.candidateId = candidate_->candidateId;
    target.audioClip = clip_;
    target.audioPositionMs = 0;
    begin(ControlKind::load, std::move(target), {false, true, bool(audio_), true});
    softwarePrepared();
    gpuTouched_ = true;
    observed(take(
        options_.frameLayout && options_.frameLayout->valid()
            ? rendererOwner_->prepareLaidOut(step(Participant::renderer, StepPhase::prepare),
                                             *candidate_, preparedFramings_, *options_.frameLayout)
            : rendererOwner_->prepare(step(Participant::renderer, StepPhase::prepare),
                                      *candidate_)));
    audioStep(AudioWorkerCommandKind::prepare, StepPhase::prepare);
    observed(value<StepReceipt>(
        session(SessionSoftwareFence{step(Participant::software, StepPhase::fence), proof()})));
    observed(take(rendererOwner_->fence(step(Participant::renderer, StepPhase::fence))));
    audioStep(AudioWorkerCommandKind::fence, StepPhase::fence);
    observed(value<StepReceipt>(session(
        SessionSoftwareCommit{step(Participant::software, StepPhase::softwareCommit), proof()})));
    take(host_->markSoftwareApplied());
    observed(take(rendererOwner_->activate(step(Participant::renderer, StepPhase::activate))));
    audioStep(startSilent ? AudioWorkerCommandKind::activateSilent
                          : AudioWorkerCommandKind::activate,
              StepPhase::activate);
    finish();
    if (options_.realtime) {
        auto start = *options_.realtime;
        start.context = {context_.sessionScope, context_.clockSegment, context_.runEpoch};
        auto started = session(start);
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (auto* payload = std::get_if<playback::detail::SessionRealtimeStarted>(&started)) {
            if (!payload->buffer)
                throw Failure{error("capacity_exceeded")};
            presentationEndMs_ = payload->presentationEndMs;
            settlementBuffer_.emplace(std::move(*payload->buffer));
        }
#endif
        clock_.emplace(take(RealtimeClock::create(start.profile, start.mapping,
                                                  start.monotonicDomain, context_.clockSegment)));
        capture_.emplace(take(CaptureRouteOwner::create(
            start.context, options_.captureCapacity, options_.captureReserve, 2, resumePolicy_)));
    }
    registerRenderer();
    initialLoadRollback.armed = false;
    return {};
} catch (const Failure& failure) {
    failed();
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}
auto ExecutionHost::capture(GameplayInput input, bool clockValid) -> core::Result<void> try {
    checkOwner();
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (retrying_)
        return core::unexpected(error("control_pending"));
#endif
    // A Pause can seal the score before the outer end and still need key reconciliation.
    // Once the owner finishes, reject late input even outside the window input pump.
    if (!capture_ || suspended_ || resultDelivered_ || state() == HostState::closing)
        return core::unexpected(error("control_pending"));
    if (tail_ && input.observationTick.value > tail_->inputDeadline)
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "Tail input deadline passed"});
    if (tailPreparing_) {
        if (clockTransitionInputs_.size() >= options_.captureCapacity)
            throw Failure{error("capacity_exceeded")};
        clockTransitionInputs_.emplace_back(std::move(input), clockValid);
        return {};
    }
    if (!lastObservedTick_ || input.observationTick.value > *lastObservedTick_)
        lastObservedTick_ = input.observationTick.value;
    take(capture_->capture(std::move(input), clockValid));
    return {};
} catch (const Failure& failure) {
    if (owner_.isCurrent())
        failed();
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}
void ExecutionHost::flush(const ClockObservation& clock, bool normalPrefix) {
    if (!capture_)
        return;
    if (normalPrefix) {
        const auto ticks = take(inputTicks(clock));
        take(capture_->prefix({ticks.observationTick}));
        // Close must cite the prefix actually published, including elapsed time since Advance's
        // earlier sample. A fresh clock sample can move D1 beyond that earlier cached Tick.
        lastObservedTick_ = ticks.observationTick;
    }
    auto deliveries = take(capture_->pending());
    for (const auto& delivery : deliveries) {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (settlementBuffer_ && closePhase_ == ExecutionClosePhase::idle) {
            playback::detail::GameplaySettlementCommand command{
                takeSettlementBuffer(), playback::detail::SessionCaptureDelivery{delivery, clock}};
            auto settled = settlementCommand(command);
            returnSettlementBuffer(settled->buffer);
            if (settled->error) {
                const auto failure = *settled->error;
                try {
                    take(capture_->acknowledge(delivery.context, delivery.deliverySequence));
                } catch (...) {
                }
                throw Failure{failure};
            }
            // The sealed prefix and its completed score were consumed from the reply before its
            // terminal ACK; the capture delivery itself is acknowledged only after that handoff.
            if (const auto missing =
                    captureSettlementDecisionError(*settled, waitingAdvance_.has_value()))
                throw Failure{*missing};
            playback::detail::SessionReply reply =
                settled->advance ? playback::detail::SessionReply{*settled->advance}
                                 : playback::detail::SessionReply{std::monostate{}};
            consumeCaptureReply(std::move(reply));
            take(capture_->acknowledge(delivery.context, delivery.deliverySequence));
            continue;
        }
#endif
        auto reply = closePhase_ != ExecutionClosePhase::idle
                         ? closeSession(SessionCaptureDelivery{delivery, clock})
                         : session(SessionCaptureDelivery{delivery, clock}, false);
        // Consume the reply before acknowledging the capture delivery: a completed decision for
        // the waiting advance is retained for the next advance call, never dropped.
        consumeCaptureReply(std::move(reply));
        take(capture_->acknowledge(delivery.context, delivery.deliverySequence));
    }
}
auto ExecutionHost::captureSettlementDecisionError(
    const playback::detail::SessionSettlementReply& settled, bool hasWaitingAdvance) const
    -> std::optional<core::Error> {
    if (!hasWaitingAdvance || !settled.outcome || settled.outcome->run.sessionScope == 0 ||
        settled.advance)
        return std::nullopt;
    return core::Error{"host.rpa.control_pending", "Capture settlement missing decision"};
}
void ExecutionHost::consumeCaptureReply(SessionReply&& reply) {
    auto* decision = std::get_if<GameplayAdvanceDecision>(&reply);
    if (decision == nullptr)
        return;
    // Waiting means the admitted prefix is still below the requested horizon; the advance stays
    // waiting and the next capture delivery may settle it.
    if (!session_control::isCompletedDecision(decision->disposition))
        return;
    if (!waitingRequest_ ||
        !session_control::matchesWaitingAdvance(*decision, context_, *waitingRequest_)) {
        // A foreign or already-retired terminal cannot settle this run. Strict rejection belongs
        // to the settlement slice, which owns the owning reply and its refusal path.
        return;
    }
    if (!capturedSealedAdvance_)
        capturedSealedAdvance_ = std::move(*decision);
    waitingAdvance_.reset();
    waitingRequest_.reset();
}
auto ExecutionHost::inputTicks(const ClockObservation& observation) -> core::Result<ClockTicks> {
    if (!owner_.isCurrent() || !clock_)
        return core::unexpected(error("owner_mismatch"));
    if (tail_)
        return tailFrozen_ ? clock_->pausedTailTicks() : clock_->sampleTail(nowUs());
    if ((tailPreparing_ || naturalSettled()) &&
        observation.playback == ClockPlaybackState::EndOfStream)
        return clock_->observeEof(observation, nowUs());
    return observation.playback == ClockPlaybackState::Paused
               ? clock_->observePaused(observation, nowUs())
               : clock_->sample(observation, nowUs());
}
auto ExecutionHost::beginTail(const ClockObservation& eof, TailProfile profile)
    -> core::Result<TailClockTransition> try {
    checkOwner();
    Busy operation{busy_};
    if (tail_ || suspended_ || state() != HostState::running || !clock_ || !capture_ ||
        context_.clockSegment == UINT64_MAX)
        throw Failure{error("control_pending")};
    auto next = context_;
    ++next.clockSegment;
    const GameplayExecutionContext execution{next.sessionScope, next.clockSegment, next.runEpoch};
    if (!capture_->canSwitchClock(execution))
        throw Failure{error("control_pending")};
    clockTransitionInputs_.reserve(options_.captureCapacity);
    pendingTailProfile_ = profile;
    tailPreparing_ = true;
    auto transition =
        value<TailClockTransition>(session(SessionTailStart{eof, next.clockSegment, profile}));
    finishTail(transition, std::move(profile));
    return transition;
} catch (const Failure& failure) {
    failed();
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}

void ExecutionHost::finishTail(const TailClockTransition& transition, TailProfile profile) {
    auto next = context_;
    next.clockSegment = transition.tailSegment;
    take(capture_->switchClock({next.sessionScope, next.clockSegment, next.runEpoch}));
    take(host_->switchClock(next));
    context_ = std::move(next);
    pendingFrame_.reset();
    tail_ = transition;
    lastObservation_ = transition.eof;
    tailPreparing_ = false;
    for (const auto& queued : clockTransitionInputs_)
        take(capture_->capture(queued.first, queued.second));
    clockTransitionInputs_.clear();
    take(clock_->startTail(transition.eof, transition.transitionMonotonicUs, transition.tailSegment,
                           std::move(profile), transition.lastTimer, transition.closeThreshold));
    pendingTailProfile_.reset();
}

namespace {
constexpr auto kControlPendingWallBudget = std::chrono::seconds{1};
constexpr std::uint32_t kControlPendingAttemptCap = 1024;
} // namespace

auto ExecutionHost::controlPendingBudget(
    std::uint32_t& run, std::optional<std::chrono::steady_clock::time_point>& since)
    -> std::optional<core::Error> {
    // The budget is an ordinary wait/deadline decision, so it uses the same injectable clock as
    // the other waits. Production installs no clock port and keeps the steady clock.
    const auto started = closeNow();
    if (!since)
        since = started;
    bool drained = false;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (settlementJobPending_) {
        recoverSettlementJob();
        drained = !sessionJob_;
    } else
#endif
        if (sessionJob_) {
        try {
            static_cast<void>(awaitSession());
        } catch (...) {
        }
        drained = !sessionJob_;
    } else if (audioJob_) {
        try {
            static_cast<void>(awaitAudio());
        } catch (...) {
        }
        drained = !audioJob_;
    }
    if (drained) {
        run = 0;
        since.reset();
        return std::nullopt;
    }
    ++run;
    if (closeNow() - *since >= kControlPendingWallBudget || run > kControlPendingAttemptCap) {
        failed();
        return core::Error{"host.rpa.control_pending_exhausted",
                           "control_pending made no progress across the wall-clock budget"};
    }
    return std::nullopt;
}

auto ExecutionHost::testPostPendingObservation() -> core::Result<void> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (sessionJob_)
        return core::unexpected(error("control_pending"));
    try {
        sessionJob_ = take(session_->post(playback::detail::SessionObservationQuery{}, false));
        sessionDeadline_ = replyDeadline();
        return {};
    } catch (const Failure& failure) {
        return core::unexpected(failure.error);
    } catch (...) {
        return core::unexpected(error("capacity_exceeded"));
    }
#else
    return core::unexpected(error("unsupported"));
#endif
}

auto ExecutionHost::advance(const ClockObservation& observation)
    -> core::Result<GameplayAdvanceDecision> try {
    checkOwner();
    Busy operation{busy_};
    if (suspended_ || state() != HostState::running || !clock_ || !capture_)
        throw Failure{error("control_pending")};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // A timed-out settlement job may still become terminal; reclaim its owning buffer before
    // deciding between the v3 settlement path and the legacy advance path.
    drainSettlementRecovery();
    if (recoveredSettlementError_) {
        const auto failure = *recoveredSettlementError_;
        recoveredSettlementError_.reset();
        throw Failure{failure};
    }
    if (settlementRecoveryExhausted_)
        throw Failure{
            core::Error{"host.rpa.control_pending", "Settlement recovery limit exceeded"}};
    if (settlementRecoveryId_ || settlementAckRetryId_)
        throw Failure{error("control_pending")};
#endif
    const auto ticks = take(inputTicks(observation));
    lastObservation_ = observation;
    lastObservedTick_ = ticks.observationTick;
    flush(observation, true);
    // A capture-triggered reply already settled the waiting advance; hand that exact terminal over
    // once instead of querying the decision a second time.
    if (capturedSealedAdvance_) {
        auto sealed = std::move(*capturedSealedAdvance_);
        capturedSealedAdvance_.reset();
        return sealed;
    }
    if (waitingAdvance_) {
        auto old =
            value<GameplayAdvanceDecision>(session(SessionQueryAdvance{*waitingAdvance_}, false));
        if (old.disposition != GameplayAdvanceDisposition::Waiting) {
            static_cast<void>(session(SessionRetireAdvance{*waitingAdvance_}, false));
            waitingAdvance_.reset();
            waitingRequest_.reset();
        }
        return old;
    }
    if (advanceId_ == UINT64_MAX || command_ == UINT64_MAX)
        throw Failure{error("capacity_exceeded")};
    auto result = [&]() -> playback::GameplayAdvanceDecision {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (settlementBuffer_) {
            playback::detail::GameplaySettlementCommand command{
                takeSettlementBuffer(),
                playback::detail::SessionCoherentAdvance{
                    {context_.sessionScope, context_.clockSegment, context_.runEpoch},
                    advanceId_,
                    command_,
                    observation}};
            auto settled = settlementCommand(command);
            returnSettlementBuffer(settled->buffer);
            if (settled->error)
                throw Failure{*settled->error};
            // The reply was consumed before its terminal ACK: sealed events and the one completed
            // score are already consumed, so only the advance decision is left to return.
            if (!settled->advance)
                throw Failure{error("capacity_exceeded")};
            return *settled->advance;
        }
#endif
        return value<playback::GameplayAdvanceDecision>(session(
            playback::detail::SessionCoherentAdvance{
                {context_.sessionScope, context_.clockSegment, context_.runEpoch},
                advanceId_,
                command_,
                observation},
            false));
    }();
    advanceControlPendingRun_ = 0;
    advanceControlPendingSince_.reset();
    if (result.disposition != GameplayAdvanceDisposition::BusyNotAccepted) {
        if (result.disposition == GameplayAdvanceDisposition::Waiting) {
            waitingAdvance_ = advanceId_;
            waitingRequest_ = result.request;
        } else {
            static_cast<void>(session(SessionRetireAdvance{advanceId_}, false));
        }
        ++advanceId_;
        ++command_;
    }
    return result;
} catch (const Failure& failure) {
    if (failure.error.code() != "host.rpa.control_pending") {
        failed();
    } else if (const auto terminal =
                   controlPendingBudget(advanceControlPendingRun_, advanceControlPendingSince_)) {
        return core::unexpected(*terminal);
    }
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}
auto ExecutionHost::pause(const ClockObservation& observation) -> core::Result<void> {
    return pause(ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> { return observation; }});
}
auto ExecutionHost::pause(const ClockSource& source) -> core::Result<void> {
    return pauseImpl(source, false);
}
auto ExecutionHost::beginWindowPause(const ClockSource& source) -> core::Result<void> {
    return pauseImpl(source, true);
}
auto ExecutionHost::pauseForInitialPresentation(const ClockSource& source)
    -> core::Result<std::int64_t> {
    std::optional<std::int64_t> published;
    auto result = pauseImpl(source, true, &published);
    if (!result)
        return core::unexpected(std::move(result.error()));
    if (!published)
        return core::unexpected(error("context_stale"));
    return *published;
}
auto ExecutionHost::pauseImpl(const ClockSource& source, bool deferAudio,
                              std::optional<std::int64_t>* initialTick) -> core::Result<void> {
    try {
        checkOwner();
        Busy operation{busy_};
        if (suspended_ || state() != HostState::running || !capture_ || !clock_ || !source)
            throw Failure{error("control_pending")};
        // Inspect may pump and capture additional input. Take q only after that await completes.
        auto generation = value<SessionInspection>(session(SessionInspect{})).generation;
        const auto observation = tail_ ? tail_->eof : take(source(context_));
        const auto ticks = take(inputTicks(observation));
        lastObservation_ = observation;
        lastObservedTick_ = ticks.observationTick;
        if (pauseEpoch_ == UINT64_MAX)
            throw Failure{error("capacity_exceeded")};
        StepTarget target;
        target.candidateId = candidate_->candidateId;
        target.tick = ticks.observationTick;
        target.pauseEpoch = ++pauseEpoch_;
        // A Retry can lose its drawable before any frame of the new run was submitted.
        // Publish the presentation at the actual pause observation while gameplay still
        // permits sampling. Pause then preserves this publication for first delivery.
        const auto& displayed = retainedPresentation_.frame();
        if (initialTick && frozenRedrawFromRequest_ &&
            (!displayed || displayed->context.runEpoch != context_.runEpoch ||
             displayed->context.sessionScope != context_.sessionScope)) {
            const RuntimeFrame initial{static_cast<double>(ticks.presentationTick) / 1000.0, 0.0,
                                       context_.clockSegment};
            static_cast<void>(session(SessionUpdatePresentation{context_, projectionScope_,
                                                                ticks.presentationTick, initial,
                                                                bool(options_.realtime)},
                                      false));
            *initialTick = ticks.presentationTick;
            // The publication may advance the software generation before the Pause fence.
            generation = value<SessionInspection>(session(SessionInspect{})).generation;
        }
        if (tail_)
            target.tailPauseAt = nowUs();
        target.audioClip = clip_;
        if (audio_)
            target.audioPositionMs = take(audio_->publication()).clock.source.positionMs;
        prepareControl(ControlKind::pause, std::move(target),
                       {true, true, bool(audio_) && !tail_, true}, generation);
        postControl();
        if (tail_) {
            take(clock_->pauseTail(*control_.target.tailPauseAt));
            tailFrozen_ = true;
        }
        // No main pump between publishing K1 and the actual D1 boundary. Replies can arrive later.
        earlyCut_ = take(capture_->cut(step(Participant::capture, StepPhase::cut)));
        if (earlyCut_->status == StepStatus::applied) {
            routePaused_ = true;
            cut_ = ticks.observationTick;
        }
        confirmControl(value<std::uint64_t>(awaitSession()));
        flush(observation, false);
        if (deferAudio && control_.participants[2]) {
            AudioWorkerCommand command;
            command.kind = AudioWorkerCommandKind::fence;
            command.step = step(Participant::audio, StepPhase::fence);
            postAudio(std::move(command));
            windowPausePending_ = true;
            return {};
        }
        audioStep(AudioWorkerCommandKind::fence, StepPhase::fence);
        finishPause();
        return {};
    } catch (const Failure& failure) {
        failed();
        return core::unexpected(failure.error);
    } catch (...) {
        failed();
        return core::unexpected(error("capacity_exceeded"));
    }
}
auto ExecutionHost::pollWindowPause() -> core::Result<bool> {
    try {
        checkOwner();
        Busy operation{busy_};
        if (!windowPausePending_ || !audioJob_ || closePhase_ != ExecutionClosePhase::idle ||
            control_.kind != ControlKind::pause || suspended_)
            return core::unexpected(error("control_pending"));
        auto reply = pollAudio();
        if (!reply) {
            if (closeNow() >= audioDeadline_ || audio_->exited())
                throw Failure{error("control_pending")};
            return false;
        }
        if (!reply->step)
            throw Failure{error("message_conflict")};
        observed(*reply->step);
        finishPause();
        windowPausePending_ = false;
        return true;
    } catch (const Failure& failure) {
        failed();
        return core::unexpected(failure.error);
    } catch (...) {
        failed();
        return core::unexpected(error("capacity_exceeded"));
    }
}
void ExecutionHost::finishPause() {
    std::shared_ptr<playback::GameplaySettlementBuffer> pauseFallback;
    try {
        observed(take(rendererOwner_->fence(step(Participant::renderer, StepPhase::fence))));
        if (resumePolicy_ == ResumeEpochPolicy::keepRun) {
            if (!settlementBuffer_)
                throw Failure{error("capacity_exceeded")};
            auto pauseBuffer =
                std::make_shared<playback::GameplaySettlementBuffer>(std::move(*settlementBuffer_));
            settlementBuffer_.reset();
            pauseFallback = pauseBuffer;
            auto paused = value<SessionPauseResult>(session(
                SessionPauseSettlement{step(Participant::software, StepPhase::softwareCommit),
                                       proof(), std::move(pauseBuffer)}));
            if (paused.buffer) {
                pauseFallback.reset();
                returnSettlementBuffer(std::move(paused.buffer));
            }
            // The drained Pause prefix was consumed from the reply before its terminal ACK, so the
            // settlement value itself carries nothing left to retain here.
            if (paused.error) {
                if (paused.receipt.cause)
                    observed(paused.receipt);
                throw Failure{*paused.error};
            }
            observed(paused.receipt);
        } else {
            observed(value<StepReceipt>(session(
                SessionPause{step(Participant::software, StepPhase::softwareCommit), proof()})));
        }
        finish();
    } catch (...) {
        if (pauseFallback && !sessionJob_)
            returnSettlementBuffer(std::move(pauseFallback));
        throw;
    }
}
auto ExecutionHost::resume(const ClockSource& source) -> core::Result<void> {
    std::shared_ptr<playback::GameplaySettlementBuffer> resumeFallback;
    bool audioActivated = false;
    const auto failResume = [&] {
        if (resumeFallback && !sessionJob_ && !settlementBuffer_)
            returnSettlementBuffer(std::move(resumeFallback));
        if (capture_ && host_ && control_.kind == ControlKind::resume) {
            auto result = host_->abortResume();
            if (result)
                capture_->abortResume();
        }
        failed();
        if (!audioActivated || audioJob_)
            return;
        // A1: silence the activated device on the original Resume operation. Close owns
        // any outstanding job and isolation; neither a stop failure nor a timeout replaces
        // the Resume error or grants permission to run again.
        try {
            Busy operation{busy_};
            audioStep(AudioWorkerCommandKind::stop, StepPhase::stop);
        } catch (...) {
            // The pending job or its recorded step remains available to cleanup().
        }
    };
    try {
        checkOwner();
        Busy operation{busy_};
        if (suspended_ || state() != HostState::paused || !cut_ || !capture_ || !source)
            throw Failure{error("control_pending")};
        if (frozenRedrawFromRequest_) {
            const auto target =
                ports_.readFrameTarget ? take(ports_.readFrameTarget()) : frameTarget_;
            if (frozenRedrawPending(target))
                return core::unexpected(core::Error{"host.rpa.frozen_redraw_pending",
                                                    "Resume requires a current frozen present"});
        }
        if (context_.clockSegment == UINT64_MAX || context_.runEpoch == UINT64_MAX)
            throw Failure{error("capacity_exceeded")};
        StepTarget target;
        target.candidateId = candidate_->candidateId;
        target.tick = *cut_;
        target.pauseEpoch = pauseEpoch_;
        target.reconciliationOrdinal = reconciliationOrdinal_;
        const auto inspection = value<SessionInspection>(session(SessionInspect{}));
        if (!inspection.reconciliationOrdinal)
            throw Failure{error("context_stale")};
        reconciliationOrdinal_ = *inspection.reconciliationOrdinal;
        target.reconciliationOrdinal = reconciliationOrdinal_;
        target.audioClip = clip_;
        if (audio_)
            target.audioPositionMs = take(audio_->publication()).clock.source.positionMs;
        target.nextContext = context_;
        ++target.nextContext->clockSegment;
        if (resumePolicy_ == ResumeEpochPolicy::legacyNewRun)
            ++target.nextContext->runEpoch;
        ++target.nextContext->controlSequence;
        begin(ControlKind::resume, std::move(target), {true, true, bool(audio_) && !tail_, true});
        observed(take(rendererOwner_->fence(step(Participant::renderer, StepPhase::fence))));
        // ResumeStarting is a real device stage. A subsequent R2 preparation failure must stop it.
        audioStep(AudioWorkerCommandKind::activate, StepPhase::activate);
        audioActivated = control_.participants[2];
        std::optional<std::int64_t> tailResumeAt;
        if (tail_) {
            if (*cut_ > INT64_MAX - tail_->closeThreshold)
                throw Failure{error("capacity_exceeded")};
            tailResumeAt = nowUs();
            const auto minimum = *cut_ + tail_->closeThreshold;
            tail_->terminalHorizon = std::max(tail_->terminalHorizon, minimum);
            take(clock_->resumeTail(*tailResumeAt, control_.target.nextContext->clockSegment,
                                    minimum));
            tailFrozen_ = false;
        }
        auto observation = tail_ ? tail_->eof : take(source(*control_.target.nextContext));
        // Resume waits for the device clock to pass the cut. That wait is Player policy too: an
        // unbounded owner waits without a deadline, a bounded one uses its own reply deadline.
        const auto deadline = options_.deviceWaitUnbounded
                                  ? std::chrono::steady_clock::time_point::max()
                                  : closeNow() + options_.replyDeadline;
        for (;;) {
            auto mapped = RealtimeClock::create(
                options_.realtime->profile, options_.realtime->mapping,
                options_.realtime->monotonicDomain, control_.target.nextContext->clockSegment);
            auto ticks = tail_    ? clock_->sampleTail(nowUs())
                         : mapped ? mapped->sample(observation, nowUs())
                                  : core::Result<ClockTicks>{core::unexpected(mapped.error())};
            if (ticks && ticks->observationTick > *cut_)
                break;
            if (closeNow() >= deadline)
                throw Failure{error("clock_invalid")};
            pump();
            observation = tail_ ? tail_->eof : take(source(*control_.target.nextContext));
        }
        const GameplayExecutionContext next{context_.sessionScope,
                                            control_.target.nextContext->clockSegment,
                                            control_.target.nextContext->runEpoch};
        auto route =
            take(capture_->resumeRoute(step(Participant::capture, StepPhase::resumeRoute), next));
        observed(route);
        routePaused_ = false;
        auto reconciliation = take(capture_->trace(reconciliationOrdinal_));
        auto request = step(Participant::software, StepPhase::softwareCommit);
        if (!route.effects.cut || !route.effects.payloadIdentity)
            throw Failure{error("message_conflict")};
        request.resumeTrace =
            ResumeTraceBinding{*route.effects.cut, *route.effects.payloadIdentity};
        request.tailResumeAt = tailResumeAt;
        if (resumePolicy_ == ResumeEpochPolicy::keepRun) {
            if (!settlementBuffer_)
                throw Failure{error("capacity_exceeded")};
            auto resumeBuffer =
                std::make_shared<playback::GameplaySettlementBuffer>(std::move(*settlementBuffer_));
            settlementBuffer_.reset();
            resumeFallback = resumeBuffer;
            auto resumed = value<SessionResumeResult>(
                session(SessionResumeSettlement{request, proof(), reconciliation, next, observation,
                                                route, tailResumeAt, std::move(resumeBuffer)}));
            if (resumed.buffer) {
                resumeFallback.reset();
                returnSettlementBuffer(std::move(resumed.buffer));
            }
            // A Resume seal (for example the real release interruption at the cut) is delivered
            // from the reply before its terminal ACK; a plain Resume without new facts stays
            // zero-write.
            if (resumed.error) {
                if (resumed.receipt.cause)
                    observed(resumed.receipt);
                throw Failure{*resumed.error};
            }
            observed(resumed.receipt);
        } else {
            observed(value<StepReceipt>(session(
                SessionResume{request, proof(), reconciliation, next, observation, route})));
        }
        observed(take(rendererOwner_->activate(step(Participant::renderer, StepPhase::activate))));
        finish();
        audioActivated = false;
        take(capture_->enableOrdinary(proof()));
        if (!tail_)
            take(clock_->startSegment(context_.clockSegment, observation, nowUs()));
        lastObservation_ = observation;
        ++reconciliationOrdinal_;
        return {};
    } catch (const Failure& failure) {
        failResume();
        return core::unexpected(failure.error);
    } catch (...) {
        failResume();
        return core::unexpected(error("capacity_exceeded"));
    }
}
auto ExecutionHost::finishNatural() -> core::Result<void> try {
    checkOwner();
    Busy operation{busy_};
    if (state() != HostState::running || !naturalSettled() || resultDelivered_)
        return core::unexpected(error("control_pending"));
    // EOF has already stopped the transport. The trace can still redraw the retained frame;
    // suspending the host here would reject those frozen redraws.
    deliverNatural();
    return {};
} catch (const Failure& failure) {
    failed();
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}

void ExecutionHost::stopRunOutput() {
    suspended_ = true;
    if (!audio_ || tail_)
        return;
    // Stop is not a new control transaction. Use the active audio binding and wait for the
    // transport acknowledgement before making the score observable.
    AudioWorkerCommand command;
    command.kind = AudioWorkerCommandKind::stop;
    command.step = step(Participant::audio, StepPhase::stop);
    const auto reply = audio(std::move(command));
    if (!reply.step || reply.step->status != StepStatus::applied)
        throw Failure{reply.step ? reply.step->cause.value_or(error("device_pending"))
                                 : error("message_conflict")};
    audioGeneration_ = reply.step->effects.generation;
}

auto ExecutionHost::stop(playback::GameplayTick cutoff) -> core::Result<void> {
    return stop(cutoff, ClockSource{});
}
auto ExecutionHost::stop(playback::GameplayTick cutoff, const ClockSource& source)
    -> core::Result<void> {
    std::shared_ptr<playback::GameplaySettlementBuffer> stopBufferFallback;
    try {
        checkOwner();
        Busy operation{busy_};
        if (!ports_.onRunFinished)
            throw Failure{error("result_port_missing")};
        if (closed_ || suspended_ || !session_ || !candidate_)
            throw Failure{error("control_pending")};
        const bool routeWasFrozen = routePaused_;
        // Close the ordinary capture route before the kernel StopCut: seal the last closed batch
        // and the epoch end through the owning P slot so the query below sees the real ingress
        // cursor.
        if (!naturalSettled() && capture_ && !routePaused_ && source) {
            const auto observation = tail_ ? tail_->eof : take(source(context_));
            const auto ticks = take(inputTicks(observation));
            lastObservation_ = observation;
            lastObservedTick_ = ticks.observationTick;
            auto cut = step(Participant::capture, StepPhase::cut);
            cut.target.context = context_;
            cut.target.tick = cutoff.value;
            cut.target.pauseEpoch = pauseEpoch_ + 1;
            const auto receipt = take(capture_->cut(cut));
            if (receipt.status != playback::detail::StepStatus::applied)
                throw Failure{error("context_stale")};
            pauseEpoch_ = *cut.target.pauseEpoch;
            routePaused_ = true;
            cut_ = cutoff.value;
            flush(observation, false);
        }
        // The final capture flush may itself have completed judgement. Never send StopCut
        // for an already sealed run, including one sealed by a previous Pause drain.
        if (naturalSettled()) {
            if (!routeWasFrozen)
                cut_ = cutoff.value;
            stopRunOutput();
            if (!resultDelivered_)
                deliverNatural();
            return {};
        }
        std::shared_ptr<playback::GameplaySettlementBuffer> stopBuffer;
        if (settlementBuffer_) {
            stopBuffer =
                std::make_shared<playback::GameplaySettlementBuffer>(std::move(*settlementBuffer_));
            settlementBuffer_.reset();
        }
        stopBufferFallback = stopBuffer;
        // The Stop reply must answer the Stop just posted at this cutoff; consumeSessionReply uses
        // the same value to keep a foreign prefix from reaching the observer.
        expectedStopCutoff_ = cutoff;
        auto reply = session(playback::detail::SessionStop{cutoff, std::move(stopBuffer)});
        expectedStopCutoff_.reset();
        auto result = value<playback::detail::SessionStopResult>(std::move(reply));
        if (result.buffer) {
            stopBufferFallback.reset();
            returnSettlementBuffer(std::move(result.buffer));
        }
        if (result.error)
            throw Failure{*result.error};
        if (!result.outcome)
            throw Failure{error("control_pending")};
        // Identity gate before the score can reach the completed-run rail: a foreign run, an
        // outcome that disagrees with its own proof or a stale cutoff only reclaims the P slot.
        if (!settlementRunIsActive(result.proof.run) || result.proof.run != result.outcome->run ||
            result.proof.cutoff.value != cutoff.value)
            throw Failure{error("message_conflict")};
        auto receipt = playback::detail::hostStopReceipt(result.proof, std::move(*result.outcome));
        if (!receipt)
            throw Failure{receipt.error()};
        stopRunOutput();
        if (completedRunFromStop(*receipt)) {
            auto& rail = resultRail();
            if (resultDelivered_ || rail.delivered())
                throw Failure{error("control_pending")};
            resultDelivered_ = true;
            if (!playback::detail::deliverCompletedRunFromStop(rail, *receipt)) {
                resultDelivered_ = false;
                throw Failure{error("control_pending")};
            }
        }
        if (!routeWasFrozen)
            cut_ = cutoff.value;
        return {};
    } catch (const Failure& failure) {
        if (stopBufferFallback && !sessionJob_)
            returnSettlementBuffer(std::move(stopBufferFallback));
        failed();
        return core::unexpected(failure.error);
    } catch (...) {
        if (stopBufferFallback && !sessionJob_)
            returnSettlementBuffer(std::move(stopBufferFallback));
        failed();
        return core::unexpected(error("capacity_exceeded"));
    }
}

auto ExecutionHost::sample(std::int64_t tick, RuntimeFrame runtime, bool frozen,
                           FrameSampleShape shape) -> core::Result<FrameEnvelope> {
    auto result = trySample(tick, runtime, frozen, shape);
    if (!result)
        return core::unexpected(result.error());
    if (!*result)
        return core::unexpected(error("context_stale"));
    return std::move(**result);
}
void ExecutionHost::requireFrozenRedraw() noexcept {
    frozenRedrawFromRequest_ = frameId_;
}

auto ExecutionHost::frozenRedrawPending(const experimental::FrameTarget& target) const noexcept
    -> bool {
    if (!frozenRedrawFromRequest_)
        return false;
    const auto& frame = retainedPresentation_.frame();
    // A paused run's first frame has no retained source. The successful present, not
    // the serial of its source, proves that the new request reached the drawable.
    if (target.extent.width == 0 || target.extent.height == 0 || !frame ||
        frame->requestId < *frozenRedrawFromRequest_ || retainedPresentation_.serial() == 0 ||
        frame->context != context_ || frame->projectionScope != projectionScope_)
        return true;
    const auto* layout = frame->layoutView();
    return !layout || !sameFrameTarget(layout->target, target);
}

auto ExecutionHost::trySample(std::int64_t tick, RuntimeFrame runtime, bool frozen,
                              FrameSampleShape shape)
    -> core::Result<std::optional<FrameEnvelope>> try {
    checkOwner();
    Busy operation{busy_};
    if (suspended_ || !host_ || frameId_ == UINT64_MAX || !consumer_ ||
        (state() != HostState::running && state() != HostState::paused) ||
        (state() == HostState::paused && !frozen))
        throw Failure{error("control_pending")};
    const auto rendererIdentity = renderer_.identity();
    if (!candidate_ || rendererIdentity.instance != candidate_->rendererInstance ||
        rendererIdentity.generation != context_.rendererGeneration ||
        !renderer_.hasActivePresentation()) {
        invalidateRetained();
        throw Failure{error("context_stale")};
    }
    pendingFrame_.reset();
    // A paused Retry may have lost its drawable before its first successful present. In
    // that case deliver the publication prepared at Pause. Do not update paused gameplay
    // or accept a frame from the previous run.
    const auto& previous = retainedPresentation_.frame();
    const bool initialPausedFrame =
        frozen && frozenRedrawFromRequest_ && state() == HostState::paused && cut_ &&
        (!previous || previous->context.sessionScope != context_.sessionScope ||
         previous->context.runEpoch != context_.runEpoch);
    // Update is reliable work, independent of delivery admission or available CPU leases.
    if (!frozen)
        static_cast<void>(session(SessionUpdatePresentation{context_, projectionScope_, tick,
                                                            runtime, bool(options_.realtime)},
                                  false));
    const bool usePhysicalTarget = !shape.target && !shape.legacyRequest && options_.frameLayout &&
                                   options_.frameLayout->valid();
    if (usePhysicalTarget && ports_.readFrameTarget) {
        // The reliable update may pump window events. Read the current target after it returns
        // and apply any new extent before locking the complete target into this request.
        auto current = take(ports_.readFrameTarget());
        if (current.extent.width == 0 || current.extent.height == 0) {
            deliveryStatus_ = DeliveryStatus::skippedEmptyLayout;
            return std::optional<FrameEnvelope>{};
        }
        if (current.extent.width != frameTarget_.extent.width ||
            current.extent.height != frameTarget_.extent.height) {
            take(renderer_.resize(current.extent.width, current.extent.height));
            options_.viewport = current.extent;
        }
        frameTarget_ = current;
    }
    FrameRequest request;
    request.context = context_;
    request.projectionScope = projectionScope_;
    request.consumerId = consumer_->consumerId;
    request.requestId = frameId_++;
    request.viewport = options_.viewport;
    if (shape.target)
        request.target = *shape.target;
    else if (usePhysicalTarget)
        request.target = frameTarget_;
    request.framing = shape.framing;
    request.frozen = frozen && !initialPausedFrame;
    const auto& retainedFrame = retainedPresentation_.frame();
    // Retained redraw normally permits an older control context. During visual recovery its
    // source still has to belong to this run, even though Pause advanced the control sequence.
    if (!frozenRedrawFromRequest_ || !frozen ||
        (retainedFrame && retainedFrame->context.sessionScope == context_.sessionScope &&
         retainedFrame->context.runEpoch == context_.runEpoch))
        request.retained = retainedPresentation_;
    const auto now = options_.session.monotonicNow ? options_.session.monotonicNow() : nowUs();
    if (options_.deviceWaitUnbounded) {
        request.deadlineMonotonicUs = std::numeric_limits<std::int64_t>::max();
    } else {
        const auto duration =
            std::chrono::duration_cast<std::chrono::microseconds>(options_.replyDeadline).count();
        if (now > INT64_MAX - duration)
            throw Failure{error("capacity_exceeded")};
        request.deadlineMonotonicUs = now + duration;
    }
    auto info = value<DeliveryInfo>(session(SessionRequestFrame{request}, false));
    deliveryStatus_ = info.status;
    auto frame = take(session_->takeDelivery(request.consumerId, request.requestId));
    if (!frame) {
        deliveryStatus_ =
            take(session_->pollDelivery(request.consumerId, request.requestId)).status;
        sampleControlPendingRun_ = 0;
        sampleControlPendingSince_.reset();
        return std::optional<FrameEnvelope>{};
    }
    deliveryStatus_ = DeliveryStatus::transferred;
    pendingFrame_ = std::make_shared<const FrameEnvelope>(*frame);
    sampleControlPendingRun_ = 0;
    sampleControlPendingSince_.reset();
    return frame;
} catch (const Failure& failure) {
    if (failure.error.code() != "host.rpa.control_pending") {
        failed();
    } else if (const auto terminal =
                   controlPendingBudget(sampleControlPendingRun_, sampleControlPendingSince_)) {
        return core::unexpected(*terminal);
    }
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}

auto ExecutionHost::establishInitialPresentation(
    std::int64_t tick, RuntimeFrame runtime,
    const std::function<core::Result<bool>()>& waitForRetry) -> core::Result<bool> try {
    for (;;) {
        auto frame = take(trySample(tick, runtime, state() == HostState::paused));
        if (frame) {
            auto receipt = take(present(*frame));
            if (receipt.status == PresentStatus::succeeded) {
                return true;
            }
            if (receipt.status != PresentStatus::dropped) {
                return core::unexpected(receipt.cause.value_or(error("device_failed")));
            }
        } else if (deliveryStatus_ == DeliveryStatus::skippedEmptyLayout) {
            return false;
        } else if (deliveryStatus_ != DeliveryStatus::expiredRequest) {
            return core::unexpected(error("context_stale"));
        }
        if (!take(waitForRetry())) {
            return false;
        }
    }
} catch (const Failure& failure) {
    return core::unexpected(failure.error);
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}

auto ExecutionHost::observationInfo() -> core::Result<ObservationInfo> try {
    checkOwner();
    Busy operation{busy_};
    return value<ObservationInfo>(session(SessionObservationQuery{}, false));
} catch (const Failure& failure) {
    return core::unexpected(failure.error);
} catch (...) {
    return core::unexpected(error("capacity_exceeded"));
}
auto ExecutionHost::queryGameplay() -> core::Result<GameplayResult> {
    return value<GameplayResult>(session(SessionGameplayResult{}, false));
}

auto ExecutionHost::present(const FrameEnvelope& frame) -> core::Result<PresentReceipt> try {
    checkOwner();
    if (busy_ || suspended_ || (state() != HostState::running && state() != HostState::paused) ||
        !candidate_ || !pendingFrame_ || frame.frameId != pendingFrame_->frameId ||
        frame.context != pendingFrame_->context ||
        frame.projectionScope != pendingFrame_->projectionScope)
        return core::unexpected(error("context_stale"));
    Busy operation{busy_};
    // Consume before invoking the device. Reentry/retry cannot execute this attempt twice.
    auto attempt = std::move(pendingFrame_);
    take(rendererGate_.begin(*attempt, context_, projectionScope_, candidate_->rendererInstance));
    // The debug/FPS scene is built before the final gate check and borrowed only for the submit
    // call. The window target is re-read here, after any overlay or hook ran.
    render::RenderScene scene;
    std::optional<core::Error> overlayError;
    if (options_.showFps) {
        if (auto appended = appendFpsOverlay(attempt->snapshotView(), fps_.reading(), scene);
            !appended)
            overlayError = std::move(appended.error());
    }
    struct OverlayRenderer {
        presentation_renderer::IPresentationRenderer& renderer;
        const FrameLayoutRendererBinding* binding;
        render::RenderScene* scene;
        bool enabled;
        auto identity() const noexcept {
            return renderer.identity();
        }
        auto submit(const FrameSnapshot& snapshot)
            -> core::Result<presentation_renderer::DrawSummary> {
            internal::pd::Timer measurement{internal::pd::Stage::renderer};
            if (!enabled)
                return renderer.submit(snapshot);
            return renderer.submit(snapshot, scene);
        }
        auto submitLaidOut(const playback::experimental::LaidOutFrame& frame,
                           const playback::experimental::FrameTarget& target)
            -> core::Result<presentation_renderer::DrawSummary> {
            internal::pd::Timer measurement{internal::pd::Stage::renderer};
            if (binding == nullptr || binding->submit == nullptr)
                return core::unexpected(layoutUnsupported("no_bridge"));
            return binding->submit(binding->object, frame, target, enabled ? scene : nullptr);
        }
        auto present() -> core::Result<void> {
            internal::pd::Timer measurement{internal::pd::Stage::renderer};
            return renderer.present();
        }
    } overlay{renderer_,
              options_.frameLayout && options_.frameLayout->valid() ? &*options_.frameLayout
                                                                    : nullptr,
              &scene, options_.showFps};
    if (overlayError) {
        PresentReceipt receipt{
            context_, attempt->frameId,       projectionScope_, PresentStatus::failed,
            0,        std::move(overlayError)};
        rendererGate_.dropAttempt();
        session_->postReceipt(receipt);
        invalidateRetained();
        failed();
        return receipt;
    }
    std::optional<playback::experimental::FrameTarget> currentTarget;
    if (attempt->laidOutView() != nullptr) {
        currentTarget = ports_.readFrameTarget ? take(ports_.readFrameTarget()) : frameTarget_;
    }
    auto receipt = take(presentOwnedFrame(
        *attempt, context_, projectionScope_, candidate_->rendererInstance, overlay,
        [this]() -> std::int64_t {
            return options_.session.monotonicNow ? options_.session.monotonicNow() : nowUs();
        },
        currentTarget));
    if (receipt.status == PresentStatus::dropped) {
        // Non-fault stale attempt: the consumed attempt ends, the previous retained presentation
        // and its serial stay valid, and nothing was cleared, submitted, presented or receipted.
        rendererGate_.dropAttempt();
        pendingFrame_.reset();
        if (receipt.cause && receipt.cause->code() == "host.rpa.context_stale")
            for (const auto& context : receipt.cause->context())
                if (context.key == "reason" && context.value == "frame_deadline")
                    deliveryStatus_ = DeliveryStatus::expiredRequest;
        return receipt;
    }
    if (receipt.status == PresentStatus::succeeded) {
        retainedPresentation_.serial_ = take(rendererGate_.succeeded(*attempt));
        retainedPresentation_.frame_ = attempt;
        if (options_.showFps)
            fps_.notePresented();
    }
    session_->postReceipt(receipt);
    if (receipt.status != PresentStatus::succeeded) {
        invalidateRetained();
        failed();
    }
    return receipt;
} catch (const Failure& failure) {
    failed();
    return core::unexpected(failure.error);
} catch (...) {
    failed();
    return core::unexpected(error("capacity_exceeded"));
}

} // namespace cuexis::player
