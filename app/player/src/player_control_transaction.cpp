#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#endif
#include "player_control.hpp"

#include "player_control_internal.hpp"
#include "player_log.hpp"
#include "session_control_policy.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

namespace cuexis::player {
namespace {

using control_internal::TransactionGuard;

[[nodiscard]] auto errorContextValue(const core::Error& error, std::string_view key)
    -> std::string_view {
    for (const auto& entry : error.context()) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return {};
}

// Reload's prepare pipeline nests the renderer candidate. A lost device or stale token is a
// presentation fault that the in-place rebuild entry may repair; every other prepare failure is a
// content/run fault and must stop the active playback before the application publishes Failed.
[[nodiscard]] auto isPresentationPrepareFailure(const core::Error& error) -> bool {
    return error.code().starts_with("presentation.") ||
           errorContextValue(error, "operation") == "prepare_presentation" ||
           errorContextValue(error, "stage") == "precheck";
}

[[nodiscard]] auto identityText(const std::array<std::uint8_t, 32>& identity) -> std::string {
    std::string text(identity.size() * 2, '0');
    for (std::size_t index = 0; index < identity.size(); ++index) {
        char pair[3] = {};
        std::snprintf(pair, sizeof(pair), "%02x", identity[index]);
        text[index * 2] = pair[0];
        text[index * 2 + 1] = pair[1];
    }
    return text;
}

// The owner publishes a success state from the policy instead of writing `decision.state`
// unconditionally. Fixed publishes the table's state; the remaining policies read the facts this
// adapter can prove at commit time: held pause reasons, the presentation-fault repair result, and
// the new run epoch. Device confirmation facts still belong to the owner/device slice.
[[nodiscard]] auto
publishedState(player_support::PlayerSuccessStatePolicy policy,
               player_support::PlayerAppState decisionState,
               player_support::PlayerAppState previousState, bool hasRemainingPauseReasons,
               const std::optional<player_support::PlayerAppState>& rebuildSuccessState)
    -> player_support::PlayerAppState {
    switch (policy) {
    case player_support::PlayerSuccessStatePolicy::Fixed:
        return decisionState;
    case player_support::PlayerSuccessStatePolicy::ResumeAfterReasons:
        // The requesting source was already released; only the remaining reasons keep Paused.
        return hasRemainingPauseReasons ? player_support::PlayerAppState::Paused
                                        : player_support::PlayerAppState::Playing;
    case player_support::PlayerSuccessStatePolicy::RetryAfterDevices:
        return hasRemainingPauseReasons ? player_support::PlayerAppState::Paused
                                        : player_support::PlayerAppState::Playing;
    case player_support::PlayerSuccessStatePolicy::ReloadPaused:
        // Reload always commits silently paused at zero, regardless of the previous state or the
        // legacy policy value the caller passed.
        return player_support::PlayerAppState::Paused;
    case player_support::PlayerSuccessStatePolicy::RebuildAfterFacts:
        return rebuildSuccessState.value_or(previousState);
    }
    return decisionState;
}
} // namespace

auto PlayerController::commandContext(const PlayerCommand& command) const
    -> player_support::PlayerCommandContext {
    player_support::PlayerCommandContext context;
    context.state = state_;
    context.transactionInProgress = transactionInProgress_;
    context.hasActiveContent = hasActiveContent_;
    // Reload with active content re-reads the exact source that first resolved successfully.
    // Before that lock the configured factory is still the startup source for the initial Load and
    // for an F5 retry after a source-stage failure, which is the contract's one re-resolution.
    const bool mayResolveSource = !hasActiveContent_;
    context.hasConfiguredSource = command.source.has_value() || lockedSourceLocator_.has_value() ||
                                  (mayResolveSource && static_cast<bool>(ports_.makeSource));
    context.initialLoad = initialLoad_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    context.realtimeGameplay = gameplay_.has_value();
#endif
    if (command.kind == player_support::PlayerCommandKind::Pause && command.pauseSource != 0) {
        if (transactionInProgress_) {
            context.pauseAdmission = newRunTransaction_
                                         ? player_support::PlayerPauseAdmission::PendingNewRun
                                         : player_support::PlayerPauseAdmission::None;
        } else if (state_ == player_support::PlayerAppState::Paused) {
            context.pauseAdmission = pauseSources_.contains(command.pauseSource)
                                         ? player_support::PlayerPauseAdmission::AlreadyHeld
                                         : player_support::PlayerPauseAdmission::CurrentRun;
        } else if (state_ == player_support::PlayerAppState::Playing ||
                   state_ == player_support::PlayerAppState::Loaded ||
                   state_ == player_support::PlayerAppState::Stopped) {
            context.pauseAdmission = player_support::PlayerPauseAdmission::CurrentRun;
        }
    }
    return context;
}

auto PlayerController::apply(PlayerCommand command) -> core::Result<void> {
    const auto context = commandContext(command);
    auto decision = player_support::evaluatePlayerCommand(context, command.kind);
    if (!decision) {
        return core::unexpected(std::move(decision.error()));
    }

    // A qualified Pause received while a Retry/Reload transaction owns the application is
    // registered against that future run. The transaction binds it on commit and answers with
    // the shared terminal. Contract 343 additionally requires the pending request to match the
    // context the transaction was accepted in, not the receipt of an older operation.
    if (decision->effect == player_support::PlayerCommandEffect::RegisterPause &&
        transactionInProgress_) {
        if (!newRunTransaction_ || !newRunAcceptedContext_ ||
            !session_control::pendingPauseMatchesTransactionContext(*newRunAcceptedContext_,
                                                                    context)) {
            return core::unexpected(core::Error{
                "player.command.state_inconsistent",
                "A Pause accepted during a transaction does not match its accepted context"});
        }
        pendingPauseSources_.insert(command.pauseSource);
        return {};
    }
    // A pause source that is already held needs no second freeze and publishes nothing.
    if (decision->effect == player_support::PlayerCommandEffect::AlreadySatisfied) {
        return {};
    }

    const auto previousState = state_;
    if (command.kind == player_support::PlayerCommandKind::Load) {
        // The initial-install marker is spent as soon as the table accepts the Load; a failed
        // transaction does not restore it, and Load is never admitted again.
        initialLoad_ = false;
        requestedMode_ = command.mode;
    }

    // Retry and Reload start a new run: the previous run's player pause reasons retire and the
    // future epoch is locked before the transaction begins.
    const bool newRun = command.kind == player_support::PlayerCommandKind::Retry ||
                        command.kind == player_support::PlayerCommandKind::Reload;
    if (newRun) {
        newRunTransaction_ = true;
        // Lock the accepted context before the transaction runs. Every Pause that registers
        // against the future run must still match these owner facts.
        newRunAcceptedContext_ = context;
        pauseSources_.clear();
        pendingPauseSources_.clear();
    }

    // Play from Paused releases only the requesting source. Any remaining reason keeps the
    // application paused and no unfreeze is attempted.
    if (command.kind == player_support::PlayerCommandKind::Play &&
        previousState == player_support::PlayerAppState::Paused) {
        if (command.pauseSource != 0) {
            pauseSources_.erase(command.pauseSource);
        }
        if (!pauseSources_.empty()) {
            return {};
        }
    }

    core::Result<void> result = {};
    switch (command.kind) {
    case player_support::PlayerCommandKind::Load:
        result = runLoad(command);
        break;
    case player_support::PlayerCommandKind::Reload:
        result = runReload(command);
        break;
    case player_support::PlayerCommandKind::Rebuild:
        result = runRebuild(command);
        break;
    case player_support::PlayerCommandKind::Play:
        result = runPlay();
        break;
    case player_support::PlayerCommandKind::Pause:
        result = runPause();
        break;
    case player_support::PlayerCommandKind::Stop:
        result = runStop();
        break;
    case player_support::PlayerCommandKind::Seek:
        result = runSeek(command.seekTargetMs);
        break;
    case player_support::PlayerCommandKind::Retry:
        result = runRetry();
        break;
    }
    if (!result) {
        const auto failedStage = errorContextValue(result.error(), "stage");
        const bool committedBundleFailure = bundleReplaced_ && (failedStage == "gameplay_control" ||
                                                                failedStage == "presentation_end");
        if (newRun) {
            // Contract 343: the pending independent Pause requests are resolved by the same
            // transaction failure/cancellation cause instead of silently disappearing with the
            // aborted run.
            recordPendingPauseTerminals(result.error());
            if (committedBundleFailure) {
                // B is already the committed session even though the command failed. Advance the
                // controller's run identity and retire old pause reasons so late A replies cannot
                // be mistaken for the failed B transaction.
                ++runEpoch_;
                pauseSources_.clear();
            }
            newRunTransaction_ = false;
            newRunAcceptedContext_.reset();
            pendingPauseSources_.clear();
        }
        return core::unexpected(std::move(result.error()));
    }

    if (newRun) {
        ++runEpoch_;
        pauseSources_ = std::move(pendingPauseSources_);
        pendingPauseSources_.clear();
        newRunTransaction_ = false;
        newRunAcceptedContext_.reset();
    }
    if (newRun || command.kind == player_support::PlayerCommandKind::Load) {
        // A recovered entry starts from a clean failure ledger.
        failureKind_ = PlayerFailureKind::None;
        wasPlayingBeforePresentationFault_ = false;
        // A new run has not ended yet: retire the previous run's end marker with the previous run.
        runEndReason_ = PlayerRunEndReason::None;
    }
    if (command.kind == player_support::PlayerCommandKind::Pause && command.pauseSource != 0) {
        // RegisterPause for the current run: the source stays held until a matching Resume.
        pauseSources_.insert(command.pauseSource);
    }
    state_ = publishedState(decision->successPolicy, decision->state, previousState,
                            !pauseSources_.empty(), rebuildSuccessState_);
    rebuildSuccessState_.reset();
    if (command.kind == player_support::PlayerCommandKind::Stop) {
        // Stop is a run terminal, not a process terminal: record the boundary explicitly so the
        // P4-01 evidence does not have to infer it from the content duration.
        runEndReason_ = PlayerRunEndReason::Stop;
        logger_.info("player.lifecycle.stop",
                     std::string{"Stop boundary; runEpoch="} + std::to_string(runEpoch_) +
                         " state=" + std::string{player_support::playerAppStateName(state_)});
    }
    return {};
}

auto PlayerController::sourceFor(PlayerCommand& command) -> core::Result<playback::PlaybackSource> {
    if (command.source.has_value()) {
        auto source = std::move(*command.source);
        command.source.reset();
        return source;
    }
    if (lockedSourceLocator_.has_value()) {
        if (!ports_.openLockedSource) {
            return core::unexpected(core::Error{"player.command.source_unavailable",
                                                "The locked source cannot be reopened"});
        }
        // A Reload reopens the source resolved first; it never asks the factory again, so a
        // changed configured path cannot substitute different content.
        return ports_.openLockedSource(*lockedSourceLocator_);
    }
    if (!ports_.makeSource) {
        return core::unexpected(core::Error{"player.command.source_unavailable",
                                            "No playback source factory is configured"});
    }
    auto source = ports_.makeSource();
    if (source && ports_.sourceLocator) {
        // The first successful resolution names the exact source for every later Reload. The
        // assembly factory owns the carrier and the recorded entry; the locator is the controller's
        // proof of identity.
        auto locator = ports_.sourceLocator(*source);
        if (!locator.empty()) {
            lockedSourceLocator_ = std::move(locator);
        }
    }
    return source;
}

auto PlayerController::discardClip(const std::optional<audio::AudioClipHandle>& clip) -> void {
    if (!clip.has_value()) {
        return;
    }
    if (auto removed = audioStore_.remove(*clip); !removed) {
        logger_.warn("player.audio", "A discarded audio clip could not be removed");
    }
}

auto PlayerController::runLoad(PlayerCommand& command) -> core::Result<void> {
    TransactionGuard guard{transactionInProgress_};

    auto source = sourceFor(command);
    if (!source) {
        publishFailure("load_source", PlayerFailureKind::Run);
        return core::unexpected(std::move(source.error()));
    }
    auto bundle = preparePlayerLoadBundle(std::move(*source),
                                          command.mode.value_or(playback::PlaybackMode::ChartClock),
                                          profileCorrectionUs_);
    if (!bundle && !command.mode.has_value() &&
        bundle.error().code() == "playback.mode.content_mismatch") {
        // The mode is never guessed from a failed load and the source is never prepared twice.
        // The default clock is ChartClock, so a mismatch proves the content carries main music;
        // remember the clock the F5 recovery must use instead of asking for a mode that the
        // production startup command does not have.
        requestedMode_ = playback::PlaybackMode::CuexisAudio;
        publishFailure("load_mode_required", PlayerFailureKind::Run);
        return core::unexpected(
            core::Error{"player.command.mode_required",
                        "Content whose clock differs from the default must be loaded with an "
                        "explicit mode"}
                .withCause(std::move(bundle.error())));
    }
    if (!bundle) {
        publishFailure("load_prepare", PlayerFailureKind::Run);
        return core::unexpected(std::move(bundle.error()).withContext("command", "load"));
    }
    // The session object outlives this call because `commitBundle` takes ownership of it. Reading
    // the raw pointer first keeps the reference independent of argument evaluation order.
    auto* const loaded = bundle->session.get();
    auto result = commitBundle(*loaded, std::move(bundle->session), std::move(bundle->prepared),
                               bundle->mode, bundle->config, true, false);
    if (!result && state_ != player_support::PlayerAppState::Failed &&
        !isPlayerQuitCancellation(result.error())) {
        // A prepare/precheck failure during the first installation stops the application as
        // Failed; F5 Reload is the recovery entry.
        publishFailure("load_commit", PlayerFailureKind::Run);
    }
    return result;
}

auto PlayerController::runReload(PlayerCommand& command) -> core::Result<void> {
    // Failed before the first bundle: F5 re-resolves the configured source once, commits it, and
    // stays silent at the zero point. A normal Empty application has nothing to reload.
    if (session_ == nullptr || !timeline_.has_value() || !chartClock_.has_value()) {
        if (state_ != player_support::PlayerAppState::Failed) {
            return core::unexpected(
                core::Error{"player.command.not_loaded", "No content is loaded"});
        }
        TransactionGuard guard{transactionInProgress_};
        auto source = sourceFor(command);
        if (!source) {
            return core::unexpected(std::move(source.error()));
        }
        const auto mode = command.mode.value_or(requestedMode_.value_or(activeMode_));
        auto bundle = preparePlayerLoadBundle(std::move(*source), mode, profileCorrectionUs_);
        if (!bundle) {
            auto error = std::move(bundle.error());
            if (!command.mode.has_value() && error.code() == "playback.mode.content_mismatch") {
                error = core::Error{"player.command.mode_required",
                                    "Content whose clock differs from the default must be reloaded "
                                    "with an explicit mode"}
                            .withCause(std::move(error));
            }
            return core::unexpected(std::move(error).withContext("command", "reload"));
        }
        auto* const loaded = bundle->session.get();
        auto committed =
            commitBundle(*loaded, std::move(bundle->session), std::move(bundle->prepared),
                         bundle->mode, bundle->config, true, true);
        if (!committed) {
            return committed;
        }
        chartResumeMs_ = 0.0;
        pendingChartSeekMs_ = 0.0;
        return {};
    }
    TransactionGuard guard{transactionInProgress_};

    auto source = sourceFor(command);
    if (!source) {
        auto error = std::move(source.error());
        stopPlaybackAfterFailure();
        publishFailure("reload_source", PlayerFailureKind::Run);
        return core::unexpected(std::move(error).withContext("command", "reload"));
    }
    // Reload always restarts the timeline at zero. The legacy policy value remains accepted so
    // existing callers keep compiling, but the contract's F5 entry and every Reload publish the
    // new content silently paused at zero.
    auto prepared = session_->prepareReload(std::move(*source), lastFrame_,
                                            playback::ReloadPolicy::RestartAtZero);
    if (!prepared) {
        auto error = std::move(prepared.error());
        if (error.code() == "playback.mode.content_mismatch") {
            // Reload never changes PlaybackMode; the same configured source must keep the same
            // clock. A different clock belongs to a new process entry, not F5.
            error = core::Error{"player.command.mode_change_requires_load",
                                "Reload keeps the active PlaybackMode"}
                        .withCause(std::move(error));
            return core::unexpected(std::move(error).withContext("command", "reload"));
        }
        if (!isPresentationPrepareFailure(error)) {
            // The contract keeps A on a pre-commit failure, stops its output, and publishes
            // Failed; only the rejected B is discarded. A presentation fault keeps the previous
            // in-place replay path because this adapter cannot restore presentation resources
            // from retained content yet.
            stopPlaybackAfterFailure();
            publishFailure("reload_prepare", PlayerFailureKind::Run);
        }
        return core::unexpected(std::move(error).withContext("command", "reload"));
    }
    auto committed = commitBundle(*session_, nullptr, std::move(*prepared), activeMode_,
                                  sessionConfig_, true, true);
    if (!committed) {
        auto error = std::move(committed.error());
        if (!isPlayerQuitCancellation(error) && !isPresentationPrepareFailure(error)) {
            // commitBundle cleans any replacement it activated before publishing Failed. This
            // outer stop remains a final guard for failures that escaped before that cleanup;
            // a presentation failure keeps the previous in-place replay path.
            stopPlaybackAfterFailure();
            if (state_ != player_support::PlayerAppState::Failed) {
                publishFailure("reload_commit", PlayerFailureKind::Run);
            }
        }
        return core::unexpected(std::move(error).withContext("command", "reload"));
    }
    return {};
}

auto PlayerController::runRebuild(PlayerCommand& command) -> core::Result<void> {
    if (session_ == nullptr) {
        // Failed recovery without A is Reload's F5 path. Rebuild only repairs the presentation of
        // the prepared active content.
        return core::unexpected(core::Error{"player.command.not_loaded", "No content is loaded"});
    }
    TransactionGuard guard{transactionInProgress_};
    if (state_ != player_support::PlayerAppState::Failed) {
        // The in-place B entry keeps the pre-owner transaction: it rebuilds the presentation and
        // the device path from the configured source without changing the application state.
        if (auto rebuilt = renderer_.rebuild(); !rebuilt) {
            publishFailure("renderer_rebuild", PlayerFailureKind::Presentation);
            return core::unexpected(std::move(rebuilt.error()).withContext("command", "rebuild"));
        }
        if (audioSeat_ != nullptr) {
            if (auto unloaded = audioSeat_->unload(); !unloaded) {
                logger_.warn("player.audio", "The rebuilt audio seat could not be closed cleanly");
            }
            audioSeat_.reset();
        }
        auto source = sourceFor(command);
        if (!source) {
            publishFailure("renderer_rebuild_source", PlayerFailureKind::Run);
            return core::unexpected(std::move(source.error()));
        }
        auto prepared = session_->prepareReload(std::move(*source), lastFrame_,
                                                playback::ReloadPolicy::KeepChartTime);
        if (!prepared) {
            publishFailure("renderer_rebuild_prepare", PlayerFailureKind::Run);
            return core::unexpected(std::move(prepared.error()).withContext("command", "rebuild"));
        }
        auto result = commitBundle(*session_, nullptr, std::move(*prepared), activeMode_,
                                   sessionConfig_, false, false);
        if (!result && !isPlayerQuitCancellation(result.error())) {
            publishFailure("renderer_rebuild_commit", PlayerFailureKind::Run);
        }
        return result;
    }
    // Failed: repair the picture only. The prepared content and the audio device are untouched; a
    // pure picture fault may be cleared, while an audio or run fault keeps the application Failed.
    // Restoring presentation resources from the retained content is an engine-side owner
    // capability, so this adapter does not re-read the source to force it.
    if (auto rebuilt = renderer_.rebuild(); !rebuilt) {
        publishFailure("renderer_rebuild", PlayerFailureKind::Presentation);
        return core::unexpected(std::move(rebuilt.error()).withContext("command", "rebuild"));
    }
    if (failureKind_ != PlayerFailureKind::Presentation) {
        rebuildSuccessState_ = player_support::PlayerAppState::Failed;
        return {};
    }
    failureKind_ = PlayerFailureKind::None;
    const bool wasFrozenPlaying = wasPlayingBeforePresentationFault_;
    wasPlayingBeforePresentationFault_ = false;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    const bool realtimeGameplay = gameplay_.has_value();
#else
    constexpr bool realtimeGameplay = false;
#endif
    if (wasFrozenPlaying && pauseSources_.empty() && !realtimeGameplay) {
        // D-14: ordinary playback that a presentation fault froze resumes once from the frozen
        // position because no other reason remains. Realtime gameplay never resumes here: its
        // frozen run waits for an explicit Resume.
        if (auto played = runPlay(); !played) {
            publishFailure("rebuild_resume", PlayerFailureKind::Run);
            return core::unexpected(std::move(played.error()).withContext("command", "rebuild"));
        }
        rebuildSuccessState_ = player_support::PlayerAppState::Playing;
        return {};
    }
    // A run that was playing before the fault but still holds pause reasons, or that belongs to
    // realtime gameplay, stays visibly paused. The remaining reasons are preserved so a later Play
    // still has to release each one.
    rebuildSuccessState_ = (wasFrozenPlaying || !pauseSources_.empty())
                               ? player_support::PlayerAppState::Paused
                               : player_support::PlayerAppState::Loaded;
    return {};
}

auto PlayerController::runPlay() -> core::Result<void> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (gameplay_) {
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_) {
            auto audio = audioSeat_->transport().play();
            if (!audio)
                return core::unexpected(std::move(audio.error()));
        }
        auto control = cuexis::playback::experimental::controlGameplay(
            *session_, playback::GameplayControl::Resume);
        if (!control) {
            // The transport has already accepted Play. Cleanup must not replace the Resume error.
            if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_) {
                stopPlaybackAfterFailure();
            }
            publishFailure("gameplay_play_control", PlayerFailureKind::Run);
            return core::unexpected(std::move(control.error()));
        }
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_)
            return {};
    }
