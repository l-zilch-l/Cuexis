#include "player_control.hpp"

#include "../../execution_host/frame_target.hpp"
#include "frame_diagnostics.hpp"
#include "player_log.hpp"
#include "snapshot_scene.hpp"
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
#include "scripted_playback_trace.hpp"
#endif

#include <cuexis/render/render_scene.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

namespace cuexis::player {

constexpr std::uint32_t smokeTestFrameCount = 6;
constexpr std::uint32_t audioSmokeTestFrameCount = 90;
constexpr std::size_t chartInputMaxBytes = 16U * 1024U * 1024U;
constexpr std::array<double, smokeTestFrameCount> presentationSmokeTimes{0.0,    625.0,  1250.0,
                                                                         1750.0, 1750.0, 625.0};

// Wall clock for a ChartClock session. A seek or a resume rebases the origin so the sampled chart
// time continues from the requested target.
class PlayerClock final {
  public:
    using Clock = std::chrono::steady_clock;

    [[nodiscard]] double nextChartTime(bool deterministic, std::uint32_t frameIndex) {
        if (deterministic) {
            last_ = presentationSmokeTimes[std::min<std::size_t>(
                frameIndex, presentationSmokeTimes.size() - 1U)];
            return last_;
        }
        last_ = base_ + elapsedMs();
        return last_;
    }

    void rebase(double targetMs) noexcept {
        base_ = targetMs - elapsedMs();
        last_ = targetMs;
    }

    [[nodiscard]] double lastChartTime() const noexcept {
        return last_;
    }

  private:
    [[nodiscard]] double elapsedMs() const noexcept {
        return std::chrono::duration<double, std::milli>(Clock::now() - started_).count();
    }

