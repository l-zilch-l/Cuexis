#include "playback_candidate_access.hpp"
// Execution-host coordination entry points defined in the experimental cuexis_playback library.
// Compiled only by the candidate source table.

#include <cuexis/playback/execution_host_access.hpp>

#include "playback_session_gameplay_hooks.hpp"
#include "playback_settlement_internal.hpp"

namespace cuexis::playback::detail {

auto ExecutionHostAccess::enterExecutionFence(PlaybackSession& session,
                                              const PresentationCandidateInput& input)
    -> core::Result<ExecutionFence> {
    return detail::CandidateAccess::enterExecutionFence(session, input);
}
auto ExecutionHostAccess::enterExecutionFence(PlaybackSession& session, const ControlReceipt& proof)
    -> core::Result<ExecutionFence> {
    return detail::CandidateAccess::enterExecutionFence(session, proof);
}
auto ExecutionHostAccess::commitExecutionCandidate(PlaybackSession& session,
                                                   PreparedPlayback&& prepared,
                                                   ExecutionFence fence,
                                                   const ControlReceipt& ready)
    -> core::Result<void> {
    return detail::CandidateAccess::commitExecutionCandidate(session, std::move(prepared), fence,
                                                             ready);
}
auto ExecutionHostAccess::releaseExecutionFence(PlaybackSession& session, ExecutionFence fence,
                                                const ControlReceipt& confirmed)
    -> core::Result<void> {
    return detail::CandidateAccess::releaseExecutionFence(session, fence, confirmed);
}
auto ExecutionHostAccess::executionFence(const PlaybackSession& session)
    -> core::Result<ExecutionFence> {
    return detail::CandidateAccess::executionFence(session);
}
auto ExecutionHostAccess::completeExecutionClose(PlaybackSession& session, ExecutionFence fence,
                                                 const ControlReceipt& proof)
    -> core::Result<void> {
    return detail::CandidateAccess::completeExecutionClose(session, fence, proof);
}
auto ExecutionHostAccess::validateExecutionControlBinding(const PlaybackSession& session,
                                                          const StepRequest& request)
    -> core::Result<void> {
    return detail::CandidateAccess::validateExecutionControlBinding(session, request);
}
auto ExecutionHostAccess::validateExecutionControlProof(const PlaybackSession& session,
                                                        const StepRequest& request,
                                                        const ControlReceipt& proof)
    -> core::Result<void> {
    return detail::CandidateAccess::validateExecutionControlProof(session, request, proof);
}
auto ExecutionHostAccess::validateExecutionFrameContext(const PlaybackSession& session,
                                                        const HostContext& context)
    -> core::Result<void> {
    return detail::CandidateAccess::validateExecutionFrameContext(session, context);
}
auto ExecutionHostAccess::acceptExecutionControl(PlaybackSession& session,
                                                 const ControlRequest& request)
    -> core::Result<std::uint64_t> {
    return detail::CandidateAccess::acceptExecutionControl(session, request);
}
auto ExecutionHostAccess::executionOwnerState(const PlaybackSession& session)
    -> core::Result<ExecutionOwnerState> {
    return detail::CandidateAccess::executionOwnerState(session);
}
auto ExecutionHostAccess::executionStepEffects(const PlaybackSession& session)
    -> core::Result<StepEffects> {
    return detail::CandidateAccess::executionStepEffects(session);
}
auto ExecutionHostAccess::executionAdvanceRetention(const PlaybackSession& session,
                                                    GameplayExecutionContext& identityContext,
                                                    std::optional<std::uint64_t>& lastAcceptedId,
                                                    std::optional<std::uint64_t>& reclaimedThrough)
    -> core::Result<void> {
    return detail::CandidateAccess::executionAdvanceRetention(session, identityContext,
                                                              lastAcceptedId, reclaimedThrough);
}
auto ExecutionHostAccess::retireExecutionStep(PlaybackSession& session, const StepRequest& request,
                                              const ControlReceipt& proof) -> core::Result<void> {
    return detail::CandidateAccess::retireExecutionStep(session, request, proof);
}
auto ExecutionHostAccess::pauseExecutionStep(PlaybackSession& session, const StepRequest& request,
                                             std::int64_t now) -> core::Result<void> {
    return detail::CandidateAccess::pauseExecutionStep(session, request, now);
}
auto ExecutionHostAccess::resumeExecutionStep(PlaybackSession& session, const StepRequest& request,
                                              const GameplayReconciliation& reconciliation,
                                              GameplayExecutionContext context,
                                              const ClockObservation& clock, std::int64_t now,
                                              const StepReceipt* routeReceipt)
    -> core::Result<void> {
    return detail::CandidateAccess::resumeExecutionStep(session, request, reconciliation, context,
                                                        clock, now, routeReceipt);
}
auto ExecutionHostAccess::resetPreparedRealtimeRun(
    PlaybackSession& session, const StepRequest& request, const ControlReceipt& proof,
    const SchedulingProfile& profile, const std::string& domain) -> core::Result<void> try {
    if (auto valid =
            detail::CandidateAccess::validateExecutionControlProof(session, request, proof);
        !valid)
        return valid;
    auto& s = *session.state_;
    const auto& next = request.target.nextContext;
    if (s.operationActive || !s.hostFence || !controlReadyForCommit(proof) ||
        // The existing owner fence/activate sequence also supports a discontinuity without
        // a replay. Only this internal command can reset a compiled run from prepared content.
        proof.request.kind != ControlKind::seek || request.key.phase != StepPhase::softwareCommit ||
        request.target.archiveIdentity || request.target.replaySourceIdentity ||
        request.target.seekHorizon || request.target.seekCompleteRecords ||
        request.target.seekPartialHorizon || !s.compiledRealtime || !s.executionContext ||
        !s.executionScheduler || !s.executionMapping || !s.compiledClockMapping || !next)
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "Prepared Retry is not ready"});
    auto expected = proof.request.context;
    if (expected.runEpoch == UINT64_MAX || expected.clockSegment == UINT64_MAX ||
        s.gameplayBindingGeneration == UINT64_MAX)
        return core::unexpected(
            core::Error{"host.rpa.capacity_exceeded", "Retry identity exhausted"});
    ++expected.runEpoch;
    ++expected.clockSegment;
    if (*next != expected || !profile.retainedMessageCapacity ||
        *profile.retainedMessageCapacity > SIZE_MAX)
        return core::unexpected(
            core::Error{"host.rpa.context_stale", "Invalid prepared Retry target"});

    SessionOperation operation{s.operationActive};
    const GameplayExecutionContext context{next->sessionScope, next->clockSegment, next->runEpoch};
    const judgement::RunKey run{next->sessionScope, next->runEpoch};
    const auto& prepared = s.compiledRealtime->prepared;
    auto owner = GameplaySettlementAccess::makePreparedOwner(prepared, run);
    if (!owner)
        return core::unexpected(std::move(owner.error()));
    auto clock = RealtimeClock::create(profile, *s.executionMapping, domain, next->clockSegment);
    if (!clock)
        return core::unexpected(std::move(clock.error()));
    const auto close = prepared.records().latePolicy.windowCloseThreshold.measuredValue()->value();
    auto scheduler = judgement::ExecutionScheduler::create(
        **owner, internalContext(context), judgement::TickSpan{close},
        static_cast<std::size_t>(*profile.retainedMessageCapacity),
        proof.request.commandOrdinal + 1, s.hostDecision,
        s.executionScheduler->retentionProgress().lastAcceptedId);
    if (!scheduler)
        return core::unexpected(std::move(scheduler.error()));
    auto replacement = std::make_unique<judgement::ExecutionScheduler>(std::move(*scheduler));
    auto projectionScope =
        s.compiledProjectionHistory ? std::make_shared<const std::uint8_t>(0) : nullptr;
    auto mutation = internal::presentation::Mutation::reserve(s.presentationClock);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    const RuntimeFrame frame{0.0, 0.0, next->clockSegment};
    if (s.runtimeSession) {
        auto updated = s.runtimeSession->updateGameplay(runtimeFrame(frame), {}, false);
        if (!updated)
            return updated;
    }

    s.executionScheduler = std::move(replacement);
    s.gameplay = std::move(*owner);
    s.executionContext = context;
    s.realtimeClock = std::move(*clock);
    s.compiledClockMapping->run = {run.sessionScope, run.runEpoch};
    s.tailTransition.reset();
    s.pendingRetiredRequestFloor.reset();
    s.bumpGameplayBindingGeneration();
    s.gameplayState = GameplayState::Prepared;
    s.gameplayReceipt.reset();
    s.gameplayProjection = {};
    s.gameplayWrites.clear();
    if (s.compiledProjectionHistory) {
        auto& history = *s.compiledProjectionHistory;
        history.run = run;
        history.scope = std::move(projectionScope);
        history.written = 0;
        history.mayProject = true;
    }
    s.lastFrame = frame;
    CommittedPresentationState descriptor;
    descriptor.source = internal::presentation::Source::Restore;
    descriptor.frame = frame;
    descriptor.activationRevision = mutation->version();
    s.publishPresentation(*mutation, descriptor);
    s.bumpGeneration();
    return {};
} catch (...) {
    return core::unexpected(core::Error{"host.rpa.capacity_exceeded", "Prepared Retry failed"});
}
auto ExecutionHostAccess::seekExecutionStep(
    PlaybackSession& session, const StepRequest& request, const ControlReceipt& proof,
    const GameplayReplay& archive, GameplayTick horizon, const GameplayReplayCut& cut,
    std::span<const GameplayCheckpoint> checkpoints, GameplayPresentationTick tick,
    const RuntimeFrame& frame, SchedulingProfile profile, ClockMappingConfiguration mapping,
    const std::string& domain) -> core::Result<void> {
    return detail::CandidateAccess::seekExecutionStep(session, request, proof, archive, horizon,
                                                      cut, checkpoints, tick, frame, profile,
                                                      mapping, domain);
}