#endif
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        if (auto played = audioSeat_->transport().play(); !played) {
            return core::unexpected(std::move(played.error()).withContext("command", "play"));
        }
        return {};
    }
    // A ChartClock session has no transport: the frame loop resumes from the frozen chart time.
    pendingChartSeekMs_ = chartResumeMs_;
    if (chartClock_.has_value()) {
        chartClock_->markDiscontinuity();
    }
    return {};
}

auto PlayerController::runPause() -> core::Result<void> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (gameplay_) {
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_) {
            auto audio = audioSeat_->transport().pause();
            if (!audio)
                return core::unexpected(std::move(audio.error()));
        }
        auto control = cuexis::playback::experimental::controlGameplay(
            *session_, playback::GameplayControl::Pause);
        if (!control) {
            publishFailure("gameplay_pause_control", PlayerFailureKind::Run);
            return core::unexpected(std::move(control.error()));
        }
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_)
            return {};
    }
#endif
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        if (auto paused = audioSeat_->transport().pause(); !paused) {
            return core::unexpected(std::move(paused.error()).withContext("command", "pause"));
        }
        return {};
    }
    // The frame loop stops sampling the wall clock while the application is not playing, so the
    // frozen chart time is what a later Play resumes from.
    chartResumeMs_ = lastFrame_.chartTimeMs;
    return {};
}

