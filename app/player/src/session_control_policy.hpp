#pragma once

// Player-side session-control policy. These are pure decisions for the two things the application
// owner must guarantee when it consumes a completed advance reply: the reply belongs to the still
// waiting advance of the current execution, and the capture delivery is acknowledged only after
// that reply has been consumed. The device-wait window is Player policy as well; the SDK never
// supplies a default deadline of its own.

#include <cuexis/playback/execution_coordination.hpp>
#include <cuexis/playback/presentation_candidate.hpp>

#include <chrono>
#include <cstdint>
#include <optional>

namespace cuexis::player::session_control {

struct AdvanceIdentity final {
    std::uint64_t sessionScope{}, clockSegment{}, runEpoch{};
    friend auto operator==(AdvanceIdentity, AdvanceIdentity) -> bool = default;
};

[[nodiscard]] constexpr auto
identityOf(const playback::GameplayExecutionContext& execution) noexcept -> AdvanceIdentity {
    return {execution.sessionScope, execution.clockSegment, execution.runEpoch};
}

[[nodiscard]] constexpr auto identityOf(const playback::HostContext& context) noexcept
    -> AdvanceIdentity {
    return {context.sessionScope, context.clockSegment, context.runEpoch};
}

// The reply must belong to the current execution and to the exact advance request that is still
// waiting. A cross-run or cross-segment reply, or the terminal of another request, cannot settle
// the current advance.
[[nodiscard]] constexpr auto
matchesWaitingAdvance(const playback::GameplayAdvanceDecision& decision,
                      const playback::HostContext& context,
                      const playback::GameplayAdvanceRequest& waiting) noexcept -> bool {
    return decision.request.context == waiting.context &&
           identityOf(decision.request.context) == identityOf(context) &&
           decision.request.requestId == waiting.requestId &&
           decision.request.commandOrdinal == waiting.commandOrdinal &&
           decision.request.horizon == waiting.horizon;
}

// A capture-triggered reply can still be Waiting while the admitted prefix stays below the
// horizon. BusyNotAccepted never resolves the waiting advance either.
[[nodiscard]] constexpr auto
isCompletedDecision(playback::GameplayAdvanceDisposition disposition) noexcept -> bool {
    return disposition != playback::GameplayAdvanceDisposition::Waiting &&
           disposition != playback::GameplayAdvanceDisposition::BusyNotAccepted;
}

// The platform Player owns device-wait timing. This records that choice: an unbounded window never
// fails because of elapsed time, a limited window fails only after its Player-chosen limit, and a
// non-positive limit means the Player chose no deadline at all.
struct DeviceWaitWindow final {
    std::optional<std::chrono::steady_clock::time_point> deadline{};
    bool unbounded{true};

    [[nodiscard]] constexpr auto armed() const noexcept -> bool {
        return !unbounded && deadline.has_value();
    }
    [[nodiscard]] constexpr auto expired(std::chrono::steady_clock::time_point now) const noexcept
        -> bool {
        return armed() && now >= *deadline;
    }
};

[[nodiscard]] constexpr auto makeDeviceWaitWindow(std::chrono::steady_clock::time_point started,
                                                  std::chrono::milliseconds limit,
                                                  bool unbounded) noexcept -> DeviceWaitWindow {
    if (unbounded || limit.count() <= 0) {
        return {std::nullopt, true};
    }
    return {started + limit, false};
}

} // namespace cuexis::player::session_control
