#pragma once

// Internal state and the build-only seam of the v3 Playback settlement buffer.
//
// The public header owns the value types and the two facade entries; this header owns the private
// buffer state, the explicit enum/scalar projections from the judgement values onto the Playback
// values, and the one access struct the facades and the tests share. It is not installed and it is
// not part of the SDK surface: the private construction, the slot span and the kernel handle never
// leave the Playback library except as the fixed-size public values above.
//
// The projection entry points below are the only post-seal mapping path. They copy scalars,
// optionals and enumerations only: no string or vector is copied, no error is constructed and no
// layout is reinterpreted, so they stay `noexcept` and allocation-free after the seal.

#include "playback_session_internal.hpp"

#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/judgement_session_runtime.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace cuexis::playback::detail {

[[nodiscard]] inline auto toPlaybackStatus(judgement::AdvanceStatus status) noexcept
    -> GameplayAdvanceStatus {
    switch (status) {
    case judgement::AdvanceStatus::ongoing:
        return GameplayAdvanceStatus::Ongoing;
    case judgement::AdvanceStatus::completed:
        return GameplayAdvanceStatus::Completed;
    case judgement::AdvanceStatus::faulted:
        return GameplayAdvanceStatus::Faulted;
    }
    return GameplayAdvanceStatus::Faulted;
}

inline auto markControlFault(GameplayAdvanceOutcome& outcome) noexcept -> void {
    if (outcome.status == GameplayAdvanceStatus::Faulted)
        return;
    outcome.status = GameplayAdvanceStatus::Faulted;
    outcome.fault = {GameplayAdvanceFaultStage::Control, GameplayAdvanceFaultReason::Invariant};
    outcome.score.reset();
}

[[nodiscard]] inline auto toPlaybackFaultStage(judgement::AdvanceFaultStage stage) noexcept
    -> GameplayAdvanceFaultStage {
    switch (stage) {
    case judgement::AdvanceFaultStage::none:
        return GameplayAdvanceFaultStage::None;
    case judgement::AdvanceFaultStage::kernel:
        return GameplayAdvanceFaultStage::Kernel;
    case judgement::AdvanceFaultStage::fold:
        return GameplayAdvanceFaultStage::Fold;
    case judgement::AdvanceFaultStage::control:
        return GameplayAdvanceFaultStage::Control;
    }
    return GameplayAdvanceFaultStage::None;
}

[[nodiscard]] inline auto toPlaybackFaultReason(judgement::AdvanceFaultReason reason) noexcept
    -> GameplayAdvanceFaultReason {
    switch (reason) {
    case judgement::AdvanceFaultReason::none:
        return GameplayAdvanceFaultReason::None;
    case judgement::AdvanceFaultReason::resource:
        return GameplayAdvanceFaultReason::Resource;
    case judgement::AdvanceFaultReason::arithmetic:
        return GameplayAdvanceFaultReason::Arithmetic;
    case judgement::AdvanceFaultReason::invariant:
        return GameplayAdvanceFaultReason::Invariant;
    }
    return GameplayAdvanceFaultReason::None;
}

[[nodiscard]] inline auto toPlaybackOutcome(judgement::Outcome outcome) noexcept
    -> GameplayOutcome {
    switch (outcome) {
    case judgement::Outcome::hit:
        return GameplayOutcome::Hit;
    case judgement::Outcome::miss:
        return GameplayOutcome::Miss;
    }
    return GameplayOutcome::Miss;
}

[[nodiscard]] inline auto toPlaybackDirection(judgement::TimingDirection direction) noexcept
    -> GameplayTimingDirection {
    switch (direction) {
    case judgement::TimingDirection::early:
        return GameplayTimingDirection::Early;
    case judgement::TimingDirection::exact:
        return GameplayTimingDirection::Exact;
    case judgement::TimingDirection::late:
        return GameplayTimingDirection::Late;
    }
    return GameplayTimingDirection::Late;
}