auto PlayerController::runStop() -> core::Result<void> {
    // Legacy compatibility window: PlayerController owns a PlaybackSession, not an ExecutionHost.
    // The production realtime owner may inject stopExecution; that seam must be the only Stop
    // sender on the HostClock path. ChartClock and callers without the seam keep the old branch.
    if (ports_.stopExecution && activeMode_ == playback::PlaybackMode::HostClock) {
        auto stopped = ports_.stopExecution();
        if (!stopped) {
            publishFailure("gameplay_stop_control", PlayerFailureKind::Run);
            return core::unexpected(std::move(stopped.error()).withContext("command", "stop"));
        }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (gameplay_)
            gameplay_->reset(true);
#endif
        return {};
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (gameplay_) {
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_) {
            auto audio = audioSeat_->transport().stop();
            if (!audio)
                return core::unexpected(std::move(audio.error()));
        }
        auto control = cuexis::playback::experimental::controlGameplay(
            *session_, playback::GameplayControl::Stop);
        if (!control) {
            publishFailure("gameplay_stop_control", PlayerFailureKind::Run);
            return core::unexpected(std::move(control.error()));
        }
        gameplay_->reset(true);
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_)
            return {};
    }
#endif
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        if (auto stopped = audioSeat_->transport().stop(); !stopped) {
            return core::unexpected(std::move(stopped.error()).withContext("command", "stop"));
        }
        return {};
    }
    // A ChartClock session rewinds to chart time zero. This is a transport rewind, not the
    // RestartAtZero reload policy, and it publishes one discontinuity.
    return seekChartClock(0.0);
}

