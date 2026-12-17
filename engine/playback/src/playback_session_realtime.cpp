#include "playback_candidate_access.hpp"
// PlaybackSession realtime gameplay: the scheduling clock, capture delivery and advance requests.

#include "playback_session_gameplay_hooks.hpp"
#include "playback_session_internal.hpp"
#include "playback_settlement_internal.hpp"

#include <cuexis/judgement/judgement_session_runtime.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <limits>

namespace cuexis::playback {

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto detail::CandidateAccess::beginRealtimeGameplay(PlaybackSession& self,
                                                    SchedulingProfile profile,
                                                    ClockMappingConfiguration config,
                                                    GameplayExecutionContext context,
                                                    std::string domain) -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->gameplay || self.state_->executionScheduler ||
        self.state_->realtimeWasStarted)
        return core::unexpected(gameplayError("Begin requires a newly prepared realtime session"));
    if (self.state_->acceptedHostControl && self.state_->acceptedHostControl->target.nextContext) {
        const auto& expected = *self.state_->acceptedHostControl->target.nextContext;
        if (context.sessionScope != expected.sessionScope ||
            context.clockSegment != expected.clockSegment || context.runEpoch != expected.runEpoch)
            return core::unexpected(core::Error{"host.rpa.context_stale",
                                                "Realtime startup differs from accepted context"});
    }
    if (self.state_->compiledRealtime) {
        // The compiled handle is the v3 runtime owner; there is no legacy projection to query.
        // The carrier declaration and the prepared record must agree before either is trusted.
        const auto& binding = *self.state_->compiledRealtime;
        const auto& declaredProfile = binding.configuration.engine[4];
        const auto& preparedProfile = binding.prepared.records().executionProfile;
        if (declaredProfile != preparedProfile)
            return core::unexpected(
                gameplayError("Compiled realtime profile differs from the prepared record")
                    .withContext("reason", "execution_profile_mismatch")
                    .withContext("declaredProfile", declaredProfile)
                    .withContext("preparedProfile", std::string{preparedProfile}));
        if (declaredProfile != "gameplay.execution.t4-k4.rpa.v1")
            return core::unexpected(
                gameplayError("Compiled carrier does not declare the RPA realtime profile")
                    .withContext("reason", "execution_profile_mismatch")
                    .withContext("fieldPath", "/configuration/engine/4")
                    .withContext("requiredProfile", "gameplay.execution.t4-k4.rpa.v1")
                    .withContext("declaredProfile", declaredProfile)
                    .withContext("preparedProfile", std::string{preparedProfile}));
        if (context.sessionScope == 0 || context.runEpoch == 0)
            return core::unexpected(
                gameplayError("Explicit realtime execution profile and scope required"));
        if (binding.clockMapping.preparedIdentity != binding.prepared.identity() ||
            binding.clockMapping.timebaseIdentity != binding.prepared.records().timebase.identity)
            return core::unexpected(
                gameplayError("Compiled clock mapping identity differs from the prepared run"));
    } else {
        auto query = self.state_->gameplay->query();
        if (!query)
            return core::unexpected(query.error());
        if (!query->kernelView().rpa || context.sessionScope == 0 || context.runEpoch == 0)
            return core::unexpected(
                gameplayError("Explicit realtime execution profile and scope required"));
    }
    if (!profile.testOnly)
        return core::unexpected(core::Error{"host.rpa.profile_incomplete",
                                            "Production candidate budgets await F3 acceptance"});
    std::string calibrationToken;
    judgement::TickSpan closeThreshold{};
    if (self.state_->compiledRealtime) {
        calibrationToken = self.state_->compiledRealtime->configuration.calibration;
        closeThreshold = judgement::TickSpan{self.state_->compiledRealtime->prepared.records()
                                                 .latePolicy.windowCloseThreshold.measuredValue()
                                                 ->value()};
    } else {
        const auto* content = detail::GameplayAccess::content(self.state_->gameplayContent);
        if (content == nullptr)
            return core::unexpected(
                gameplayError("Realtime startup requires prepared gameplay content"));
        calibrationToken = content->configuration.calibrationIdentityToken;
        closeThreshold = *content->configuration.latePolicy.windowCloseThreshold.measuredValue();
    }
    // The W/I inequality is a v3 runtime admission rule; legacy GameplayContent keeps its
    // existing clock mapping path.
    if (self.state_->compiledRealtime ||
        judgement::detail::SessionAccess::runtimeMode(*self.state_->gameplay)) {
        const auto& inputCompensation = config.inputCompensationUs;
        if (inputCompensation.denominator <= 0 ||
            inputCompensation.numerator % inputCompensation.denominator != 0) {
            return core::unexpected(
                core::Error{"host.rpa.profile_incomplete",
                            "Input compensation must be an integer clock mapping value"}
                    .withContext("fieldPath", "/clock/inputCompensationUs"));
        }
        const auto input = inputCompensation.numerator / inputCompensation.denominator;
        const auto oddAdjustment = input % 2 != 0 ? std::int64_t{1} : std::int64_t{0};
        if (input > std::numeric_limits<std::int64_t>::max() - oddAdjustment ||
            closeThreshold.value() <= input + oddAdjustment) {
            return core::unexpected(core::Error{"host.rpa.profile_incomplete",
                                                "Realtime window must dominate input compensation"}
                                        .withContext("fieldPath", "/clock/inputCompensationUs"));
        }
    }
    auto calibration = RealtimeClock::calibrationIdentity(config);
    if (!calibration)
        return core::unexpected(calibration.error());
    if (calibrationToken != *calibration)
        return core::unexpected(
            core::Error{"host.rpa.calibration_mismatch",
                        "Prepared calibration does not bind this clock mapping"});
    auto clock = RealtimeClock::create(profile, config, std::move(domain), context.clockSegment);
    if (!clock)
        return core::unexpected(clock.error());
    if (*profile.retainedMessageCapacity > SIZE_MAX)
        return core::unexpected(
            core::Error{"host.rpa.capacity_exceeded", "Capacity not representable"});
    const auto retainedCapacity = static_cast<std::size_t>(*profile.retainedMessageCapacity);
    const auto firstCommand =
        self.state_->acceptedHostControl ? self.state_->acceptedHostControl->commandOrdinal + 1 : 0;
    const auto firstDecision = self.state_->acceptedHostControl ? self.state_->hostDecision : 0;
    auto scheduler = judgement::ExecutionScheduler::create(
        *self.state_->gameplay, internalContext(context), closeThreshold, retainedCapacity,
        firstCommand, firstDecision, self.state_->pendingRetiredRequestFloor);
    if (!scheduler)
        return core::unexpected(scheduler.error());
    self.state_->executionScheduler =
        std::make_unique<judgement::ExecutionScheduler>(std::move(*scheduler));
    self.state_->tailTransition.reset();
    self.state_->executionMapping = config;
    self.state_->realtimeClock = std::move(*clock);
    if (self.state_->compiledRealtime) {
        auto clockMapping = self.state_->compiledRealtime->clockMapping;
        clockMapping.run = detail::RunKey{context.sessionScope, context.runEpoch};
        const auto ratioUs = [](const RealtimeRational& value) -> std::int64_t {
            return value.denominator > 0 ? value.numerator / value.denominator : 0;
        };
        clockMapping.inputCompensationUs = ratioUs(config.inputCompensationUs);
        clockMapping.displayLeadUs = ratioUs(config.displayLeadUs);
        self.state_->compiledClockMapping = std::move(clockMapping);
    } else {
        self.state_->compiledClockMapping.reset();
    }
    self.state_->executionContext = context;
    self.state_->pendingRetiredRequestFloor.reset();
    self.state_->realtimeWasStarted = true;
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Realtime startup reservation failed"));
}
auto detail::CandidateAccess::beginRealtimeTail(PlaybackSession& self, const ClockObservation& eof,
                                                std::uint64_t segment, TailProfile profile,
                                                std::int64_t now)
    -> core::Result<TailClockTransition> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return core::unexpected(guard.error());
    auto& s = *self.state_;
    if (!s.executionScheduler || !s.realtimeClock || !s.executionContext || s.tailTransition ||
        s.hostFence)
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "Tail transition not ready"});
    SessionOperation operation{s.operationActive};
    auto next = *s.executionContext;
    next.clockSegment = segment;
    if (!s.executionScheduler->canTransitionClock(internalContext(next)))
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "Unconfirmed old clock delivery"});
    if (s.compiledClockMapping) {
        auto sampled = detail::sampleCompiledClock(
            *s.compiledClockMapping, detail::RunKey{next.sessionScope, next.runEpoch}, eof, now);
        if (!sampled)
            return core::unexpected(sampled.error());
    }
    std::int64_t lastTimer = INT64_MIN;
    std::int64_t close{};
    if (s.compiledRealtime) {
        for (const auto& timer : s.compiledRealtime->prepared.timers())
            lastTimer = std::max(lastTimer, timer.tick.value());
        for (const auto& requirement : s.compiledRealtime->prepared.requirements())
            lastTimer = std::max(lastTimer, requirement.deadline.value());
        close = s.compiledRealtime->prepared.records()
                    .latePolicy.windowCloseThreshold.measuredValue()
                    ->value();
    } else {
        const auto* content = detail::GameplayAccess::content(s.gameplayContent);
        if (content == nullptr)
            return core::unexpected(gameplayError("Tail requires prepared gameplay content"));
        for (const auto& timer : content->capsule.gameplay.timers())
            lastTimer = std::max(lastTimer, timer.tick.value());
        for (const auto& requirement : content->capsule.gameplay.requirements())
            lastTimer = std::max(lastTimer, requirement.deadline.value());
        close = content->configuration.latePolicy.windowCloseThreshold.measuredValue()->value();
    }
    if (lastTimer == INT64_MIN)
        lastTimer = profile.inputDeadline;
    if (profile.inputDeadline < lastTimer)
        return core::unexpected(core::Error{"host.rpa.profile_incomplete",
                                            "Tail deadline excludes prepared obligations"});
    const auto latest = std::max(lastTimer, profile.inputDeadline);
    if (close < 0 || latest > INT64_MAX - close || !s.executionMapping)
        return core::unexpected(
            core::Error{"host.rpa.profile_incomplete", "Tail terminal is not representable"});
    const auto terminal = latest + close;
    auto mappedTerminal = RealtimeClock::seekPosition(*s.executionMapping, terminal);
    if (!mappedTerminal || terminal - close >= mappedTerminal->observationTick)
        return core::unexpected(
            core::Error{"host.rpa.profile_incomplete",
                        "Tail terminal cannot seal its exclusive capture frontier"});
    auto transition = s.realtimeClock->startTail(eof, now, segment, profile, lastTimer, close);
    if (!transition)
        return core::unexpected(transition.error());
    auto switched = s.executionScheduler->transitionClock(internalContext(next));
    if (!switched)
        return core::unexpected(switched.error());
    s.executionContext = next;
    if (s.confirmedHostContext)
        s.confirmedHostContext->clockSegment = segment;
    s.tailTransition = *transition;
    s.bumpGeneration();
    return *transition;
} catch (...) {
    return core::unexpected(core::Error{"host.rpa.capacity_exceeded", "Tail transition failed"});
}