[[nodiscard]] inline auto toPlaybackPhase(judgement::PhaseKind phase) noexcept -> GameplayPhase {
    switch (phase) {
    case judgement::PhaseKind::tap:
        return GameplayPhase::Tap;
    case judgement::PhaseKind::head:
        return GameplayPhase::Head;
    case judgement::PhaseKind::body:
        return GameplayPhase::Body;
    case judgement::PhaseKind::tail:
        return GameplayPhase::Tail;
    }
    return GameplayPhase::Tap;
}

// One sealed fact projected by value. Used by both the post-seal `at()` reader and the projection
// window, so the two cannot drift apart.
[[nodiscard]] inline auto toPlaybackEvent(const judgement::SettlementEvent& event) noexcept
    -> GameplaySettlementEvent {
    GameplaySettlementEvent projected;
    projected.tick = GameplayTick{event.tick.value()};
    projected.phaseIndex = event.phaseIndex;
    projected.gradeIndex = event.gradeIndex;
    projected.outcome = toPlaybackOutcome(event.outcome);
    if (event.error) {
        projected.error = event.error->value();
    }
    if (event.direction) {
        projected.direction = toPlaybackDirection(*event.direction);
    }
    return projected;
}

// The owning dictionary entry of one runtime phase: five identity strings, the emission path steps
// and the phase kind. This runs once, before the run starts; it is never called after the seal.
[[nodiscard]] inline auto toPlaybackRequirement(const judgement::RequirementIdentity& identity)
    -> GameplayRequirementRef {
    GameplayRequirementRef projected;
    projected.chartEntryId = identity.chartEntryId;
    projected.invocationId = identity.invocationId;
    projected.moduleId = identity.moduleId;
    projected.exportId = identity.exportId;
    projected.requirementLocalId = identity.requirementLocalId;
    projected.emissionPath.reserve(identity.emissionPath.size());
    for (const auto& step : identity.emissionPath) {
        projected.emissionPath.push_back(
            GameplayRequirementRef::PathStep{step.nodeId, step.repeatIndex});
    }
    return projected;
}

// The shared pre-check shape of the facade: one stable code, one stable reason and the contract's
// field path. It is only reachable before the seal, where allocating a diagnostic is allowed, and
// it is inline so the build-only seam stays callable from the test units without being exported.
inline auto settlementError(std::string code, std::string reason, std::string path,
                            std::string message) -> core::Error {
    return core::Error{std::move(code), std::move(message)}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", std::move(path));
}

inline auto ownerRejection(std::string reason, std::string message) -> core::Error {
    return settlementError("session.mutation_rejected", std::move(reason), "/session/owner",
                           std::move(message));
}

inline auto stateRejection(std::string reason, std::string message) -> core::Error {
    return settlementError("session.mutation_rejected", std::move(reason), "/session/state",
                           std::move(message));
}

inline auto runRejection(std::string message) -> core::Error {
    return settlementError("session.mutation_rejected", "run_mismatch", "/run", std::move(message));
}

inline auto bufferRejection(std::string reason, std::string message) -> core::Error {
    return settlementError("playback.gameplay.invalid", std::move(reason), "/buffer",
                           std::move(message));
}

// The private state of one owning settlement buffer. The dictionary and the slots are allocated in
// `prepareBuffer` (before the seal); a successful projection only rewrites `written` and copies
// fixed-size values out of the slots.
struct GameplaySettlementBufferState final {
    // The session that minted this buffer; another session refuses it without touching a kernel.
    std::uint64_t sessionToken{};
    // The bind incarnation; an unload/rebind with equal run and prepared identity is stale.
    std::uint64_t bindingGeneration{};
    GameplayRunKey run{};
    // The prepared identity of the bound run. The buffer is only usable for this exact prepared.
    std::string preparedIdentity;
    // The exact settlement slot count P of the bound run.
    std::size_t capacity{};
    // The number of slots the last successful call filled. Only the projection writes it.
    std::size_t written{};
    std::vector<judgement::SettlementEvent> slots;
    GameplaySettlementDictionary dictionary;
    bool failNextPauseSyncForTest{};
};