auto PlayerController::runSeek(double targetMs) -> core::Result<void> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (gameplay_)
        return core::unexpected(core::Error{"player.arguments.unknown",
                                            "Gameplay seek requires an explicit typed Tick"});
#endif
    // The application layer does not know the playable duration; the audio transport enforces the
    // upper bound against the decoded clip, and a ChartClock session has no duration to check.
    if (auto valid = player_support::validateSeekTargetMs(targetMs, -1.0); !valid) {
        return core::unexpected(std::move(valid.error()).withContext("command", "seek"));
    }
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        return seekAudio(targetMs);
    }
    return seekChartClock(targetMs);
}

auto PlayerController::reconnectAudioForRetry() -> core::Result<void> {
    if (activeMode_ != playback::PlaybackMode::CuexisAudio) {
        return {};
    }
    if (!activeClip_.has_value()) {
        return core::unexpected(core::Error{"player.command.retry_unavailable",
                                            "Retry has no healthy decoded audio clip to reuse"});
    }
    bool unhealthy = audioSeat_ == nullptr;
    if (audioSeat_ != nullptr) {
        const auto sample = audioSeat_->transport().snapshot();
        unhealthy = sample.source.state == audio::PlaybackState::Error ||
                    sample.source.state == audio::PlaybackState::Empty;
    }
    if (!unhealthy) {
        return {};
    }
    if (audioSeat_ != nullptr) {
        if (auto unloaded = audioSeat_->unload(); !unloaded) {
            logger_.warn("player.audio", "The failed audio seat could not be closed for Retry");
        }
        audioSeat_.reset();
    }
    auto opened = ports_.openAudio(*activeClip_, gain_, 0.0);
    if (!opened) {
        return core::unexpected(std::move(opened.error()).withContext("command", "retry"));
    }
    audioSeat_ = std::move(*opened);
    return {};
}

