#pragma once

// Owner-side completed-run handoff. The value is produced by the Stop/settlement quanta and is
// delivered through one rail exactly once; executor cleanup and the terminal ACK are ordered after
// this handoff and can fail without invalidating the already-delivered value.
//
// The rail never queries a second source: the v3 branch carries the value copied from the first
// completed `GameplayAdvanceOutcome::score`, and the legacy branch carries the existing
// GameplayResult.

#include <cuexis/core/result.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>

#include <functional>
#include <optional>
#include <utility>
#include <variant>

namespace cuexis::playback::detail {

//  A completed run owns the RunKey of the game that actually started and the value it will hand to
//  the host. Pause/Resume and clock-segment changes keep the key; Retry/Reload start a new one.
struct CompletedRun final {
    GameplayRunKey run{};
    std::variant<GameplayResult, GameplayNormalizedScoreResult> result;
};

using RunFinishedCallback = std::function<void(CompletedRun&&)>;

//  One delivery rail per game. `deliver` marks the rail before invoking the port, so a reentrant or
//  repeated attempt cannot produce a second handoff; a failed cleanup after it does not retract the
//  value. `discard` closes the rail for aborted/retried/faulted games.
class CompletedRunRail final {
  public:
    explicit CompletedRunRail(RunFinishedCallback callback) noexcept
        : callback_(std::move(callback)) {}
    CompletedRunRail(const CompletedRunRail&) = delete;
    auto operator=(const CompletedRunRail&) -> CompletedRunRail& = delete;

    [[nodiscard]] auto deliver(CompletedRun run) noexcept -> bool {
        if (delivered_ || !callback_)
            return false;
        delivered_ = true;
        callback_(std::move(run));
        return true;
    }
    [[nodiscard]] auto delivered() const noexcept -> bool {
        return delivered_;
    }
    void discard() noexcept {
        delivered_ = true;
    }

  private:
    RunFinishedCallback callback_;
    bool delivered_{};
};

//  v3 only: normal close or a successful Stop produces exactly one score; malformed or absent score
//  stays a visible `result_unavailable`, never a zero-filled substitute.
[[nodiscard]] inline auto completedRunFromOutcome(GameplayRunKey key,
                                                  const GameplayAdvanceOutcome& outcome) noexcept
    -> std::optional<CompletedRun> {
    if (outcome.status != GameplayAdvanceStatus::Completed || !outcome.score)
        return std::nullopt;
    return CompletedRun{key, *outcome.score};
}

//  The owner-verified Stop proof: the kernel accepted-ingress upper bound plus the logical cutoff
//  handed to advanceGameplayStopCut. The host never recomputes either from delivery counts.
struct HostStopProof final {
    GameplayRunKey run{};
    std::optional<std::uint64_t> acceptedThrough;
    GameplayTick cutoff;
};

//  The host-facing receipt after a successful/faulted StopCut. `resultDelivered` is the single
//  latch shared with CompletedRunRail; cleanup/ACK run after it and cannot retract the value.
struct HostStopReceipt final {
    HostStopProof proof;
    GameplayAdvanceOutcome outcome;
    bool resultDelivered{};
};

//  Validate the StopCut result against its proof before it can reach a result rail. A completed
//  Stop must have sealed exactly through the cutoff and carry a score; a faulted prefix is a valid
//  terminal but never produces a normal CompletedRun.
[[nodiscard]] inline auto hostStopReceipt(HostStopProof proof, GameplayAdvanceOutcome outcome)
    -> core::Result<HostStopReceipt> {
    if (outcome.run != proof.run)
        return core::unexpected(
            core::Error{"player.session.result_unavailable", "Stop run does not match proof"});
    if (outcome.status == GameplayAdvanceStatus::Completed &&
        (!outcome.processedThrough || *outcome.processedThrough != proof.cutoff ||
         !outcome.score)) {
        return core::unexpected(core::Error{"player.session.result_unavailable",
                                            "Completed Stop lacks cutoff or score"});
    }
    if (outcome.status == GameplayAdvanceStatus::Ongoing)
        return core::unexpected(
            core::Error{"player.session.result_unavailable", "Stop did not terminate the run"});
    return HostStopReceipt{proof, std::move(outcome), false};
}

//  Normal completed Stop only: returns the one owning value the host may deliver.
[[nodiscard]] inline auto completedRunFromStop(const HostStopReceipt& receipt) noexcept
    -> std::optional<CompletedRun> {
    if (receipt.resultDelivered)
        return std::nullopt;
    return completedRunFromOutcome(receipt.proof.run, receipt.outcome);
}

//  The ordered handoff: close both latches before the callback runs, then deliver the rail exactly
//  once. Cleanup and the terminal ACK follow this call and are not preconditions for the already
//  owned value. A reentrant callback therefore sees both the receipt and the rail as delivered.
[[nodiscard]] inline auto deliverCompletedRunFromStop(CompletedRunRail& rail,
                                                      HostStopReceipt& receipt) noexcept -> bool {
    if (receipt.resultDelivered || rail.delivered())
        return false;
    auto value = completedRunFromStop(receipt);
    if (!value)
        return false;
    receipt.resultDelivered = true;
    if (!rail.deliver(std::move(*value))) {
        //  The rail refused before invoking the callback (it was already closed); leave the receipt
        //  retryable rather than claiming a delivery that never happened.
        receipt.resultDelivered = false;
        return false;
    }
    return true;
}

} // namespace cuexis::playback::detail