auto detail::CandidateAccess::deliverGameplayCapture(PlaybackSession& self,
                                                     const GameplayCaptureDelivery& message,
                                                     const ClockObservation& observation,
                                                     std::int64_t now) -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    if (!self.state_->executionContext ||
        internalContext(message.context) != internalContext(*self.state_->executionContext))
        return core::unexpected(core::Error{"host.rpa.context_stale", "Capture context mismatch"});
    const auto confirmed = self.state_->executionScheduler->confirmedSequence();
    if (confirmed && message.deliverySequence <= *confirmed)
        return {};
    judgement::CaptureMessage value{internalContext(message.context), message.deliverySequence,
                                    judgement::CapturePrefix{judgement::Tick{0}}};
    if (const auto* b = std::get_if<GameplayClosedBatch>(&message.payload)) {
        judgement::ClosedCaptureBatch batch{judgement::Tick{b->originalTick.value},
                                            judgement::Tick{b->observedTick.value},
                                            b->batchId,
                                            b->fragmentIndex,
                                            b->fragmentCount,
                                            b->totalMembers,
                                            {},
                                            b->epochTerminated,
                                            b->pauseEpoch};
        if (self.state_->compiledRealtime) {
            for (const auto& member : b->members) {
                auto input =
                    canonicalOccurrence(member, self.state_->compiledRealtime->configuration);
                if (!input)
                    return core::unexpected(input.error());
                batch.members.push_back(std::move(*input));
            }
        } else {
            const auto* content = detail::GameplayAccess::content(self.state_->gameplayContent);
            if (content == nullptr)
                return core::unexpected(
                    gameplayError("Capture requires prepared gameplay content"));
            for (const auto& member : b->members) {
                auto input = canonicalOccurrence(member, content->configuration);
                if (!input)
                    return core::unexpected(input.error());
                batch.members.push_back(std::move(*input));
            }
        }
        value.payload = std::move(batch);
    } else if (const auto* prefix = std::get_if<GameplayCapturePrefix>(&message.payload))
        value.payload = judgement::CapturePrefix{judgement::Tick{prefix->exclusiveTick.value}};
    else {
        const auto end = std::get<GameplayEpochEnd>(message.payload);
        value.payload =
            judgement::EndRunEpoch{judgement::Tick{end.inclusiveTick.value}, end.pauseEpoch};
    }
    // A silent start can close its first capture epoch before Play. Validate the frozen
    // observation only for the confirmed Pause cut. It never authorizes an advance.
    const auto* end = std::get_if<GameplayEpochEnd>(&message.payload);
    const auto& control = self.state_->acceptedHostControl;
    const bool frozenCut = end && control && control->kind == ControlKind::pause &&
                           control->target.pauseEpoch == end->pauseEpoch &&
                           control->target.tick == end->inclusiveTick.value &&
                           observation.playback == ClockPlaybackState::Paused &&
                           !self.state_->compiledClockMapping && self.state_->realtimeClock;
    auto mapped = self.state_->tailTransition && observation == self.state_->tailTransition->eof
                      ? self.state_->realtimeClock->sampleTail(now)
                  : frozenCut ? self.state_->realtimeClock->observePaused(observation, now)
                              : self.state_->sampleClock(observation, now);
    if (!mapped) {
        auto invalid = self.state_->executionScheduler->clockValid(false);
        if (!invalid)
            return invalid;
        auto synced = self.state_->syncExecutionState();
        if (!synced)
            return synced;
        return core::unexpected(mapped.error());
    }
    const auto proofTick = std::visit(
        [](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, judgement::ClosedCaptureBatch>)
                return payload.observedTick.value();
            else if constexpr (std::is_same_v<T, judgement::CapturePrefix>)
                return payload.exclusiveTick.value();
            else
                return payload.inclusiveTick.value();
        },
        value.payload);
    if (proofTick > mapped->observationTick) {
        auto revoked = self.state_->executionScheduler->clockValid(false);
        if (!revoked)
            return revoked;
        auto synced = self.state_->syncExecutionState();
        if (!synced)
            return synced;
        return core::unexpected(core::Error{"host.rpa.message_conflict",
                                            "Capture closure cannot cite a future observed Tick"});
    }
    std::optional<judgement::Tick> previousH;
    if (!self.state_->compiledRealtime) {
        auto previous = self.state_->gameplay->query();
        if (!previous)
            return core::unexpected(previous.error());
        previousH = previous->kernelView().lastAdvanceHorizon;
    }
    auto delivered = self.state_->executionScheduler->deliver(value);
    auto synced = self.state_->syncExecutionState();
    if (!synced)
        return synced;
    if (!delivered)
        return core::unexpected(detail::projectGameplayError(delivered.error()));
    if (self.state_->compiledRealtime) {
        if (self.state_->gameplayState != GameplayState::Faulted)
            self.state_->gameplayState = GameplayState::Running;
    } else {
        auto query = self.state_->gameplay->query();
        if (query && query->kernelView().state == judgement::KernelSessionState::Faulted)
            self.state_->gameplayState = GameplayState::Faulted;
        else if (query && query->kernelView().lastAdvanceHorizon != previousH)
            self.state_->gameplayState = GameplayState::Running;
    }
    self.state_->bumpGeneration();
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Capture delivery reservation failed"));
}
auto detail::CandidateAccess::requestGameplayAdvance(PlaybackSession& self,
                                                     GameplayAdvanceRequest r,
                                                     const ClockObservation& observation,
                                                     std::int64_t now)
    -> core::Result<GameplayAdvanceDecision> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return core::unexpected(guard.error());
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->executionScheduler || !self.state_->realtimeClock)
        return core::unexpected(gameplayError("Realtime session not started"));
    if (!self.state_->executionContext ||
        internalContext(r.context) != internalContext(*self.state_->executionContext))
        return core::unexpected(core::Error{"host.rpa.context_stale", "Advance context mismatch"});
    // Retransmission is a read of the original operation, including an expired clock sample.
    auto old = self.state_->executionScheduler->poll(r.requestId);
    if (!old && old.error().code() == "host.rpa.request_retired")
        return core::unexpected(old.error());
    if (!old) {
        auto mapped = self.state_->tailTransition && observation == self.state_->tailTransition->eof
                          ? self.state_->realtimeClock->sampleTail(now)
                          : self.state_->sampleClock(observation, now);
        if (!mapped) {
            auto invalid = self.state_->executionScheduler->clockValid(false);
            if (!invalid)
                return core::unexpected(invalid.error());
            auto synced = self.state_->syncExecutionState();
            if (!synced)
                return core::unexpected(synced.error());
            return core::unexpected(mapped.error());
        }
        if (r.horizon.value != mapped->horizon || r.context.clockSegment != mapped->segment)
            return core::unexpected(
                gameplayError("Advance H must be derived from the coherent clock observation"));
    }
    auto result = self.state_->executionScheduler->request({internalContext(r.context), r.requestId,
                                                            r.commandOrdinal,
                                                            judgement::Tick{r.horizon.value}});
    auto synced = self.state_->syncExecutionState();
    if (!synced)
        return core::unexpected(synced.error());
    if (!result)
        return core::unexpected(detail::projectGameplayError(result.error()));
    if (!old && result->disposition == judgement::AdvanceDisposition::executed) {
        self.state_->gameplayState = GameplayState::Running;
        self.state_->bumpGeneration();
    }
    if (result->result && result->result->state == judgement::KernelSessionState::Faulted)
        self.state_->gameplayState = GameplayState::Faulted;
    return publicDecision(*result);
} catch (...) {
    return core::unexpected(gameplayError("Advance decision publication failed"));
}
auto detail::CandidateAccess::queryGameplayAdvance(const PlaybackSession& self, std::uint64_t id)
    -> core::Result<GameplayAdvanceDecision> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("query_gameplay_advance"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("query_gameplay_advance"));
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    auto result = self.state_->executionScheduler->poll(id);
    if (!result)
        return core::unexpected(result.error());
    return publicDecision(*result);
} catch (...) {
    return core::unexpected(gameplayError("Advance query allocation failed"));
}
auto detail::CandidateAccess::executionAdvanceRetention(
    const PlaybackSession& self, GameplayExecutionContext& identityContext,
    std::optional<std::uint64_t>& lastAcceptedId, std::optional<std::uint64_t>& reclaimedThrough)
    -> core::Result<void> {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("advance_retention"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("advance_retention"));
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    const auto progress = self.state_->executionScheduler->retentionProgress();
    identityContext = {progress.identityContext.sessionScope, progress.identityContext.clockSegment,
                       progress.identityContext.runEpoch};
    lastAcceptedId = progress.lastAcceptedId;
    reclaimedThrough = progress.reclaimedThrough;
    return {};
}
auto detail::CandidateAccess::retireGameplayAdvance(PlaybackSession& self, std::uint64_t id)
    -> core::Result<void> {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    return self.state_->executionScheduler->retire(id);
}
auto detail::CandidateAccess::acceptGameplayControl(PlaybackSession& self,
                                                    GameplayExecutionContext context,
                                                    std::uint64_t command) -> core::Result<void> {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    auto result = self.state_->executionScheduler->acceptControl(internalContext(context), command);
    auto synced = self.state_->syncExecutionState();
    return synced ? result : synced;
}
auto detail::CandidateAccess::pauseRealtimeGameplay(PlaybackSession& self, std::int64_t now)
    -> core::Result<void> {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    if (!self.state_->executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    auto result = self.state_->executionScheduler->pause();
    if (result && self.state_->tailTransition)
        result = self.state_->realtimeClock->adoptTailPause(now);
    auto synced = self.state_->syncExecutionState();
    if (!synced)
        return synced;
    if (result) {
        self.state_->gameplayState = GameplayState::Paused;
        self.state_->bumpGeneration();
    }
    return result;
}
auto detail::CandidateAccess::resumeRealtimeGameplay(
    PlaybackSession& self, const GameplayReconciliation& r, GameplayExecutionContext context,
    const ClockObservation& observation, std::int64_t now, bool applied,
    std::optional<std::int64_t> tailResumeAt) -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    if (self.state_->compiledRealtime)
        return core::unexpected(gameplayError("Compiled realtime Resume is not bound yet")
                                    .withContext("reason", "compiled_resume_unsupported"));
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->executionScheduler || !self.state_->realtimeClock)
        return core::unexpected(gameplayError("Realtime session not started"));
    judgement::RpaControlRecord value{judgement::RpaControlKind::resume,
                                      judgement::Tick{r.cutTick.value},
                                      r.controlOrdinal,
                                      r.pauseEpoch,
                                      r.finalTraceCut,
                                      {}};
    bool failed = false;
    for (const auto& transition : r.trace) {
        auto input =
            self.state_->compiledRealtime
                ? canonicalOccurrence(transition.occurrence,
                                      self.state_->compiledRealtime->configuration)
                : canonicalOccurrence(
                      transition.occurrence,
                      detail::GameplayAccess::content(self.state_->gameplayContent)->configuration);
        if (!input) {
            failed = true;
            break;
        }
        value.trace.push_back({transition.sequence, std::move(input->key)});
    }
    auto known = self.state_->executionScheduler->resumeStatus(value, internalContext(context));
    auto synced = self.state_->syncExecutionState();
    if (!synced)
        return synced;
    if (!known)
        return core::unexpected(known.error());
    if (*known)
        return {};
    if (self.state_->gameplayState == GameplayState::ResumeAborted)
        return core::unexpected(
            core::Error{"host.rpa.resume_aborted", "Direct continuation has terminated"});
    // Reject identity and lifecycle mismatches before changing the clock segment.
    auto current = self.state_->gameplay->query();
    if (!current)
        return core::unexpected(current.error());
    const auto& logical = current->kernelView().rpa;
    if (!self.state_->executionContext || !logical || !logical->paused ||
        context.sessionScope != self.state_->executionContext->sessionScope ||
        context.runEpoch <= self.state_->executionContext->runEpoch ||
        context.clockSegment <= self.state_->executionContext->clockSegment ||
        logical->cutTick != value.cutTick || logical->pauseEpoch != value.pauseEpoch ||
        logical->nextControlOrdinal != value.controlOrdinal)
        return core::unexpected(core::Error{"host.rpa.context_stale",
                                            "Resume context or paused control identity mismatch"});
    if (!applied || (!failed && value.trace.size() < value.finalTraceCut))
        return self.state_->executionScheduler->resume(value, internalContext(context), applied,
                                                       failed);
    auto clock = [&]() -> core::Result<ClockTicks> {
        if (!self.state_->tailTransition)
            return self.state_->realtimeClock->startSegment(context.clockSegment, observation, now);
        if (observation != self.state_->tailTransition->eof)
            return core::unexpected(
                core::Error{"host.rpa.clock_invalid", "Tail EOF identity changed"});
        if (tailResumeAt && *tailResumeAt > now)
            return core::unexpected(
                core::Error{"host.rpa.clock_invalid", "Tail resume action is in the future"});
        const auto minimum =
            current->kernelView().lastAdvanceHorizon
                ? std::optional<std::int64_t>{current->kernelView().lastAdvanceHorizon->value()}
                : std::nullopt;
        auto resumed = self.state_->realtimeClock->resumeTail(tailResumeAt.value_or(now),
                                                              context.clockSegment, minimum);
        if (!resumed)
            return core::unexpected(resumed.error());
        return self.state_->realtimeClock->sampleTail(now);
    }();
    failed = failed || !clock || (clock && clock->observationTick <= r.cutTick.value);
    auto result =
        self.state_->executionScheduler->resume(value, internalContext(context), applied, failed);
    if (result) {
        self.state_->executionContext = context;
        self.state_->gameplayState = GameplayState::Running;
        self.state_->bumpGeneration();
    } else if (result.error().code() != "host.rpa.control_pending") {
        auto q = self.state_->gameplay->query();
        self.state_->gameplayState =
            q && q->kernelView().state == judgement::KernelSessionState::Faulted
                ? GameplayState::Faulted
                : GameplayState::ResumeAborted;
    }
    return result;
} catch (...) {
    if (applied && self.state_->executionScheduler) {
        self.state_->executionScheduler->abortResume();
        self.state_->gameplayState = GameplayState::ResumeAborted;
    }
    return core::unexpected(gameplayError("Resume preparation allocation failed"));
}
auto detail::CandidateAccess::gameplayExecutionLag(const PlaybackSession& self,
                                                   GameplayTick horizon)
    -> core::Result<GameplayExecutionLag> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay_execution_lag"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay_execution_lag"));
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay inactive"));
    if (self.state_->compiledRealtime) {
        auto replay = judgement::detail::SessionAccess::replay(*self.state_->gameplay);
        if (!replay)
            return core::unexpected(replay.error());
        const auto close = self.state_->compiledRealtime->prepared.records()
                               .latePolicy.windowCloseThreshold.measuredValue()
                               ->value();
        const auto frontier =
            judgement::offsetTicks(judgement::Tick{horizon.value}, judgement::TickSpan{-close});
        if (!frontier)
            return core::unexpected(frontier.error());
        GameplayExecutionLag result{horizon,      std::nullopt,       std::nullopt,
                                    std::nullopt, replay->factCursor, replay->factCursor};
        if (replay->frontier) {
            auto lag = judgement::differenceTicks(*frontier, *replay->frontier);
            if (!lag)
                return core::unexpected(lag.error());
            result.frontierLag = lag->value();
        }
        return result;
    }
    auto query = self.state_->gameplay->query();
    if (!query)
        return core::unexpected(query.error());
    const auto& p = query->kernelView();
    const auto* content = detail::GameplayAccess::content(self.state_->gameplayContent);
    const auto frontier = judgement::offsetTicks(
        judgement::Tick{horizon.value},
        judgement::TickSpan{
            -content->configuration.latePolicy.windowCloseThreshold.measuredValue()->value()});
    if (!frontier)
        return core::unexpected(frontier.error());
    GameplayExecutionLag result{horizon,
                                {},
                                {},
                                p.fold && p.fold->workTick
                                    ? std::optional<GameplayTick>{{p.fold->workTick->value()}}
                                    : std::nullopt,
                                p.sealedFactCursor,
                                p.fold ? p.fold->factCursor : p.sealedFactCursor};
    if (p.lastAdvanceHorizon) {
        auto d = judgement::differenceTicks(judgement::Tick{horizon.value}, *p.lastAdvanceHorizon);
        if (!d)
            return core::unexpected(d.error());
        result.horizonLag = d->value();
    }
    if (p.processedFrontier) {
        auto d = judgement::differenceTicks(*frontier, *p.processedFrontier);
        if (!d)
            return core::unexpected(d.error());
        result.frontierLag = d->value();
    }
    return result;
} catch (...) {
    return core::unexpected(gameplayError("Lag query allocation failed"));
}