auto PlayerController::rewindRunToZero() -> core::Result<void> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (gameplay_) {
        // A retry is a new run: judge/input/score state resets with the run.
        gameplay_->reset(true);
    }
#endif
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        if (auto stopped = audioSeat_->transport().stop(); !stopped) {
            return core::unexpected(std::move(stopped.error()).withContext("command", "retry"));
        }
    }
    lastFrame_ = {};
    lastSourcePositionMs_ = 0.0;
    chartResumeMs_ = 0.0;
    pendingChartSeekMs_ = 0.0;
    if (chartClock_.has_value()) {
        chartClock_->markDiscontinuity();
    }
    return {};
}

void PlayerController::recordPendingPauseTerminals(std::optional<core::Error> failure) noexcept {
    // The allocation is bookkeeping only; a failure to record it must not change the transaction's
    // own result or throw out of a command entry.
    try {
        for (const auto source : pendingPauseSources_)
            pendingPauseTerminals_.push_back(PendingPauseTerminal{source, failure});
    } catch (...) {
    }
}

auto PlayerController::runRetry() -> core::Result<void> {
    if (session_ == nullptr) {
        return core::unexpected(
            core::Error{"player.command.not_loaded", "Retry needs prepared active content"});
    }
    // Retry is a command transaction like Load/Reload/Rebuild: it reuses the prepared content and
    // the device path to start a new run. Marking the application owned makes the qualified
    // independent Pause register against the future run while everything else is rejected with the
    // stable transaction error, and the commit below binds those pending reasons to the new
    // runEpoch instead of clearing them.
    TransactionGuard guard{transactionInProgress_};
    // A retry that cannot restore its devices or start the new run publishes Failed; it never
    // leaves the application advertised as Playing/Paused after the old transport was stopped.
    const auto fail = [this](core::Error error, PlayerFailureKind kind) -> core::Result<void> {
        if (!isPlayerQuitCancellation(error)) {
            publishFailure("retry", kind);
        }
        return core::unexpected(std::move(error).withContext("command", "retry"));
    };
    if (auto reconnected = reconnectAudioForRetry(); !reconnected) {
        return fail(std::move(reconnected.error()), PlayerFailureKind::Audio);
    }
    if (auto rewound = rewindRunToZero(); !rewound) {
        return fail(std::move(rewound.error()), PlayerFailureKind::Audio);
    }
    // An independent pause accepted before commit wins: the new run is visible already paused and
    // no frame or audio sample is emitted first.
    if (!pendingPauseSources_.empty()) {
        return {};
    }
    if (auto played = runPlay(); !played) {
        return fail(std::move(played.error()), PlayerFailureKind::Run);
    }
    return {};
}

