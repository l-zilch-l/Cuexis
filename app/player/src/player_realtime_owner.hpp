#pragma once

// App-internal realtime owner for the Player session. It owns the ExecutionHost lifecycle and the
// Stop/close state machine. Window, backend, renderer, surface and the frame/input loop stay with
// the caller; this class must not create a second device stack or a second event loop.

#include "execution_host.hpp"

#include <cuexis/playback/playback_session.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace cuexis::player {

class PlayerRealtimeOwner final {
  public:
    PlayerRealtimeOwner(presentation_renderer::IPresentationRenderer& renderer,
                        ExecutionHostOptions options, ExecutionHostPorts ports);
    ~PlayerRealtimeOwner();

    PlayerRealtimeOwner(const PlayerRealtimeOwner&) = delete;
    auto operator=(const PlayerRealtimeOwner&) -> PlayerRealtimeOwner& = delete;

    // Creates the ExecutionHost and loads the already-prepared source. The caller keeps ownership
    // of the source and any prepared gameplay content until this returns.
    [[nodiscard]] auto start(playback::PlaybackSource source,
                             std::optional<playback::GameplayContent> gameplay = {},
                             bool startSilent = false) -> core::Result<void>;

    // One host advance. Frame sampling/presentation and application trace handling remain in the
    // caller's existing loop.
    [[nodiscard]] auto tick(const playback::ClockObservation& clock)
        -> core::Result<playback::GameplayAdvanceDecision>;

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] auto retry() -> core::Result<void>;
#endif

    // The tail belongs to the active run. A paused frame or a decision from an old segment
    // cannot terminate playback, even if its horizon reaches the current deadline.
    [[nodiscard]] auto
    tailExecuted(const playback::GameplayAdvanceDecision& decision) const noexcept -> bool;

    // Called after the outer loop has validated EOF. A sealed score alone is not an end.
    [[nodiscard]] auto finishNatural() -> core::Result<void>;

    // Samples the caller's clock, derives the Stop cutoff from the host ingress ticks, and runs the
    // host Stop path (capture cut/flush, P slot, StopCut, one CompletedRun). A successful Stop
    // leaves the window and process alive; the caller chooses when to Quit.
    [[nodiscard]] auto stop(const ExecutionHost::ClockSource& source) -> core::Result<void>;
    [[nodiscard]] auto stop(playback::GameplayTick cutoff, const ExecutionHost::ClockSource& source)
        -> core::Result<void>;

    // Bounded close retry shared across this owner's lifetime. The first failure is latched; once
    // exhausted, later close and destructor paths do not start another attempt round. A later
    // successful close does not erase the failed-run exit predicate. Close must run before the
    // caller closes its backend/renderer.
    [[nodiscard]] auto close() -> core::Result<void>;

    [[nodiscard]] auto stopped() const noexcept -> bool {
        return stopped_;
    }
    [[nodiscard]] auto closed() const noexcept -> bool {
        return closed_;
    }
    [[nodiscard]] auto failed() const noexcept -> bool {
        return unrecoveredFailure_;
    }
    // D-16 exit predicate: a Failed, unrecovered run exits non-zero; a normal Stop/Quit exits zero.
    [[nodiscard]] auto exitCode() const noexcept -> int;

    [[nodiscard]] auto host() -> ExecutionHost& {
        return *host_;
    }
    [[nodiscard]] auto host() const -> const ExecutionHost& {
        return *host_;
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // App-internal test seam: substitutes the close attempt without changing production callers.
    void testSetCloseAttempt(std::function<core::Result<void>()> attempt) {
        closeAttemptForTest_ = std::move(attempt);
    }
    [[nodiscard]] auto testFirstCloseError() const noexcept -> const std::optional<core::Error>& {
        return firstCloseError_;
    }
    [[nodiscard]] auto testCloseAttempts() const noexcept -> std::uint32_t {
        return closeAttempts_;
    }
#endif
    [[nodiscard]] auto completedRun() const -> const std::optional<playback::detail::CompletedRun>&;

  private:
    presentation_renderer::IPresentationRenderer& renderer_;
    ExecutionHostOptions options_;
    ExecutionHostPorts ports_;
    std::unique_ptr<ExecutionHost> host_;
    bool stopped_{};
    bool naturallyFinished_{};
    bool closed_{};
    bool unrecoveredFailure_{};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::function<core::Result<void>()> closeAttemptForTest_;
#endif
    std::optional<core::Error> firstCloseError_;
    std::uint32_t closeAttempts_{};
};

} // namespace cuexis::player