auto detail::CandidateAccess::controlGameplay(PlaybackSession& self, GameplayControl control)
    -> core::Result<void> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("control_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("control_gameplay"));
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay inactive"));
    if (self.state_->compiledRealtime)
        return core::unexpected(gameplayError("Compiled realtime Stop/Reset is not bound yet")
                                    .withContext("reason", "compiled_control_unsupported"));
    auto selected = self.state_->gameplay->query();
    if (selected && selected->kernelView().rpa &&
        (control == GameplayControl::Pause || control == GameplayControl::Resume))
        return core::unexpected(gameplayError("Realtime Pause/Resume requires a cut and trace"));
    if (control == GameplayControl::Stop && self.state_->gameplayState == GameplayState::Faulted)
        return core::unexpected(gameplayError("Faulted Gameplay requires Reset or replacement"));
    if (control == GameplayControl::Reset || control == GameplayControl::Stop) {
        auto mutation = internal::presentation::Mutation::reserve(self.state_->presentationClock);
        if (!mutation)
            return core::unexpected(std::move(mutation.error()));
        auto fresh = makeGameplaySession(self.state_->gameplayContent);
        if (!fresh)
            return core::unexpected(detail::projectGameplayError(std::move(fresh.error())));
        auto replacement = std::make_unique<judgement::JudgementSession>(std::move(*fresh));
        if (self.state_->lastFrame && self.state_->runtimeSession) {
            auto updated = self.state_->runtimeSession->updateGameplay(
                runtimeFrame(*self.state_->lastFrame), {}, false);
            if (!updated)
                return updated;
        }
        if (self.state_->executionScheduler)
            self.state_->pendingRetiredRequestFloor =
                self.state_->executionScheduler->retentionProgress().lastAcceptedId;
        self.state_->executionScheduler.reset();
        self.state_->realtimeClock.reset();
        self.state_->executionContext.reset();
        self.state_->realtimeWasStarted = false;
        self.state_->gameplay.swap(replacement);
        self.state_->gameplayState =
            control == GameplayControl::Stop ? GameplayState::Paused : GameplayState::Prepared;
        self.state_->gameplayReceipt.reset();
        self.state_->gameplayProjection = {};
        detail::CommittedPresentationState descriptor;
        descriptor.source = internal::presentation::Source::Restore;
        descriptor.frame = self.state_->lastFrame;
        descriptor.activationRevision = mutation->version();
        self.state_->publishPresentation(*mutation, descriptor);
    } else {
        if (self.state_->gameplayState == GameplayState::Faulted)
            return core::unexpected(gameplayError("Faulted Gameplay requires reset"));
        if (control == GameplayControl::Pause) {
            if (self.state_->gameplayState == GameplayState::Paused)
                return {};
            self.state_->gameplayState = GameplayState::Paused;
        } else if (control == GameplayControl::Resume) {
            if (self.state_->gameplayState != GameplayState::Paused)
                return {};
            self.state_->gameplayState = GameplayState::Running;
        } else
            return core::unexpected(gameplayError("Unknown Gameplay control"));
    }
    self.state_->bumpGeneration();
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay control allocation failed"));
}