// The private binding shared by the one facade `advance` implementation and the later T-14
// start/capture/control/Stop paths. The pointers are borrowed for the duration of one already
// validated owner operation; the JudgementSession owns the sole kernel and the prepared run. This
// struct does not copy or otherwise create a second kernel.
struct GameplaySettlementBinding final {
    judgement::JudgementSession* session{};
    GameplaySettlementBufferState* buffer{};
    judgement::RunKey run{};
};

struct GameplaySettlementAccess final {
    // Build-only one-shot fault injection for the post-seal Pause state-sync failure vector.
    static void injectPauseSyncFailureForTest(GameplaySettlementBuffer& buffer) noexcept {
        if (buffer.state_ != nullptr)
            buffer.state_->failNextPauseSyncForTest = true;
    }

    // Build the sole v3 owner before publishing it. The compiled-content prepare branch can
    // store this owner in the candidate and let commit move it into the active session.
    [[nodiscard]] static auto
    makePreparedOwner(const judgement::runtime::PreparedGameplay& prepared, judgement::RunKey run)
        -> core::Result<std::unique_ptr<judgement::JudgementSession>> try {
        const auto records = prepared.records();
        // A legacy content cannot feed the v3 kernel: it has no normalized score and it carries a
        // ruleset the v3 session refuses.
        if (records.ruleset != nullptr) {
            return core::unexpected(settlementError("playback.gameplay.invalid", "legacy_ruleset",
                                                    "/session/ruleset",
                                                    "a legacy ruleset cannot bind a v3 run"));
        }
        if (records.normalizedScore == nullptr) {
            return core::unexpected(
                settlementError("playback.gameplay.invalid", "v3_score_missing", "/score",
                                "the prepared run carries no normalized score"));
        }
        auto owner = judgement::JudgementSession::create();
        if (!owner) {
            return core::unexpected(std::move(owner.error()));
        }
        const auto configuration = judgement::runtime::SessionConfiguration{
            records.timebase,
            records.latePolicy,
            prepared.identityDeclarations(),
            {},
            std::string{records.executionProfile},
            {},
            {},
            std::nullopt,
        };
        if (auto configured = owner->configure(configuration); !configured) {
            return core::unexpected(std::move(configured.error()));
        }
        if (auto bound = owner->prepare(prepared, run); !bound) {
            return core::unexpected(std::move(bound.error()));
        }
        return std::make_unique<judgement::JudgementSession>(std::move(*owner));
    } catch (...) {
        return core::unexpected(gameplayError("Gameplay session binding allocation failed"));
    }

    // Binds one owning v3 prepared run to the session. This is the slice's test seam and the
    // integration point of the v3 prepare path; it does not publish any public entry of its own.
    // It is inline only so the build-only seam links in a shared test executable; the library
    // will own the only production caller.
    [[nodiscard]] static auto attach(PlaybackSession& session,
                                     judgement::runtime::PreparedGameplay prepared,
                                     judgement::RunKey run) -> core::Result<void> try {
        auto& state = *session.state_;
        if (!state.ownerThread.isCurrent()) {
            return core::unexpected(ownerError("gameplay_settlement_attach"));
        }
        if (state.operationActive) {
            return core::unexpected(reentryError("gameplay_settlement_attach"));
        }
        // One mode per run: the same JudgementSession owns either the legacy Fold run or the v3
        // advance kernel. Never replace a live owner; unloadContent clears the content-scoped v3
        // owner before a later attach.
        if (state.gameplayContent.valid() || state.gameplay) {
            return core::unexpected(gameplayError("a Gameplay session already owns this run"));
        }
        auto owner = makePreparedOwner(prepared, run);
        if (!owner) {
            return core::unexpected(std::move(owner.error()));
        }
        state.gameplay = std::move(*owner);
        // The bound JudgementSession is the sole owner of the prepared run and kernel. There is no
        // second prepared/kernel copy in PlaybackSession::State.
        // A successful content/run bind changes only the settlement binding identity; ordinary
        // session generation changes leave buffers from this bind usable.
        state.bumpGameplayBindingGeneration();
        state.bumpGeneration();
        return {};
    } catch (...) {
        return core::unexpected(gameplayError("Gameplay session binding allocation failed"));
    }

