#include "player_realtime_owner.hpp"

#include <chrono>
#include <thread>
#include <utility>

namespace cuexis::player {

PlayerRealtimeOwner::PlayerRealtimeOwner(presentation_renderer::IPresentationRenderer& renderer,
                                         ExecutionHostOptions options, ExecutionHostPorts ports)
    : renderer_(renderer), options_(std::move(options)), ports_(std::move(ports)) {}

PlayerRealtimeOwner::~PlayerRealtimeOwner() {
    if (host_ && !closed_) {
        static_cast<void>(close());
    }
}

auto PlayerRealtimeOwner::start(playback::PlaybackSource source,
                                std::optional<playback::GameplayContent> gameplay, bool startSilent)
    -> core::Result<void> {
    if (host_)
        return core::unexpected(
            core::Error{"player.realtime.already_started", "Realtime owner already has a host"});
    auto created = ExecutionHost::create(renderer_, options_, ports_);
    if (!created) {
        unrecoveredFailure_ = true;
        return core::unexpected(std::move(created.error()));
    }
    host_ = std::move(*created);
    auto loaded = host_->load(std::move(source), std::move(gameplay), startSilent);
    if (!loaded) {
        unrecoveredFailure_ = true;
        return core::unexpected(std::move(loaded.error()));
    }
    return {};
}

auto PlayerRealtimeOwner::tick(const playback::ClockObservation& clock)
    -> core::Result<playback::GameplayAdvanceDecision> {
    if (!host_ || stopped_ || closed_)
        return core::unexpected(
            core::Error{"player.realtime.not_running", "Realtime owner has no active tick"});
    auto advanced = host_->advance(clock);
    if (!advanced && host_->failedUnrecovered())
        unrecoveredFailure_ = true;
    return advanced;
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto PlayerRealtimeOwner::retry() -> core::Result<void> {
    if (stopped_ && !naturallyFinished_)
        return {};
    if (!host_ || closed_)
        return core::unexpected(
            core::Error{"player.realtime.not_running", "Realtime owner has no active host"});
    auto retried = host_->retry();
    if (retried) {
        stopped_ = false;
        naturallyFinished_ = false;
    }
    if (!retried && host_->failedUnrecovered())
        unrecoveredFailure_ = true;
    return retried;
}
#endif

auto PlayerRealtimeOwner::tailExecuted(
    const playback::GameplayAdvanceDecision& decision) const noexcept -> bool {
    if (!host_ || stopped_ || closed_ || host_->state() != playback::detail::HostState::running ||
        !host_->tail() || decision.disposition != playback::GameplayAdvanceDisposition::Executed)
        return false;
    const auto& current = host_->context();
    const playback::GameplayExecutionContext execution{current.sessionScope, current.clockSegment,
                                                       current.runEpoch};
    return decision.request.context == execution &&
           decision.request.horizon.value >= host_->tail()->terminalHorizon;
}

auto PlayerRealtimeOwner::finishNatural() -> core::Result<void> {
    if (!host_ || stopped_ || closed_ || !host_->naturalSettled() ||
        host_->state() != playback::detail::HostState::running)
        return core::unexpected(
            core::Error{"player.realtime.not_running", "No active settled run"});
    stopped_ = true;
    auto finished = host_->finishNatural();
    naturallyFinished_ = finished.has_value();
    if (!finished)
        unrecoveredFailure_ = true;
    return finished;
}

auto PlayerRealtimeOwner::stop(const ExecutionHost::ClockSource& source) -> core::Result<void> {
    if (stopped_)
        return core::unexpected(
            core::Error{"player.realtime.stop_duplicate", "Realtime run is already stopped"});
    if (!host_ || closed_)
        return core::unexpected(
            core::Error{"player.realtime.not_running", "Realtime owner has no active host"});
    auto observation = source(host_->context());
    if (!observation) {
        stopped_ = true;
        unrecoveredFailure_ = true;
        return core::unexpected(std::move(observation.error()));
    }
    auto ticks = host_->inputTicks(*observation);
    if (!ticks) {
        stopped_ = true;
        unrecoveredFailure_ = true;
        return core::unexpected(std::move(ticks.error()));
    }
    const auto cached = *observation;
    const ExecutionHost::ClockSource cachedSource =
        [cached](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
        return core::Result<playback::ClockObservation>{cached};
    };
    return stop(playback::GameplayTick{ticks->observationTick}, cachedSource);
}

auto PlayerRealtimeOwner::stop(playback::GameplayTick cutoff,
                               const ExecutionHost::ClockSource& source) -> core::Result<void> {
    if (stopped_)
        return core::unexpected(
            core::Error{"player.realtime.stop_duplicate", "Realtime run is already stopped"});
    if (!host_ || closed_)
        return core::unexpected(
            core::Error{"player.realtime.not_running", "Realtime owner has no active host"});
    auto stopped = host_->stop(cutoff, source);
    stopped_ = true;
    if (!stopped) {
        // A failed Stop is terminal for this run; the caller must not retry or synthesize a result.
        unrecoveredFailure_ = true;
        return core::unexpected(std::move(stopped.error()));
    }
    return {};
}

auto PlayerRealtimeOwner::close() -> core::Result<void> {
    if (!host_ || closed_)
        return {};
    // Bounded retry: the budget belongs to this owner lifecycle, so repeated close calls and
    // destruction cannot start another round. A host cleanup failure is not fatal until the budget
    // is spent, but a later success must not hide a run that failed before the close attempt.
    constexpr std::uint32_t maxAttempts = 64;
    while (closeAttempts_ < maxAttempts) {
        ++closeAttempts_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        auto closed = closeAttemptForTest_ ? closeAttemptForTest_() : host_->close();
#else
        auto closed = host_->close();
#endif
        if (closed) {
            if (host_->failedUnrecovered())
                unrecoveredFailure_ = true;
            closed_ = true;
            host_.reset();
            return {};
        }
        if (!firstCloseError_) {
            firstCloseError_ = closed.error();
            // D-16: a cleanup failure is a failed close even if a later retry succeeds.
            unrecoveredFailure_ = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    unrecoveredFailure_ = true;
    return core::unexpected(firstCloseError_.value_or(core::Error{
        "player.realtime.close_failed", "Realtime owner close retry budget exhausted"}));
}

auto PlayerRealtimeOwner::exitCode() const noexcept -> int {
    return unrecoveredFailure_ || (host_ && host_->failedUnrecovered()) ? 1 : 0;
}

auto PlayerRealtimeOwner::completedRun() const
    -> const std::optional<playback::detail::CompletedRun>& {
    static const std::optional<playback::detail::CompletedRun> empty;
    return host_ ? host_->completedRun() : empty;
}

} // namespace cuexis::player