    const Clock::time_point started_{Clock::now()};
    double base_{};
    double last_{};
};

struct NullJudgeSystem final {
    void update(double) const noexcept {}
};

auto runPlayerFrameLoop(PlayerFrameLoop& input) -> core::Result<void> {
    PlayerClock clock;
    const NullJudgeSystem judgeSystem;
    const auto diagnosticsStarted = std::chrono::steady_clock::now();
    std::uint32_t renderedFrames = 0;
    PlayerFpsMeter fpsMeter;
    bool quitRequested = false;
    bool traceReloadFrame = false;
    std::string reloadError;
    bool newFailure = false;
    playback::FrameSnapshot snapshot;
    std::optional<playback::experimental::LaidOutFrame> laidOutFrame;
    render::RenderScene scene;
    auto& controller = input.controller;
    using playback::detail::describeFrameTarget;
    using playback::detail::sameFrameTarget;
    using playback::experimental::FrameTarget;
    const bool layoutPath = input.layoutBinding != nullptr && input.layoutBinding->valid();
    if (layoutPath && input.layoutBinding->renderer != &input.renderer) {
        return core::unexpected(playback::detail::layoutUnsupported("renderer_mismatch"));
    }
    const auto readTarget = [&]() -> core::Result<FrameTarget> {
        if (layoutPath && input.readFrameTarget) {
            return input.readFrameTarget();
        }
        auto drawable = input.surface.drawableSize();
        if (!drawable) {
            return core::unexpected(
                std::move(drawable.error()).withContext("operation", "query_drawable_size"));
        }
        return fullDrawableTarget(*drawable, input.rotation);
    };
    const auto targetChanged = [&](const FrameTarget& requested, const FrameTarget& current) {
        if (sameFrameTarget(requested, current)) {
            return false;
        }
        input.logger.info("host.rpa.context_stale",
                          "frame_target_changed requested=" + describeFrameTarget(requested) +
                              " current=" + describeFrameTarget(current));
        return true;
    };

    const auto windowQuitRequested = [&]() noexcept {
        return input.inputPump != nullptr && input.inputPump->quitRequested();
    };
    const auto requestQuitIfObserved = [&]() noexcept -> bool {
        if (!windowQuitRequested()) {
            return false;
        }
        quitRequested = true;
        return true;
    };
    const auto noteRetryRejection = [&]() {
        if (input.inputPump != nullptr && input.inputPump->takeRetryRejection()) {
            input.logger.warn("player.command",
                              "Input action rejected: player.command.transaction_in_progress");
        }
    };
    // A Retry observed while an audio wait was running becomes an ordinary command only after the
    // waiting transaction has returned and released its guard. Repeated R presses from that wait
    // are already collapsed by the pump into one call here; a Retry observed while this call waits
    // is rejected instead of starting a second transaction.
    const auto applyPendingWindowRetry = [&](bool& frameSuperseded) {
        if (input.inputPump == nullptr || windowQuitRequested() ||
            !input.inputPump->beginPendingRetry()) {
            return;
        }
        frameSuperseded = true;
        auto retried =
            controller.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Retry});
        input.inputPump->endRetryHandling();
        noteRetryRejection();
        if (requestQuitIfObserved()) {
            return;
        }
        if (!retried) {
            input.logger.warn("player.command", std::string{"Input action rejected: "} +
                                                    std::string{retried.error().code()});
        } else {
            input.logger.info("player.input", "Applied user action: retry");
        }
    };

    // Samples the active clock and advances the timeline. Called once per frame, and again when a
    // command inside a hook replaced the active bundle.
    const auto advanceFrame = [&](playback::RuntimeFrame& frame,
                                  audio::AudioClockSnapshot& audioClock) -> core::Result<void> {
        if (auto* audio = controller.audio(); audio != nullptr) {
            auto serviced = audio->transport().service();
            if (requestQuitIfObserved()) {
                return {};
            }
            if (!serviced) {
                return core::unexpected(std::move(serviced.error()));
            }
            auto rebound = audio->recheckBoundDevice();
            if (requestQuitIfObserved()) {
                return {};
            }
            if (!rebound) {
                return core::unexpected(std::move(rebound.error()));
            }
            audioClock = audio->transport().snapshot();
            controller.observeTransport(audioClock.source);
            auto consumedSource = audioClock.source;
            if (controller.sessionConfig().outputCorrectionUs != 0) {
                auto corrected = player_support::correctConsumedAudioPositionMs(
                    consumedSource.positionMs, controller.sessionConfig().outputCorrectionUs);
                if (!corrected) {
                    return core::unexpected(std::move(corrected.error()));
                }
                consumedSource.positionMs = *corrected;
            }
            auto advanced = controller.timeline().advance(consumedSource);
            if (!advanced) {
                return core::unexpected(std::move(advanced.error()));
            }
            frame = *advanced;
            return {};
        }
        double chartTimeMs = 0.0;
        if (auto target = controller.consumeChartSeekTarget(); target.has_value()) {
            clock.rebase(*target);
            chartTimeMs = *target;
        } else if (controller.state() == player_support::PlayerAppState::Playing) {
            chartTimeMs = clock.nextChartTime(input.smokeTest, renderedFrames);
        } else {
            chartTimeMs = clock.lastChartTime();
        }
        auto source = controller.chartClock().sample(chartTimeMs);
        if (!source) {
            return core::unexpected(std::move(source.error()));
        }
        auto advanced = controller.timeline().advance(*source);
        if (!advanced) {
            return core::unexpected(std::move(advanced.error()));
        }
        frame = *advanced;
        return {};
    };

    while (!quitRequested) {
        if (requestQuitIfObserved()) {
            // Quit observed while the previous transaction waited owns the process. The old
            // transaction has already cleaned up; never start another run or draw a frame.
            break;
        }
        bool frameSuperseded = false;
        applyPendingWindowRetry(frameSuperseded);
        if (requestQuitIfObserved()) {
            break;
        }
        if (frameSuperseded) {
            // A coalesced Retry opened a new run. Poll the window again before advancing/rendering
            // so deferred normal events are processed against the new run.
            continue;
        }
        // The discontinuity the session last received. A command below may replace the bundle, and
        // the frame this iteration delivers is then the first frame of a new discontinuity.
        const auto deliveredDiscontinuityId = controller.lastRuntimeFrame().timeDiscontinuityId;
        auto observedInput =
            input.inputPump != nullptr ? input.inputPump->pollInput() : input.surface.pollInput();
        if (!observedInput) {
            return core::unexpected(std::move(observedInput.error()));
        }
        // Check the whole SDL batch before dispatching anything that can open a device.
        if (observedInput->quitRequested ||
            std::find(observedInput->actions.begin(), observedInput->actions.end(),
                      PlayerInputAction::Quit) != observedInput->actions.end()) {
            quitRequested = true;
            break;
        }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        auto* gameplay = controller.gameplay();
        bool admitGameplayInput = controller.state() == player_support::PlayerAppState::Playing &&
                                  !observedInput->focusLost;
        if (gameplay && observedInput->focusLost &&
            controller.state() == player_support::PlayerAppState::Playing) {
            auto paused =
                controller.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Pause});
            if (requestQuitIfObserved()) {
                break;
            }
            if (!paused)
                return core::unexpected(std::move(paused.error()));
            applyPendingWindowRetry(frameSuperseded);
            if (requestQuitIfObserved()) {
                break;
            }
            if (frameSuperseded) {
                continue;
            }
        }