    // Test-only: the single session that owns the sole v3 kernel. Production callers use bindings
    // and never hold a kernel pointer. A legacy gameplay content is not a v3 settlement owner.
    [[nodiscard]] static auto sessionForTest(PlaybackSession& session) noexcept
        -> judgement::JudgementSession* {
        if (!session.state_ || !session.state_->gameplay ||
            session.state_->gameplayContent.valid()) {
            return nullptr;
        }
        return session.state_->gameplay.get();
    }
    [[nodiscard]] static auto sessionForTest(const PlaybackSession& session) noexcept
        -> const judgement::JudgementSession* {
        if (!session.state_ || !session.state_->gameplay ||
            session.state_->gameplayContent.valid()) {
            return nullptr;
        }
        return session.state_->gameplay.get();
    }

    // Test-only: the private binding values of one live buffer. Production never calls it; it
    // exists so the contract tests can drive the capacity and prepared-identity pre-checks without
    // inventing a second prepared run or a second session.
    [[nodiscard]] static auto stateForTest(GameplaySettlementBuffer& buffer) noexcept
        -> GameplaySettlementBufferState& {
        return *buffer.state_;
    }

    // The one production validator used by advance and by T-14's later start/capture/control/Stop
    // paths. It validates the owning session, the prepared kernel binding and the buffer binding
    // before any input, kernel, slot or result state can change. The returned pointers borrow the
    // live session state; callers must use them on the same owner thread before the session state
    // is replaced.
    [[nodiscard]] static auto validateBinding(PlaybackSession& session, GameplayRunKey run,
                                              GameplaySettlementBuffer& buffer)
        -> core::Result<GameplaySettlementBinding>;

    // Allocates the owning dictionary, the kernel slots and the binding values. Every allocation
    // and every string copy happens here, before the run starts; a failure leaves the run intact.
    [[nodiscard]] static auto prepareBuffer(const PlaybackSession& session)
        -> core::Result<GameplaySettlementBuffer>;

    // The production run entry behind the facade: pre-checks the session, the run and the buffer,
    // runs the kernel transaction, maps its summary onto the value contract and projects it.
    [[nodiscard]] static auto advance(PlaybackSession& session, GameplayTick horizon,
                                      GameplayRunKey run, GameplaySettlementBuffer& buffer)
        -> core::Result<GameplayAdvanceOutcome>;

    // The Stop pre-check behind the facade: reads the bound run and the kernel's accepted ingress
    // cursor with the same owner/state checks as `advance` and changes nothing.
    [[nodiscard]] static auto queryStopCut(const PlaybackSession& session)
        -> core::Result<GameplayStopCutQuery>;

    // The production Stop entry behind the facade: validates the same binding, performs the
    // kernel Stop transaction with the caller's real upper bound and projects only the sealed
    // prefix. A stale upper bound is reported by the kernel before it closes receive.
    [[nodiscard]] static auto advanceStopCut(PlaybackSession& session, const GameplayStopCut& cut,
                                             GameplaySettlementBuffer& buffer)
        -> core::Result<GameplayAdvanceOutcome>;