auto PlayerController::seekChartClock(double targetMs) -> core::Result<void> {
    pendingChartSeekMs_ = targetMs;
    chartResumeMs_ = targetMs;
    if (chartClock_.has_value()) {
        chartClock_->markDiscontinuity();
    }
    return {};
}

auto PlayerController::seekAudio(double targetMs) -> core::Result<void> {
    auto sourceUs = player_support::reverseSeekSourcePositionFromMs(
        targetMs, timingOffsetMs_, sessionConfig_.outputCorrectionUs);
    if (!sourceUs) {
        return core::unexpected(std::move(sourceUs.error()).withContext("command", "seek"));
    }
    if (*sourceUs < 0) {
        return core::unexpected(
            core::Error{"player.command.seek_outside",
                        "The corrected seek source is outside the playable range"}
                .withContext("target_ms", std::to_string(targetMs)));
    }
    auto& transport = audioSeat_->transport();
    if (auto sought = transport.seekMs(static_cast<double>(*sourceUs) / 1000.0); !sought) {
        return core::unexpected(std::move(sought.error()).withContext("command", "seek"));
    }
    return {};
}

auto PlayerController::commitBundle(playback::PlaybackSession& session,
                                    std::unique_ptr<playback::PlaybackSession> adopt,
                                    playback::PreparedPlayback&& prepared,
                                    playback::PlaybackMode mode,
                                    player_support::ResolvedSessionConfig config,
                                    bool restartTimeline, bool keepPaused) -> core::Result<void> {
    // Step 1: validate the content metadata and freeze this operation's time and configuration.
    const auto* info = prepared.contentInfo();
    if (info == nullptr) {
        return core::unexpected(core::Error{"player.playback.prepared_invalid",
                                            "Prepared Playback content metadata is unavailable"});
    }
    const auto timingOffsetMs = info->timingOffsetMs;
    if (!std::isfinite(timingOffsetMs)) {
        return core::unexpected(core::Error{"player.playback.timing_offset_invalid",
                                            "The prepared timing offset must be finite"});
    }
    // Captured before the frame record is reset, because a keeping transaction resumes here.
    const double preservedChartTimeMs = lastFrame_.chartTimeMs;
    std::optional<playback::RuntimeTimeline> nextTimeline;
    if (timeline_.has_value()) {
        nextTimeline = *timeline_;
        if (auto reset = nextTimeline->reset(timingOffsetMs); !reset) {
            return core::unexpected(std::move(reset.error()));
        }
    } else {
        auto created = playback::RuntimeTimeline::create(timingOffsetMs);
        if (!created) {
            return core::unexpected(std::move(created.error()));
        }
        nextTimeline = std::move(*created);
    }

    // Step 2: prepare the renderer candidate and the audio replacement. Nothing is activated yet.
    auto candidate = renderer_.prepare(prepared, {.enableDebugPass = true});
    if (!candidate) {
        return core::unexpected(
            std::move(candidate.error()).withContext("operation", "prepare_presentation"));
    }

    const bool needsAudio = mode == playback::PlaybackMode::CuexisAudio;
    const bool seatMatchesMode = audioSeat_ != nullptr && activeMode_ == mode;
    audio::PlaybackState seatState = audio::PlaybackState::Empty;
    if (seatMatchesMode) {
        seatState = audioSeat_->transport().snapshot().source.state;
    }
    const bool currentSeatReusable = seatMatchesMode && seatState != audio::PlaybackState::Empty &&
                                     seatState != audio::PlaybackState::Error;
    const bool deviceChanges = needsAudio ? !currentSeatReusable : (audioSeat_ != nullptr);
    const bool sameDeviceReplacement = needsAudio && !deviceChanges && audioSeat_ != nullptr;
    // The source position the new stream must start at, whether it replaces the stream on the
    // current device or is the first stream of a freshly opened one.
    const double startPositionMs = restartTimeline ? 0.0 : lastSourcePositionMs_;

    // Failure cleanup. A same-device failure keeps the seat object (now silent) so the published
    // A handle remains valid for Retry/Reload; a newly opened seat is explicitly unloaded and
    // destroyed before its clip is removed.
    const auto retireCurrentSeat = [this]() noexcept {
        if (audioSeat_ == nullptr) {
            return;
        }
        try {
            if (auto unloaded = audioSeat_->unload(); unloaded) {
                return;
            }
        } catch (...) {
        }
        logger_.warn("player.audio", "The failed replacement audio seat could not be unloaded");
        audioSeat_.reset();
    };
    const auto cancelStagedReplacement = [&]() noexcept {
        if (!sameDeviceReplacement || audioSeat_ == nullptr) {
            return;
        }
        if (auto cancelled = audioSeat_->cancelReplacement(); !cancelled) {
            logger_.warn("player.audio", "A staged audio replacement could not be cancelled");
            retireCurrentSeat();
        }
    };
    const auto releaseStagedSeat = [this](std::unique_ptr<PlayerAudioSeat>& seat) noexcept {
        if (seat == nullptr) {
            return;
        }
        try {
            if (auto unloaded = seat->unload(); !unloaded) {
                logger_.warn("player.audio", "An uncommitted audio device could not be unloaded");
            }
        } catch (...) {
            logger_.warn("player.audio", "Uncommitted audio device cleanup threw an exception");
        }
        seat.reset();
    };

    std::optional<audio::AudioClipHandle> replacementClip;
    if (needsAudio) {
        auto clip = ports_.prepareClip(prepared, audioStore_);
        if (!clip) {
            renderer_.discard(std::move(*candidate));
            return core::unexpected(std::move(clip.error()).withContext("stage", "audio_prepare"));
        }
        replacementClip = *clip;
        // A same-device replacement completes its stream preparation here, so no allocation is
        // deferred until after the previous stream is closed.
        if (sameDeviceReplacement) {
            if (auto staged = audioSeat_->prepareReplacement(*replacementClip, startPositionMs);
                !staged) {
                cancelStagedReplacement();
                discardClip(replacementClip);
                renderer_.discard(std::move(*candidate));
                return core::unexpected(
                    std::move(staged.error()).withContext("stage", "audio_prepare"));
            }
        }
    }

    // Step 3: precheck every owner, generation, and token. Nothing after this point may fail
    // because a candidate went stale.
    if (auto accepted = renderer_.accepts(*candidate); !accepted) {
        cancelStagedReplacement();
        discardClip(replacementClip);
        renderer_.discard(std::move(*candidate));
        return core::unexpected(std::move(accepted.error()).withContext("stage", "precheck"));
    }

    // Reload commits silently paused. Make the outgoing stream silent before any switch: the
    // transport's replacement activation preserves Playing, and a worker operation may have
    // pumped a Quit while waiting. Nothing after a wait may restart playback.
    if (keepPaused && audioSeat_ != nullptr) {
        const auto before = audioSeat_->transport().snapshot().source.state;
        if (before == audio::PlaybackState::Playing) {
            if (auto paused = audioSeat_->transport().pause(); !paused) {
                auto error = std::move(paused.error());
                retireCurrentSeat();
                discardClip(replacementClip);
                renderer_.discard(std::move(*candidate));
                if (!isPlayerQuitCancellation(error)) {
                    publishFailure("audio_pause", PlayerFailureKind::Audio);
                }
                return core::unexpected(std::move(error).withContext("stage", "audio_pause"));
            }
        }
    }

    // Step 4: activate audio. This is the last step allowed to fail on a physical device.
    std::unique_ptr<PlayerAudioSeat> stagedSeat;
    if (needsAudio && deviceChanges) {
        auto opened = ports_.openAudio(replacementClip, gain_, startPositionMs);
        if (!opened) {
            auto error = std::move(opened.error());
            discardClip(replacementClip);
            renderer_.discard(std::move(*candidate));
            if (!isPlayerQuitCancellation(error)) {
                publishFailure("audio_activation", PlayerFailureKind::Audio);
            }
            return core::unexpected(std::move(error).withContext("stage", "audio_activate"));
        }
        stagedSeat = std::move(*opened);
    } else if (sameDeviceReplacement) {
        if (auto activated = audioSeat_->activateReplacement(); !activated) {
            auto error = std::move(activated.error());
            if (auto cancelled = audioSeat_->cancelReplacement(); !cancelled) {
                logger_.warn("player.audio", "A failed audio replacement could not be cancelled");
                retireCurrentSeat();
            } else {
                const auto after = audioSeat_->transport().snapshot().source.state;
                if (after == audio::PlaybackState::Playing ||
                    after == audio::PlaybackState::Error) {
                    retireCurrentSeat();
                }
            }
            discardClip(replacementClip);
            renderer_.discard(std::move(*candidate));
            if (!isPlayerQuitCancellation(error)) {
                publishFailure("audio_activation", PlayerFailureKind::Audio);
            }
            return core::unexpected(std::move(error).withContext("stage", "audio_activate"));
        }
    }

    // Step 5: the no-failure content exchange.
    if (auto committed = session.commit(std::move(prepared)); !committed) {
        auto error = std::move(committed.error());
        if (stagedSeat != nullptr) {
            releaseStagedSeat(stagedSeat);
        } else if (needsAudio && audioSeat_ != nullptr) {
            retireCurrentSeat();
        }
        discardClip(replacementClip);
        renderer_.discard(std::move(*candidate));
        publishFailure("commit", PlayerFailureKind::Run);
        return core::unexpected(std::move(error).withContext("stage", "commit"));
    }
    // A ChartClock scene publishes its tail with the committed descriptor. The session already
    // owns B, so any later error must preserve B as the controller's current content.
    auto presentationEnd = mode == playback::PlaybackMode::ChartClock
                               ? queryPresentationEnd(session)
                               : core::Result<std::optional<double>>{std::nullopt};
    std::optional<core::Error> postCommitError;
    if (!presentationEnd) {
        // Session::commit has already made B the current content. Preserve B and finish the
        // ownership exchange before reporting the invalid endpoint; attempting to expose A again
        // would leave the session, renderer, audio seat, and controller bookkeeping mixed.
        postCommitError.emplace(
            std::move(presentationEnd.error()).withContext("stage", "presentation_end"));
    }
    renderer_.activate(std::move(*candidate));

    // Step 6: publish the active bundle, the effective settings, and one discontinuity.
    if (adopt != nullptr) {
        session_ = std::move(adopt);
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (ports_.gameplay) {
        if (!gameplay_)
            gameplay_.emplace(*ports_.gameplay);
        gameplay_->reset(restartTimeline);
        const auto control = !keepPaused && state_ == player_support::PlayerAppState::Playing
                                 ? playback::GameplayControl::Resume
                                 : playback::GameplayControl::Pause;
        auto controlled = cuexis::playback::experimental::controlGameplay(*session_, control);
        if (!controlled) {
            auto error = std::move(controlled.error()).withContext("stage", "gameplay_control");
            if (!postCommitError) {
                postCommitError.emplace(std::move(error));
            } else {
                logger_.warn("player.command", "Gameplay control also failed after Session commit");
            }
        }
    }
#endif
    timeline_ = std::move(*nextTimeline);
    chartClock_.emplace(timingOffsetMs);
    activeMode_ = mode;
    sessionConfig_ = config;
    timingOffsetMs_ = timingOffsetMs;
    presentationEndMs_ = presentationEnd ? *presentationEnd : std::nullopt;
    // A ChartClock bundle has no transport to reposition, so the frame loop rebases the chart
    // clock on its next sample: to zero for a restart, or to the pre-transaction time for a keep.
    if (mode == playback::PlaybackMode::ChartClock) {
        const double targetMs = restartTimeline ? 0.0 : preservedChartTimeMs;
        pendingChartSeekMs_ = targetMs;
        chartResumeMs_ = targetMs;
    } else {
        pendingChartSeekMs_.reset();
        chartResumeMs_ = 0.0;
    }
    // The frame record stays as it was: it is the last frame the session actually received, and it
    // is both the reload target and the discontinuity the next frame must be measured against.
    // Clearing it here would claim a frame the session never saw.
    if (restartTimeline) {
        lastSourcePositionMs_ = 0.0;
    }
    if (deviceChanges || (needsAudio && audioSeat_ == nullptr)) {
        // The previous device is released only after the new stream is active. A release failure
        // cannot roll the committed bundle back, so it is reported and the transaction stands.
        if (audioSeat_ != nullptr && audioSeat_ != stagedSeat) {
            if (auto unloaded = audioSeat_->unload(); !unloaded) {
                logger_.warn("player.audio", "The previous audio device could not be released");
            }
        }
        audioSeat_ = std::move(stagedSeat);
    }

    const auto previousClip = activeClip_;
    activeClip_ = replacementClip;
    if (previousClip.has_value() && (!activeClip_.has_value() || *previousClip != *activeClip_)) {
        if (auto removed = audioStore_.remove(*previousClip); !removed) {
            logger_.warn("player.audio", "The previous audio clip could not be removed");
        }
    }

    bundleReplaced_ = true;
    const auto identity = player_support::resolvedSessionConfigIdentity(sessionConfig_);
    logger_.info("player.config", std::string{"Session identity "} + identityText(identity));
    hasActiveContent_ = true;
    if (auto chartInfo = session_->chartInfo(); chartInfo) {
        if (chartInfo->objectCount == 0) {
            logger_.warn("player.chart", "The committed chart contains no objects");
        }
        logger_.info("player.playback",
                     std::string{"Prepared objects: "} + std::to_string(chartInfo->objectCount) +
                         ", behaviors: " + std::to_string(chartInfo->behaviorCount) +
                         ", resources: " + std::to_string(chartInfo->resourceCount));
    } else {
        logger_.warn("player.playback", "Committed chart metadata is unavailable");
    }
    if (postCommitError) {
        // B is fully owned and published now. Keep the controller's run flags consistent with a
        // failed committed run instead of returning while the old run's flags still appear valid.
        runEndReason_ = PlayerRunEndReason::None;
        pauseSources_.clear();
        stopPlaybackAfterFailure();
        const auto stage = errorContextValue(*postCommitError, "stage");
        publishFailure(stage.empty() ? "post_commit" : stage, PlayerFailureKind::Run);
        return core::unexpected(std::move(*postCommitError));
    }
    return {};
}

auto PlayerController::shutdown() -> core::Result<void> {
    core::Result<void> first = {};
    if (audioSeat_ != nullptr) {
        if (auto unloaded = audioSeat_->unload(); !unloaded) {
            first = core::unexpected(std::move(unloaded.error()));
        }
        audioSeat_.reset();
    }
    if (activeClip_.has_value()) {
        if (auto removed = audioStore_.remove(*activeClip_); !removed) {
            if (first.has_value()) {
                first = core::unexpected(std::move(removed.error()));
            }
        }
        activeClip_.reset();
    }
    if (session_ != nullptr) {
        if (auto unloaded = session_->unload(); !unloaded) {
            if (first.has_value()) {
                first = core::unexpected(std::move(unloaded.error()));
            }
        }
    }
    // The application owns no bundle after this point, so no later command may report content.
    hasActiveContent_ = false;
    lockedSourceLocator_.reset();
    pauseSources_.clear();
    pendingPauseSources_.clear();
    newRunTransaction_ = false;
    failureKind_ = PlayerFailureKind::None;
    wasPlayingBeforePresentationFault_ = false;
    rebuildSuccessState_.reset();
    presentationEndMs_.reset();
    state_ = player_support::PlayerAppState::Empty;
    return first;
}

} // namespace cuexis::player