#endif
        // Every user action enters through the same command entry as the smoke scripts. A rejected
        // action is a warning, not a failure: pressing Pause before content exists must not stop
        // the player.
        bool retryConsumedThisRound = false;
        for (const auto action : observedInput->actions) {
            if (retryConsumedThisRound) {
                if (action == PlayerInputAction::Retry) {
                    input.logger.warn(
                        "player.command",
                        "Input action rejected: player.command.transaction_in_progress");
                }
                // The remaining actions belong to the round superseded by Retry; do not carry
                // them into the run this Retry opens.
                continue;
            }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            if (gameplay && observedInput->focusLost)
                continue;
            // Seek must reach the same admission check as a controller request. The replay
            // adapter's exact seek is not a window command.
            if (gameplay)
                admitGameplayInput = false;
#endif
            auto command = playerCommandForInput(action, controller.state(),
                                                 controller.lastRuntimeFrame().chartTimeMs);
            const bool retryCommand = command.kind == player_support::PlayerCommandKind::Retry;
            if (retryCommand) {
                retryConsumedThisRound = true;
                if (input.inputPump != nullptr) {
                    input.inputPump->beginRetryHandling();
                }
            }
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            const bool measuredPlay = command.kind == player_support::PlayerCommandKind::Play;
            if (input.measurementTrace &&
                (action == PlayerInputAction::PlayPause || action == PlayerInputAction::Reload)) {
                if (measuredPlay && controller.state() != player_support::PlayerAppState::Paused)
                    input.measurementTrace->begin("play");
                else
                    input.measurementTrace->action(action == PlayerInputAction::Reload,
                                                   controller.state() ==
                                                       player_support::PlayerAppState::Paused);
            }
#endif
            auto applied = controller.apply(std::move(command));
            if (retryCommand && input.inputPump != nullptr) {
                input.inputPump->endRetryHandling();
                noteRetryRejection();
            }
            if (requestQuitIfObserved()) {
                break;
            }
            // The old transaction has returned and cleared transactionInProgress here, so a Retry
            // collected during its wait can enter the ordinary command admission path.
            applyPendingWindowRetry(frameSuperseded);
            if (requestQuitIfObserved()) {
                break;
            }
            if (!applied) {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                if (input.measurementTrace && input.measurementTrace->active() && !frameSuperseded)
                    return core::unexpected(std::move(applied.error()));
#endif
                input.logger.warn("player.command", std::string{"Input action rejected: "} +
                                                        std::string{applied.error().code()});
                if (action == PlayerInputAction::Reload && input.presentReloadFailure &&
                    controller.state() == player_support::PlayerAppState::Failed) {
                    reloadError = applied.error().code();
                    newFailure = true;
                    traceReloadFrame = false;
                }
            } else {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                if (input.measurementTrace)
                    input.measurementTrace->confirmed();
                if (input.measurementTrace && (measuredPlay || action == PlayerInputAction::Reload))
                    input.measurementTrace->resumed();
#endif
                if (action == PlayerInputAction::Reload)
                    traceReloadFrame = true;
                input.logger.info("player.input", std::string{"Applied user action: "} +
                                                      std::string{playerInputActionName(action)});
            }
            if (frameSuperseded) {
                // Do not apply the rest of this old-run batch after a pending Retry replaced it.
                break;
            }
        }
        if (requestQuitIfObserved()) {
            break;
        }
        if (frameSuperseded) {
            // Do not advance or submit a frame from the run that the pending Retry replaced.
            continue;
        }
        // Retain the prepared bundle for recovery without advancing or resubmitting its last
        // frame. Keep polling the same window, including while minimized or after a bad retry.
        if (!reloadError.empty()) {
            if (controller.state() == player_support::PlayerAppState::Failed) {
                auto size = input.surface.drawableSize();
                if (!size)
                    return core::unexpected(std::move(size.error()));
                if (size->width > 0 && size->height > 0) {
                    if (auto drawn = input.presentReloadFailure(reloadError, *size, newFailure);
                        !drawn)
                        return drawn;
                    newFailure = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds{16});
                continue;
            }
            reloadError.clear();
        }
        // A natural no-audio end is a run terminal, not a process terminal. Keep the window and
        // its event loop alive for Quit/recovery, but do not keep advancing or presenting the
        // completed run. The fixed-frame smoke harnesses intentionally remain a visual probe and
        // keep their established frame cadence.
        if (!input.smokeTest && !input.audioSmokeTest &&
            controller.state() == player_support::PlayerAppState::Stopped &&
            controller.runEndReason() == PlayerRunEndReason::NaturalEnd) {
            std::this_thread::sleep_for(std::chrono::milliseconds{8});
            continue;
        }

        if (input.hooks.beforeAudioService) {
            auto stepped = input.hooks.beforeAudioService(renderedFrames);
            if (requestQuitIfObserved()) {
                break;
            }
            if (!stepped) {
                return core::unexpected(std::move(stepped.error()));
            }
        }

        audio::AudioClockSnapshot audioClockSnapshot;
        playback::RuntimeFrame advancedFrame{};
        if (traceReloadFrame)
            input.logger.info("player.reload.frame", "Begin audio service and timeline advance");
        // Load and commands already applied before this sample are reflected in it. Only a
        // replacement during the advance or its hook can invalidate the sample below.
        static_cast<void>(controller.consumeBundleReplaced());
        auto advanceResult = advanceFrame(advancedFrame, audioClockSnapshot);
        if (requestQuitIfObserved()) {
            break;
        }
        if (traceReloadFrame)
            input.logger.info("player.reload.frame", "Audio service and timeline advance returned");
        core::Result<playback::RuntimeFrame> runtimeFrameResult =
            advanceResult ? core::Result<playback::RuntimeFrame>{advancedFrame}
                          : core::unexpected(std::move(advanceResult.error()));
        if (input.hooks.afterTimelineAdvance) {
            PlayerClockContext clockContext{.renderedFrames = renderedFrames,
                                            .controller = controller,
                                            .renderer = input.renderer,
                                            .runtimeFrame = runtimeFrameResult,
                                            .audioClock = audioClockSnapshot,
                                            .logger = input.logger};
            auto stepped = input.hooks.afterTimelineAdvance(clockContext);
            if (requestQuitIfObserved()) {
                break;
            }
            if (!stepped) {
                return core::unexpected(std::move(stepped.error()));
            }
        }
        if (!runtimeFrameResult) {
            return core::unexpected(std::move(runtimeFrameResult.error()));
        }
        // A transaction inside the hook replaced the active bundle, so this frame must belong to
        // the new content rather than to the bundle that was active when the frame started.
        if (controller.consumeBundleReplaced()) {
            auto refreshed = advanceFrame(advancedFrame, audioClockSnapshot);
            if (requestQuitIfObserved()) {
                break;
            }
            if (!refreshed) {
                return core::unexpected(std::move(refreshed.error()));
            }
            // The re-advanced frame is the one the session receives, so it carries the first frame
            // of the new bundle. When it also carries a new discontinuity it must report a zero
            // delta, exactly like any other first frame after a discontinuity: the session compares
            // it against the frame the previous iteration delivered, not against the superseded
            // sample this iteration took first.
            if (advancedFrame.timeDiscontinuityId != deliveredDiscontinuityId) {
                advancedFrame.simulationDeltaTimeMs = 0.0;
            }
            runtimeFrameResult = advancedFrame;
        }
        const auto runtimeFrame = *runtimeFrameResult;
        judgeSystem.update(runtimeFrame.chartTimeMs);
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (auto* adapter = controller.gameplay(); adapter) {
            if (controller.state() == player_support::PlayerAppState::Playing) {
                auto score = adapter->step(controller.session(),
                                           admitGameplayInput ? *observedInput : PlayerInput{},
                                           runtimeFrame);
                if (!score)
                    return core::unexpected(std::move(score.error()));
                input.logger.info("player.gameplay",
                                  "H=" + std::to_string(adapter->horizon().value) +
                                      " score=" + std::to_string(score->score) +
                                      " combo=" + std::to_string(score->combo) +
                                      " hits=" + std::to_string(score->hits) + " misses=" +
                                      std::to_string(score->misses) + " completeReplay=same");
            }
        } else