namespace detail {

auto GameplaySettlementAccess::schedulerSlots(GameplaySettlementBuffer& buffer) noexcept
    -> std::span<judgement::SettlementEvent> {
    if (buffer.state_ == nullptr)
        return {};
    return buffer.state_->slots;
}

auto GameplaySettlementAccess::sealedSettlement(GameplaySettlementBuffer& buffer,
                                                const judgement::ScheduledSettlement& scheduled)
    -> GameplaySealedSettlement {
    GameplaySealedSettlement sealed;
    sealed.run =
        GameplayRunKey{scheduled.request.context.sessionScope, scheduled.request.context.runEpoch};
    sealed.requestId = scheduled.request.requestId;
    sealed.commandOrdinal = scheduled.request.commandOrdinal;
    sealed.decisionOrdinal = scheduled.decisionOrdinal;
    sealed.outcome = project(buffer, scheduled.outcome);
    return sealed;
}

namespace {
[[nodiscard]] auto gameplaySealFault() -> core::Error {
    return {"host.rpa.settlement_faulted", "Gameplay settlement seal faulted"};
}
} // namespace

auto GameplaySettlementAccess::requestAdvanceSettlement(
    PlaybackSession& session, GameplayAdvanceRequest r, const ClockObservation& observation,
    std::int64_t now, GameplaySettlementBuffer& buffer,
    std::optional<GameplaySealedSettlement>* prefix)
    -> core::Result<GameplayAdvanceSettlementReply> try {
    if (auto guard = detail::CandidateAccess::gameplayWriteGuard(session); !guard)
        return core::unexpected(guard.error());
    SessionOperation operation{session.state_->operationActive};
    auto& state = *session.state_;
    if (!state.executionScheduler || !state.realtimeClock)
        return core::unexpected(gameplayError("Realtime session not started"));
    if (!state.executionContext ||
        internalContext(r.context) != internalContext(*state.executionContext))
        return core::unexpected(core::Error{"host.rpa.context_stale", "Advance context mismatch"});
    auto old = state.executionScheduler->poll(r.requestId);
    if (!old && old.error().code() == "host.rpa.request_retired")
        return core::unexpected(old.error());
    if (!old) {
        auto mapped = state.tailTransition && observation == state.tailTransition->eof
                          ? state.realtimeClock->sampleTail(now)
                          : state.sampleClock(observation, now);
        if (!mapped) {
            auto invalid = state.executionScheduler->clockValid(false);
            if (!invalid)
                return core::unexpected(invalid.error());
            auto synced = state.syncExecutionState();
            if (!synced)
                return core::unexpected(synced.error());
            return core::unexpected(mapped.error());
        }
        if (r.horizon.value != mapped->horizon || r.context.clockSegment != mapped->segment)
            return core::unexpected(
                gameplayError("Advance H must be derived from the coherent clock observation"));
    }
    std::optional<judgement::ScheduledSettlement> scheduled;
    auto result =
        state.executionScheduler->request({internalContext(r.context), r.requestId,
                                           r.commandOrdinal, judgement::Tick{r.horizon.value}},
                                          schedulerSlots(buffer), scheduled);
    const auto sealed =
        scheduled ? std::optional{sealedSettlement(buffer, *scheduled)} : std::nullopt;
    const bool sealFaulted = sealed && sealed->outcome.status == GameplayAdvanceStatus::Faulted;
    if (sealFaulted && state.gameplayState != GameplayState::Faulted) {
        state.gameplayState = GameplayState::Faulted;
        state.bumpGeneration();
    }
    if (prefix)
        *prefix = sealed;
    auto synced = state.syncExecutionState();
    if (!synced)
        return core::unexpected(synced.error());
    if (!result)
        return core::unexpected(detail::projectGameplayError(result.error()));
    if (sealFaulted)
        return core::unexpected(gameplaySealFault());
    if (!old && result->disposition == judgement::AdvanceDisposition::executed) {
        state.gameplayState = GameplayState::Running;
        state.bumpGeneration();
    }
    if (result->result && result->result->state == judgement::KernelSessionState::Faulted)
        state.gameplayState = GameplayState::Faulted;
    GameplayAdvanceSettlementReply reply;
    reply.decision = publicDecision(*result);
    reply.settlement = sealed;
    return reply;
} catch (...) {
    return core::unexpected(gameplayError("Advance settlement publication failed"));
}

auto GameplaySettlementAccess::captureSettlement(
    PlaybackSession& session, const GameplayCaptureDelivery& message,
    const ClockObservation& observation, std::int64_t now, GameplaySettlementBuffer& buffer,
    std::optional<GameplaySealedSettlement>* hostPrefix)
    -> core::Result<GameplayCaptureSettlementReply> try {
    if (auto guard = detail::CandidateAccess::gameplayWriteGuard(session); !guard)
        return core::unexpected(guard.error());
    SessionOperation operation{session.state_->operationActive};
    auto& state = *session.state_;
    if (!state.executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    if (!state.executionContext ||
        internalContext(message.context) != internalContext(*state.executionContext))
        return core::unexpected(core::Error{"host.rpa.context_stale", "Capture context mismatch"});
    const auto confirmed = state.executionScheduler->confirmedSequence();
    if (confirmed && message.deliverySequence <= *confirmed) {
        GameplayCaptureSettlementReply reply;
        return reply;
    }
    judgement::CaptureMessage value{internalContext(message.context), message.deliverySequence,
                                    judgement::CapturePrefix{judgement::Tick{0}}};
    if (const auto* b = std::get_if<GameplayClosedBatch>(&message.payload)) {
        judgement::ClosedCaptureBatch batch{judgement::Tick{b->originalTick.value},
                                            judgement::Tick{b->observedTick.value},
                                            b->batchId,
                                            b->fragmentIndex,
                                            b->fragmentCount,
                                            b->totalMembers,
                                            {},
                                            b->epochTerminated,
                                            b->pauseEpoch};
        if (state.compiledRealtime) {
            for (const auto& member : b->members) {
                auto input = canonicalOccurrence(member, state.compiledRealtime->configuration);
                if (!input)
                    return core::unexpected(input.error());
                batch.members.push_back(std::move(*input));
            }
        } else {
            const auto* content = detail::GameplayAccess::content(state.gameplayContent);
            if (content == nullptr)
                return core::unexpected(
                    gameplayError("Capture requires prepared gameplay content"));
            for (const auto& member : b->members) {
                auto input = canonicalOccurrence(member, content->configuration);
                if (!input)
                    return core::unexpected(input.error());
                batch.members.push_back(std::move(*input));
            }
        }
        value.payload = std::move(batch);
    } else if (const auto* prefix = std::get_if<GameplayCapturePrefix>(&message.payload))
        value.payload = judgement::CapturePrefix{judgement::Tick{prefix->exclusiveTick.value}};
    else {
        const auto end = std::get<GameplayEpochEnd>(message.payload);
        value.payload =
            judgement::EndRunEpoch{judgement::Tick{end.inclusiveTick.value}, end.pauseEpoch};
    }
    auto mapped = state.tailTransition && observation == state.tailTransition->eof
                      ? state.realtimeClock->sampleTail(now)
                      : state.sampleClock(observation, now);
    if (!mapped) {
        auto invalid = state.executionScheduler->clockValid(false);
        if (!invalid)
            return core::unexpected(invalid.error());
        auto synced = state.syncExecutionState();
        if (!synced)
            return core::unexpected(synced.error());
        return core::unexpected(mapped.error());
    }
    const auto proofTick = std::visit(
        [](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, judgement::ClosedCaptureBatch>)
                return payload.observedTick.value();
            else if constexpr (std::is_same_v<T, judgement::CapturePrefix>)
                return payload.exclusiveTick.value();
            else
                return payload.inclusiveTick.value();
        },
        value.payload);
    if (proofTick > mapped->observationTick) {
        auto revoked = state.executionScheduler->clockValid(false);
        if (!revoked)
            return core::unexpected(revoked.error());
        auto synced = state.syncExecutionState();
        if (!synced)
            return core::unexpected(synced.error());
        return core::unexpected(core::Error{"host.rpa.message_conflict",
                                            "Capture closure cannot cite a future observed Tick"});
    }
    std::optional<judgement::Tick> previousH;
    if (!state.compiledRealtime) {
        auto previous = state.gameplay->query();
        if (!previous)
            return core::unexpected(previous.error());
        previousH = previous->kernelView().lastAdvanceHorizon;
    }
    std::optional<judgement::ScheduledSettlement> scheduled;
    auto delivered = state.executionScheduler->deliver(value, schedulerSlots(buffer), scheduled);
    const auto sealed =
        scheduled ? std::optional{sealedSettlement(buffer, *scheduled)} : std::nullopt;
    const bool sealFaulted = sealed && sealed->outcome.status == GameplayAdvanceStatus::Faulted;
    if (sealFaulted && state.gameplayState != GameplayState::Faulted) {
        state.gameplayState = GameplayState::Faulted;
        state.bumpGeneration();
    }
    if (hostPrefix)
        *hostPrefix = sealed;
    auto synced = state.syncExecutionState();
    if (!synced)
        return core::unexpected(synced.error());
    if (!delivered)
        return core::unexpected(detail::projectGameplayError(delivered.error()));
    if (sealFaulted)
        return core::unexpected(gameplaySealFault());
    if (!state.compiledRealtime) {
        auto query = state.gameplay->query();
        if (query && query->kernelView().state == judgement::KernelSessionState::Faulted)
            state.gameplayState = GameplayState::Faulted;
        else if (query && query->kernelView().lastAdvanceHorizon != previousH)
            state.gameplayState = GameplayState::Running;
    } else if (scheduled) {
        state.gameplayState = GameplayState::Running;
    }
    state.bumpGeneration();
    GameplayCaptureSettlementReply reply;
    reply.settlement = sealed;
    return reply;
} catch (...) {
    return core::unexpected(gameplayError("Capture settlement publication failed"));
}

auto GameplaySettlementAccess::pauseSettlement(PlaybackSession& session, std::int64_t now,
                                               GameplaySettlementBuffer& buffer,
                                               std::optional<GameplayStepSettlement>* prefix)
    -> core::Result<GameplayPauseSettlementReply> try {
    auto& state = *session.state_;
    // This host-facing settlement entry runs inside the already-fenced host Pause step; the old
    // pauseExecutionStep grants the same one-shot mutation permission before entering the runtime.
    struct HostMutationPermission final {
        bool& value;
        bool previous;
        ~HostMutationPermission() {
            value = previous;
        }
    } permission{state.hostCommitAuthorized, state.hostCommitAuthorized};
    state.hostCommitAuthorized = true;
    if (auto guard = detail::CandidateAccess::gameplayWriteGuard(session); !guard)
        return core::unexpected(guard.error());
    if (state.compiledClockMapping && state.executionContext &&
        state.compiledClockMapping->run !=
            detail::RunKey{state.executionContext->sessionScope, state.executionContext->runEpoch})
        return core::unexpected(
            core::Error{"host.rpa.clock_invalid", "Pause clock mapping run differs"});
    if (!state.executionScheduler)
        return core::unexpected(gameplayError("Realtime session not started"));
    std::optional<judgement::AdvanceOutcome> outcome;
    auto result = state.executionScheduler->pause(schedulerSlots(buffer), outcome);
    GameplayPauseSettlementReply reply;
    if (outcome) {
        auto projected = project(buffer, *outcome);
        reply.settlement = GameplayStepSettlement{projected.run, projected};
    }
    const bool sealFaulted =
        reply.settlement && reply.settlement->outcome.status == GameplayAdvanceStatus::Faulted;
    if (sealFaulted && state.gameplayState != GameplayState::Faulted) {
        state.gameplayState = GameplayState::Faulted;
        state.bumpGeneration();
    }
    if (prefix)
        *prefix = reply.settlement;
    if (sealFaulted)
        result = core::unexpected(gameplaySealFault());
    if (result && state.tailTransition)
        result = state.realtimeClock->adoptTailPause(now);
    core::Result<void> synced;
    if (buffer.state_ != nullptr && buffer.state_->failNextPauseSyncForTest) {
        buffer.state_->failNextPauseSyncForTest = false;
        synced = core::unexpected(
            gameplayError("Injected Pause settlement state synchronization failure"));
    } else {
        synced = state.syncExecutionState();
    }
    if (reply.settlement && !synced) {
        markControlFault(reply.settlement->outcome);
        if (state.gameplayState != GameplayState::Faulted) {
            state.gameplayState = GameplayState::Faulted;
            state.bumpGeneration();
        }
        if (prefix)
            *prefix = reply.settlement;
    }
    if (reply.settlement && !result && !sealFaulted) {
        markControlFault(reply.settlement->outcome);
        if (state.gameplayState != GameplayState::Faulted) {
            state.gameplayState = GameplayState::Faulted;
            state.bumpGeneration();
        }
        if (prefix)
            *prefix = reply.settlement;
    }
    if (!result)
        return core::unexpected(std::move(result.error()));
    if (!synced)
        return core::unexpected(std::move(synced.error()));
    state.gameplayState = GameplayState::Paused;
    state.bumpGeneration();
    return reply;
} catch (...) {
    return core::unexpected(gameplayError("Pause settlement publication failed"));
}

auto GameplaySettlementAccess::resumeSettlement(
    PlaybackSession& session, const GameplayReconciliation& r, GameplayExecutionContext context,
    const ClockObservation& observation, std::int64_t now, bool applied,
    std::optional<std::int64_t> tailResumeAt, GameplaySettlementBuffer& buffer,
    std::optional<GameplayStepSettlement>* prefix)
    -> core::Result<GameplayResumeSettlementReply> try {
    auto& state = *session.state_;
    struct HostMutationPermission final {
        bool& value;
        bool previous;
        ~HostMutationPermission() {
            value = previous;
        }
    } permission{state.hostCommitAuthorized, state.hostCommitAuthorized};
    state.hostCommitAuthorized = true;
    if (auto guard = detail::CandidateAccess::gameplayWriteGuard(session); !guard)
        return core::unexpected(guard.error());
    SessionOperation operation{session.state_->operationActive};
    if (!state.executionScheduler || !state.realtimeClock)
        return core::unexpected(gameplayError("Realtime session not started"));
    judgement::RpaControlRecord value{judgement::RpaControlKind::resume,
                                      judgement::Tick{r.cutTick.value},
                                      r.controlOrdinal,
                                      r.pauseEpoch,
                                      r.finalTraceCut,
                                      {}};
    const auto* content = detail::GameplayAccess::content(state.gameplayContent);
    if (!state.compiledRealtime && content == nullptr)
        return core::unexpected(gameplayError("Resume requires prepared gameplay content"));
    bool failed = false;
    for (const auto& transition : r.trace) {
        auto input =
            state.compiledRealtime
                ? canonicalOccurrence(transition.occurrence, state.compiledRealtime->configuration)
                : canonicalOccurrence(transition.occurrence, content->configuration);
        if (!input) {
            failed = true;
            break;
        }
        // The compiled runtime consumes the canonical tick record, not the capture-route's
        // occurrence-local ordering metadata. Trace order remains explicit in the control record.
        if (state.compiledRealtime)
            input->key.sourceLocalPosition.reset();
        value.trace.push_back({transition.sequence, std::move(input->key)});
    }
    auto known = state.executionScheduler->resumeStatus(value, internalContext(context));
    auto synced = state.syncExecutionState();
    if (!synced)
        return core::unexpected(synced.error());
    if (!known)
        return core::unexpected(known.error());
    if (*known) {
        GameplayResumeSettlementReply reply;
        return reply;
    }
    if (state.gameplayState == GameplayState::ResumeAborted)
        return core::unexpected(
            core::Error{"host.rpa.resume_aborted", "Direct continuation has terminated"});
    std::optional<judgement::JudgementProjection> legacyCurrent;
    std::optional<judgement::runtime::ReplaySnapshot> runtimeSnapshot;
    if (state.compiledRealtime || judgement::detail::SessionAccess::runtimeMode(*state.gameplay)) {
        auto replay = judgement::detail::SessionAccess::replay(*state.gameplay);
        if (!replay)
            return core::unexpected(replay.error());
        runtimeSnapshot = std::move(*replay);
    } else {
        auto query = state.gameplay->query();
        if (!query)
            return core::unexpected(query.error());
        legacyCurrent = std::move(*query);
    }
    //  v3 runtime keeps no legacy RPA logical state: the scheduler/kernel own the paused flag and
    //  run identity, while legacy still verifies its logical cut/epoch/control ordinal here.
    const bool runtimeResume = !legacyCurrent || !legacyCurrent->kernelView().rpa;
    if (!state.executionContext || context.sessionScope != state.executionContext->sessionScope ||
        context.clockSegment <= state.executionContext->clockSegment)
        return core::unexpected(core::Error{"host.rpa.context_stale",
                                            "Resume context or paused control identity mismatch"});
    if (runtimeResume) {
        if (context.runEpoch != state.executionContext->runEpoch)
            return core::unexpected(core::Error{
                "host.rpa.context_stale", "Resume context or paused control identity mismatch"});
    } else if (context.runEpoch <= state.executionContext->runEpoch ||
               !legacyCurrent->kernelView().rpa->paused ||
               legacyCurrent->kernelView().rpa->cutTick != value.cutTick ||
               legacyCurrent->kernelView().rpa->pauseEpoch != value.pauseEpoch ||
               legacyCurrent->kernelView().rpa->nextControlOrdinal != value.controlOrdinal) {
        return core::unexpected(core::Error{"host.rpa.context_stale",
                                            "Resume context or paused control identity mismatch"});
    }
    std::optional<judgement::AdvanceOutcome> sealed;
    GameplayResumeSettlementReply reply;
    auto publish = [&] {
        if (sealed) {
            auto projected = project(buffer, *sealed);
            reply.settlement = GameplayStepSettlement{projected.run, projected};
            if (prefix)
                *prefix = reply.settlement;
        }
    };
    if (!applied || (!failed && value.trace.size() < value.finalTraceCut)) {
        auto result = state.executionScheduler->resume(value, internalContext(context), applied,
                                                       failed, schedulerSlots(buffer), sealed);
        publish();
        if (reply.settlement &&
            reply.settlement->outcome.status == GameplayAdvanceStatus::Faulted &&
            state.gameplayState != GameplayState::Faulted) {
            state.gameplayState = GameplayState::Faulted;
            state.bumpGeneration();
        }
        if (!result)
            return core::unexpected(result.error());
    } else {
        auto clock = [&]() -> core::Result<ClockTicks> {
            if (!state.tailTransition) {
                auto started =
                    state.realtimeClock->startSegment(context.clockSegment, observation, now);
                if (!started)
                    return started;
                if (state.compiledClockMapping)
                    return detail::sampleCompiledClock(
                        *state.compiledClockMapping,
                        detail::RunKey{context.sessionScope, context.runEpoch}, observation, now);
                return started;
            }
            if (observation != state.tailTransition->eof)
                return core::unexpected(
                    core::Error{"host.rpa.clock_invalid", "Tail EOF identity changed"});
            if (tailResumeAt && *tailResumeAt > now)
                return core::unexpected(
                    core::Error{"host.rpa.clock_invalid", "Tail resume action is in the future"});
            const auto minimum = legacyCurrent && legacyCurrent->kernelView().lastAdvanceHorizon
                                     ? std::optional<std::int64_t>{legacyCurrent->kernelView()
                                                                       .lastAdvanceHorizon->value()}
                                     : std::nullopt;
            auto resumed = state.realtimeClock->resumeTail(tailResumeAt.value_or(now),
                                                           context.clockSegment, minimum);
            if (!resumed)
                return core::unexpected(resumed.error());
            return state.realtimeClock->sampleTail(now);
        }();
        failed = failed || !clock || (clock && clock->observationTick <= r.cutTick.value);
        auto result = state.executionScheduler->resume(value, internalContext(context), applied,
                                                       failed, schedulerSlots(buffer), sealed);
        publish();
        if (reply.settlement &&
            reply.settlement->outcome.status == GameplayAdvanceStatus::Faulted &&
            state.gameplayState != GameplayState::Faulted) {
            state.gameplayState = GameplayState::Faulted;
            state.bumpGeneration();
        }
        if (!result) {
            if (result.error().code() != "host.rpa.control_pending") {
                const bool faulted =
                    runtimeSnapshot
                        ? runtimeSnapshot->state == judgement::runtime::AdvanceSessionState::faulted
                        : [&] {
                              auto q = state.gameplay->query();
                              return q && q->kernelView().state ==
                                              judgement::KernelSessionState::Faulted;
                          }();
                state.gameplayState =
                    faulted ? GameplayState::Faulted : GameplayState::ResumeAborted;
            }
            return core::unexpected(result.error());
        }
    }
    if (reply.settlement && reply.settlement->outcome.status == GameplayAdvanceStatus::Faulted) {
        state.executionScheduler->abortResume();
        if (state.gameplayState != GameplayState::Faulted) {
            state.gameplayState = GameplayState::Faulted;
            state.bumpGeneration();
        }
        state.bumpGeneration();
        return core::unexpected(gameplaySealFault());
    }
    if (state.compiledClockMapping)
        state.compiledClockMapping->run = detail::RunKey{context.sessionScope, context.runEpoch};
    state.executionContext = context;
    state.gameplayState = GameplayState::Running;
    state.bumpGeneration();
    return reply;
} catch (...) {
    if (applied && session.state_->executionScheduler) {
        session.state_->executionScheduler->abortResume();
        session.state_->gameplayState = GameplayState::ResumeAborted;
    }
    return core::unexpected(gameplayError("Resume settlement preparation failed"));
}

} // namespace detail