auto ExecutionHostAccess::requestAdvanceSettlement(PlaybackSession& session,
                                                   GameplayAdvanceRequest request,
                                                   const ClockObservation& clock, std::int64_t now,
                                                   GameplaySettlementBuffer& buffer,
                                                   std::optional<GameplaySealedSettlement>& prefix)
    -> core::Result<GameplayAdvanceSettlementReply> {
    prefix.reset();
    return GameplaySettlementAccess::requestAdvanceSettlement(session, request, clock, now, buffer,
                                                              &prefix);
}
auto ExecutionHostAccess::captureSettlement(PlaybackSession& session,
                                            const GameplayCaptureDelivery& delivery,
                                            const ClockObservation& clock, std::int64_t now,
                                            GameplaySettlementBuffer& buffer,
                                            std::optional<GameplaySealedSettlement>& prefix)
    -> core::Result<GameplayCaptureSettlementReply> {
    prefix.reset();
    return GameplaySettlementAccess::captureSettlement(session, delivery, clock, now, buffer,
                                                       &prefix);
}
auto ExecutionHostAccess::pauseSettlement(PlaybackSession& session, std::int64_t now,
                                          GameplaySettlementBuffer& buffer,
                                          std::optional<GameplayStepSettlement>& prefix)
    -> core::Result<GameplayPauseSettlementReply> {
    prefix.reset();
    return GameplaySettlementAccess::pauseSettlement(session, now, buffer, &prefix);
}
auto ExecutionHostAccess::resumeSettlement(
    PlaybackSession& session, const GameplayReconciliation& reconciliation,
    GameplayExecutionContext context, const ClockObservation& clock, std::int64_t now, bool applied,
    std::optional<std::int64_t> tailResumeAt, GameplaySettlementBuffer& buffer,
    std::optional<GameplayStepSettlement>& prefix) -> core::Result<GameplayResumeSettlementReply> {
    prefix.reset();
    return GameplaySettlementAccess::resumeSettlement(session, reconciliation, context, clock, now,
                                                      applied, tailResumeAt, buffer, &prefix);
}

} // namespace cuexis::playback::detail