#endif
            if (auto result = controller.session().update(runtimeFrame); !result)
            return core::unexpected(std::move(result.error()));
        // Only the frame accepted by Playback can complete the run. A hook can replace the
        // sample or install a new bundle, and a failed update cannot confirm the endpoint.
        controller.noteRuntimeFrame(runtimeFrame);
        if (requestQuitIfObserved()) {
            break;
        }

        auto frameTarget = readTarget();
        if (traceReloadFrame)
            input.logger.info("player.reload.frame", "Runtime update returned");
        if (!frameTarget) {
            return core::unexpected(std::move(frameTarget.error()));
        }
        const auto [width, height] = frameTarget->extent;
        if (auto resized = input.renderer.resize(width, height); !resized) {
            return core::unexpected(
                std::move(resized.error()).withContext("operation", "resize_presentation"));
        }
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        if (input.measurementTrace)
            input.measurementTrace->confirmed("resize");
#endif
        laidOutFrame.reset();
        if (layoutPath) {
            auto extracted = playback::experimental::extractLaidOutFrame(
                controller.session(), *frameTarget, {}, input.framingRequest);
            if (!extracted) {
                return core::unexpected(std::move(extracted.error()));
            }
            laidOutFrame = std::move(*extracted);
            if (!laidOutFrame)
                continue; // an empty target or an empty selected layout presents nothing
        } else if (auto result = controller.session().extractFrame(
                       {.width = width, .height = height}, snapshot);
                   !result) {
            return core::unexpected(std::move(result.error()));
        }
        const playback::FrameSnapshot& frameSnapshot =
            layoutPath ? laidOutFrame->snapshot() : snapshot;

        scene.clear();
        if (traceReloadFrame)
            input.logger.info("player.reload.frame", "Frame extraction returned");
        if (input.debugAxes)
            if (auto result = appendSnapshotAxes(frameSnapshot, scene); !result) {
                return core::unexpected(std::move(result.error()));
            }
        if (input.diagnostics != nullptr) {
            input.diagnostics->captureFrame(renderedFrames, runtimeFrame, frameSnapshot);
            if (auto* audio = controller.audio(); audio != nullptr) {
                const double wallClockMs =
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                              diagnosticsStarted)
                        .count();
                input.diagnostics->captureAudio(renderedFrames, wallClockMs, audioClockSnapshot,
                                                audio->transport().metrics());
            }
        }

        if (input.hooks.beforeSubmit) {
            auto stepped = input.hooks.beforeSubmit(frameSnapshot, renderedFrames);
            if (requestQuitIfObserved()) {
                break;
            }
            if (!stepped) {
                return core::unexpected(std::move(stepped.error()));
            }
        }
        if (requestQuitIfObserved()) {
            break;
        }

        const auto renderStarted = std::chrono::steady_clock::now();
        if (input.showFps)
            if (auto overlay = appendFpsOverlay(frameSnapshot, fpsMeter.reading(), scene); !overlay)
                return overlay;
        if (layoutPath) {
            auto currentTarget = readTarget();
            if (!currentTarget) {
                return core::unexpected(std::move(currentTarget.error()));
            }
            if (targetChanged(laidOutFrame->layout().target, *currentTarget)) {
                laidOutFrame.reset();
                continue;
            }
            if (input.hooks.beforeLaidOutSubmit) {
                auto probed =
                    input.hooks.beforeLaidOutSubmit(*laidOutFrame, *currentTarget, renderedFrames);
                if (requestQuitIfObserved()) {
                    break;
                }
                if (!probed) {
                    return core::unexpected(std::move(probed.error()));
                }
                // The smoke hook may run GL or other owner code. Re-read after it so the final
                // comparison and formal submit are adjacent on the owner.
                currentTarget = readTarget();
                if (!currentTarget) {
                    return core::unexpected(std::move(currentTarget.error()));
                }
                if (targetChanged(laidOutFrame->layout().target, *currentTarget)) {
                    laidOutFrame.reset();
                    continue;
                }
            }
            frameTarget = std::move(currentTarget);
        }
        if (requestQuitIfObserved()) {
            break;
        }
        auto submitted = layoutPath
                             ? input.layoutBinding->submit(input.layoutBinding->object,
                                                           *laidOutFrame, *frameTarget, &scene)
                             : input.renderer.submit(snapshot, &scene);
        if (traceReloadFrame)
            input.logger.info("player.reload.frame", "Renderer submit returned");
        if (!submitted) {
            if (submitted.error().code() == "presentation.renderer.surface.zero_size") {
                continue;
            }
            controller.markFailed("present_submit");
            return core::unexpected(
                std::move(submitted.error()).withContext("frame", std::to_string(renderedFrames)));
        }
        if (requestQuitIfObserved()) {
            break;
        }
        if (auto presented = input.renderer.present(); !presented) {
            controller.markFailed("present");
            return core::unexpected(
                std::move(presented.error()).withContext("frame", std::to_string(renderedFrames)));
        }
        if (traceReloadFrame) {
            input.logger.info("player.reload.frame",
                              "Renderer present returned; first frame complete");
            traceReloadFrame = false;
        }
        PlayerPresentedFrame presented{.renderedFrames = renderedFrames,
                                       .snapshot = frameSnapshot,
                                       .summary = *submitted,
                                       .renderMicroseconds =
                                           std::chrono::duration<double, std::micro>(
                                               std::chrono::steady_clock::now() - renderStarted)
                                               .count(),
                                       .renderer = input.renderer,
                                       .controller = controller,
                                       .laidOutFrame = laidOutFrame ? &*laidOutFrame : nullptr};
        if (input.showFps)
            fpsMeter.notePresented();
        if (input.hooks.notePresented) {
            if (auto noted = input.hooks.notePresented(presented); !noted) {
                return core::unexpected(std::move(noted.error()));
            }
        }
        if (renderedFrames == 0) {
            input.logger.info(
                "player.snapshot",
                std::string{"Objects: "} + std::to_string(snapshot.objects.size()) +
                    ", opaque draws: " + std::to_string(submitted->opaque.size()) +
                    ", transparent draws: " + std::to_string(submitted->transparent.size()) +
                    ", debug commands: " + std::to_string(submitted->debugCommandCount));
        }
        if (input.hooks.validatePresented) {
            if (auto validated = input.hooks.validatePresented(presented); !validated) {
                return core::unexpected(std::move(validated.error()));
            }
        }

        ++renderedFrames;
        if (input.smokeTest && renderedFrames >= smokeTestFrameCount) {
            quitRequested = true;
        }
        if (input.audioSmokeTest && renderedFrames >= audioSmokeTestFrameCount) {
            quitRequested = true;
        }
    }

    if (input.smokeTest && renderedFrames != smokeTestFrameCount) {
        return core::unexpected(
            core::Error{"player.smoke_test.incomplete",
                        "Smoke test ended before rendering required frames"}
                .withContext("expected_frames", std::to_string(smokeTestFrameCount))
                .withContext("rendered_frames", std::to_string(renderedFrames)));
    }
    if (input.smokeTest) {
        input.logger.info("player.smoke_test",
                          std::string{"Completed frames: "} + std::to_string(renderedFrames));
    }
    if (input.audioSmokeTest && renderedFrames != audioSmokeTestFrameCount) {
        return core::unexpected(
            core::Error{"player.audio_smoke_test.incomplete",
                        "Audio smoke test ended before rendering required frames"}
                .withContext("expected_frames", std::to_string(audioSmokeTestFrameCount))
                .withContext("rendered_frames", std::to_string(renderedFrames)));
    }
    if (input.audioSmokeTest) {
        input.logger.info("player.audio_smoke_test",
                          std::string{"Completed frames: "} + std::to_string(renderedFrames));
    }
    return {};
}

} // namespace cuexis::player