// Experimental functions forward to the build-only candidate implementation.
namespace experimental {
auto beginRealtimeGameplay(PlaybackSession& session, SchedulingProfile profile,
                           ClockMappingConfiguration mapping, GameplayExecutionContext context,
                           std::string monotonicDomain) -> core::Result<void> {
    return detail::CandidateAccess::beginRealtimeGameplay(session, profile, mapping, context,
                                                          std::move(monotonicDomain));
}
auto beginRealtimeTail(PlaybackSession& session, const ClockObservation& eof,
                       std::uint64_t tailSegment, TailProfile profile, std::int64_t nowMonotonicUs)
    -> core::Result<TailClockTransition> {
    return detail::CandidateAccess::beginRealtimeTail(session, eof, tailSegment, profile,
                                                      nowMonotonicUs);
}
auto deliverGameplayCapture(PlaybackSession& session, const GameplayCaptureDelivery& delivery,
                            const ClockObservation& clock, std::int64_t monotonicNowUs)
    -> core::Result<void> {
    return detail::CandidateAccess::deliverGameplayCapture(session, delivery, clock,
                                                           monotonicNowUs);
}
auto requestGameplayAdvance(PlaybackSession& session, GameplayAdvanceRequest request,
                            const ClockObservation& clock, std::int64_t nowMonotonicUs)
    -> core::Result<GameplayAdvanceDecision> {
    return detail::CandidateAccess::requestGameplayAdvance(session, std::move(request), clock,
                                                           nowMonotonicUs);
}
auto requestGameplayAdvanceSettlement(PlaybackSession& session, GameplayAdvanceRequest request,
                                      const ClockObservation& clock, std::int64_t nowMonotonicUs,
                                      GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceSettlementReply> {
    return detail::GameplaySettlementAccess::requestAdvanceSettlement(
        session, std::move(request), clock, nowMonotonicUs, buffer);
}
auto captureGameplayDelivery(PlaybackSession& session, const GameplayCaptureDelivery& delivery,
                             const ClockObservation& clock, std::int64_t nowMonotonicUs,
                             GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayCaptureSettlementReply> {
    return detail::GameplaySettlementAccess::captureSettlement(session, delivery, clock,
                                                               nowMonotonicUs, buffer);
}
auto pauseRealtimeGameplaySettlement(PlaybackSession& session, std::int64_t nowMonotonicUs,
                                     GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayPauseSettlementReply> {
    return detail::GameplaySettlementAccess::pauseSettlement(session, nowMonotonicUs, buffer);
}
auto resumeRealtimeGameplaySettlement(
    PlaybackSession& session, const GameplayReconciliation& reconciliation,
    GameplayExecutionContext context, const ClockObservation& clock, std::int64_t nowMonotonicUs,
    bool finalRouteApplied, std::optional<std::int64_t> tailResumeAt,
    GameplaySettlementBuffer& buffer) -> core::Result<GameplayResumeSettlementReply> {
    return detail::GameplaySettlementAccess::resumeSettlement(
        session, reconciliation, context, clock, nowMonotonicUs, finalRouteApplied, tailResumeAt,
        buffer);
}
auto queryGameplayAdvance(const PlaybackSession& session, std::uint64_t requestId)
    -> core::Result<GameplayAdvanceDecision> {
    return detail::CandidateAccess::queryGameplayAdvance(session, requestId);
}
auto retireGameplayAdvance(PlaybackSession& session, std::uint64_t requestId)
    -> core::Result<void> {
    return detail::CandidateAccess::retireGameplayAdvance(session, requestId);
}
auto acceptGameplayControl(PlaybackSession& session, GameplayExecutionContext context,
                           std::uint64_t commandOrdinal) -> core::Result<void> {
    return detail::CandidateAccess::acceptGameplayControl(session, context, commandOrdinal);
}
auto pauseRealtimeGameplay(PlaybackSession& session, std::int64_t nowMonotonicUs)
    -> core::Result<void> {
    return detail::CandidateAccess::pauseRealtimeGameplay(session, nowMonotonicUs);
}
auto resumeRealtimeGameplay(PlaybackSession& session, const GameplayReconciliation& reconciliation,
                            GameplayExecutionContext context, const ClockObservation& clock,
                            std::int64_t nowMonotonicUs, bool finalRouteApplied,
                            std::optional<std::int64_t> tailResumeAt) -> core::Result<void> {
    return detail::CandidateAccess::resumeRealtimeGameplay(
        session, reconciliation, context, clock, nowMonotonicUs, finalRouteApplied, tailResumeAt);
}
auto gameplayExecutionLag(const PlaybackSession& session, GameplayTick clockHorizon)
    -> core::Result<GameplayExecutionLag> {
    return detail::CandidateAccess::gameplayExecutionLag(session, clockHorizon);
}
auto controlGameplay(PlaybackSession& session, GameplayControl control) -> core::Result<void> {
    return detail::CandidateAccess::controlGameplay(session, control);
}
} // namespace experimental
#endif
} // namespace cuexis::playback