    // The scheduler bridge used by the realtime settlement entries: the owning buffer's slots are
    // borrowed for one owner-thread scheduler call, and the sealed ScheduledSettlement is projected
    // through the same post-seal path as ordinary advance.
    [[nodiscard]] static auto schedulerSlots(GameplaySettlementBuffer& buffer) noexcept
        -> std::span<judgement::SettlementEvent>;
    [[nodiscard]] static auto sealedSettlement(GameplaySettlementBuffer& buffer,
                                               const judgement::ScheduledSettlement& scheduled)
        -> GameplaySealedSettlement;
    [[nodiscard]] static auto
    requestAdvanceSettlement(PlaybackSession& session, GameplayAdvanceRequest request,
                             const ClockObservation& observation, std::int64_t now,
                             GameplaySettlementBuffer& buffer,
                             std::optional<GameplaySealedSettlement>* prefix = nullptr)
        -> core::Result<GameplayAdvanceSettlementReply>;
    //  Capture delivery can unblock a Waiting request: the v3 deliver overload fills the sealed
    //  settlement slot from the scheduler's own request identity.
    [[nodiscard]] static auto
    captureSettlement(PlaybackSession& session, const GameplayCaptureDelivery& message,
                      const ClockObservation& observation, std::int64_t now,
                      GameplaySettlementBuffer& buffer,
                      std::optional<GameplaySealedSettlement>* prefix = nullptr)
        -> core::Result<GameplayCaptureSettlementReply>;
    //  Pause seals exactly through the scheduler cut; the owner binds the StepKey.
    [[nodiscard]] static auto
    pauseSettlement(PlaybackSession& session, std::int64_t now, GameplaySettlementBuffer& buffer,
                    std::optional<GameplayStepSettlement>* prefix = nullptr)
        -> core::Result<GameplayPauseSettlementReply>;
    //  Resume submits the already-proven trace, seals at the same cut and projects the sealed
    //  prefix. Legacy keeps its old controlRpa path; only the v3 runtime branch consumes slots.
    [[nodiscard]] static auto
    resumeSettlement(PlaybackSession& session, const GameplayReconciliation& reconciliation,
                     GameplayExecutionContext context, const ClockObservation& observation,
                     std::int64_t now, bool finalRouteApplied,
                     std::optional<std::int64_t> tailResumeAt, GameplaySettlementBuffer& buffer,
                     std::optional<GameplayStepSettlement>* prefix = nullptr)
        -> core::Result<GameplayResumeSettlementReply>;

    // The only post-seal projection entry: `noexcept`, allocation-free, no dictionary copy. The
    // `written` clamp is defensive; the kernel never reports more slots than the capacity. This is
    // inline so the private, non-exported test seam remains callable by both static and shared test
    // executables; it is still the same single projection implementation used by the library.
    [[nodiscard]] static auto project(GameplaySettlementBuffer& buffer,
                                      const judgement::AdvanceOutcome& outcome) noexcept
        -> GameplayAdvanceOutcome {
        auto* state = buffer.state_.get();
        if (state == nullptr) {
            return GameplayAdvanceOutcome{};
        }
        state->written = outcome.written < state->capacity ? outcome.written : state->capacity;
        GameplayAdvanceOutcome projected;
        projected.run = GameplayRunKey{outcome.run.sessionScope, outcome.run.runEpoch};
        projected.written = state->written;
        if (outcome.processedThrough) {
            projected.processedThrough = GameplayTick{outcome.processedThrough->value()};
        }
        projected.status = toPlaybackStatus(outcome.status);
        projected.fault = GameplayFaultCode{toPlaybackFaultStage(outcome.fault.stage),
                                            toPlaybackFaultReason(outcome.fault.reason)};
        if (outcome.score) {
            projected.score = GameplayNormalizedScoreResult{
                outcome.score->j,     outcome.score->jMax,  outcome.score->c,
                outcome.score->cMax,  outcome.score->mj,    outcome.score->mc,
                outcome.score->score, outcome.score->combo, outcome.score->maxCombo};
        }
        return projected;
    }
};

} // namespace cuexis::playback::detail
