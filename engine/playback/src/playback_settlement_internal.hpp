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
#include <cuexis/playback/experimental/gameplay.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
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
    GameplayRunKey run{};
    // The prepared identity of the bound run. The buffer is only usable for this exact prepared.
    std::string preparedIdentity;
    // The exact settlement slot count P of the bound run.
    std::size_t capacity{};
    // The number of slots the last successful call filled. Only the projection writes it.
    std::size_t written{};
    std::vector<judgement::SettlementEvent> slots;
    GameplaySettlementDictionary dictionary;
};

struct GameplaySettlementAccess final {
    // Binds one owning v3 prepared run to the session. This is the slice's test seam and the
    // integration point of the v3 prepare path; it does not publish any public entry of its own.
    // It is inline only so the build-only seam links in a shared test executable; the library
    // still owns the only production caller.
    [[nodiscard]] static auto attach(PlaybackSession& session,
                                     judgement::runtime::PreparedGameplay prepared,
                                     judgement::RunKey run) -> core::Result<void> {
        auto& state = *session.state_;
        if (!state.ownerThread.isCurrent()) {
            return core::unexpected(ownerError("gameplay_settlement_attach"));
        }
        if (state.operationActive) {
            return core::unexpected(reentryError("gameplay_settlement_attach"));
        }
        // One mode per run: a legacy Fold session and a v3 kernel never share the same session.
        if (state.gameplay) {
            return core::unexpected(
                gameplayError("a legacy Gameplay session already owns this run"));
        }
        if (state.advancePrepared || state.advanceKernel) {
            return core::unexpected(gameplayError("the session already owns a v3 advance run"));
        }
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
        auto kernel = judgement::runtime::AdvanceKernel::prepare(prepared, run);
        if (!kernel) {
            return core::unexpected(std::move(kernel.error()));
        }
        state.advancePrepared = std::move(prepared);
        state.advanceKernel = std::move(*kernel);
        state.advanceRun = run;
        return {};
    }

    [[nodiscard]] static auto kernel(PlaybackSession& session) noexcept
        -> judgement::runtime::AdvanceKernel* {
        if (!session.state_ || !session.state_->advanceKernel) {
            return nullptr;
        }
        return &*session.state_->advanceKernel;
    }
    [[nodiscard]] static auto kernel(const PlaybackSession& session) noexcept
        -> const judgement::runtime::AdvanceKernel* {
        if (!session.state_ || !session.state_->advanceKernel) {
            return nullptr;
        }
        return &*session.state_->advanceKernel;
    }

    // Test-only: the private binding values of one live buffer. Production never calls it; it
    // exists so the contract tests can drive the capacity and prepared-identity pre-checks without
    // inventing a second prepared run or a second session.
    [[nodiscard]] static auto stateForTest(GameplaySettlementBuffer& buffer) noexcept
        -> GameplaySettlementBufferState& {
        return *buffer.state_;
    }

    // Allocates the owning dictionary, the kernel slots and the binding values. Every allocation
    // and every string copy happens here, before the run starts; a failure leaves the run intact.
    [[nodiscard]] static auto prepareBuffer(const PlaybackSession& session)
        -> core::Result<GameplaySettlementBuffer>;

    // The production run entry behind the facade: pre-checks the session, the run and the buffer,
    // runs the kernel transaction, maps its summary onto the value contract and projects it.
    [[nodiscard]] static auto advance(PlaybackSession& session, GameplayTick horizon,
                                      GameplayRunKey run, GameplaySettlementBuffer& buffer)
        -> core::Result<GameplayAdvanceOutcome>;

    // The only post-seal projection entry: `noexcept`, allocation-free, no dictionary copy. The
    // `written` clamp is defensive; the kernel never reports more slots than the capacity.
    [[nodiscard]] static auto project(GameplaySettlementBuffer& buffer,
                                      const judgement::AdvanceOutcome& outcome) noexcept
        -> GameplayAdvanceOutcome;
};

} // namespace cuexis::playback::detail
