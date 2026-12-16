#include "player_smoke.hpp"

#include "player_log.hpp"
#include "snapshot_scene.hpp"

#include <cuexis/render/render_scene.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>

namespace cuexis::player {
namespace {

constexpr std::uint64_t presentationSmokeDigest = 18316288860163381829ULL;
constexpr std::string_view legacySmokeTestProjectDirectory = "stage1b_project";
constexpr auto audioSmokePauseDuration = std::chrono::seconds{2};
// Audio position is sampled asynchronously. A paused reload may therefore expose a small startup
// offset, so the smoke test checks a bounded position instead of comparing whole snapshots.
constexpr double audioSmokeStartPositionToleranceMs = 50.0;

} // namespace

PlayerSmokeBinding::PlayerSmokeBinding(
    platform_sdl::SdlWindow& window, render_opengl::OpenGlBackend& backend, PlayerLogger& logger,
    bool smokeTest, bool audioSmokeTest, PlayerController& controller,
    std::function<core::Result<playback::PlaybackSource>()> makeSource,
    std::function<core::Result<std::filesystem::path>(std::string_view)> projectDirectory)
    : window_(window), backend_(backend), logger_(logger), smokeTest_(smokeTest),
      audioSmokeTest_(audioSmokeTest), controller_(controller), makeSource_(std::move(makeSource)),
      projectDirectory_(std::move(projectDirectory)) {}

auto PlayerSmokeBinding::hooks() -> PlayerHooks {
    PlayerHooks bound;
    if (audioSmokeTest_) {
        bound.beforeAudioService = [this](std::uint32_t renderedFrames) {
            return beforeAudioService(renderedFrames);
        };
    }
    if (smokeTest_ || audioSmokeTest_) {
        bound.afterTimelineAdvance = [this](PlayerClockContext& context) {
            return afterTimelineAdvance(context);
        };
    }
    if (smokeTest_) {
        bound.beforeSubmit = [this](const playback::FrameSnapshot&, std::uint32_t) {
            return beforeSubmit();
        };
        bound.beforeLaidOutSubmit = [this](const playback::experimental::LaidOutFrame& frame,
                                           const playback::experimental::FrameTarget& target,
                                           std::uint32_t renderedFrames) {
            return beforeLaidOutSubmit(frame, target, renderedFrames);
        };
        bound.notePresented = [this](const PlayerPresentedFrame& presented) {
            return notePresented(presented);
        };
        bound.validatePresented = [this](const PlayerPresentedFrame& presented) {
            return validatePresented(presented);
        };
    }
    return bound;
}

auto PlayerSmokeBinding::beforeAudioService(std::uint32_t renderedFrames) -> core::Result<void> {
    auto* audio = controller_.audio();
    if (audio == nullptr) {
        return core::unexpected(
            core::Error{"player.audio.unopened", "Audio transport was not created"});
    }
    auto& transport = audio->transport();
    if (renderedFrames == 15) {
        if (auto paused =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Pause});
            !paused) {
            return core::unexpected(std::move(paused.error()));
        }
        const auto pausedClock = transport.snapshot();
        std::this_thread::sleep_for(audioSmokePauseDuration);
        const auto heldClock = transport.snapshot();
        if (heldClock.source.state != audio::PlaybackState::Paused ||
            heldClock.presentedFrame != pausedClock.presentedFrame ||
            heldClock.source.positionMs != pausedClock.source.positionMs ||
            heldClock.source.discontinuityId != pausedClock.source.discontinuityId) {
            return core::unexpected(
                core::Error{"player.audio_smoke_test.pause_clock_advanced",
                            "Audio clock changed during the required two-second pause"});
        }
        if (auto resumed =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Play});
            !resumed) {
            return core::unexpected(std::move(resumed.error()));
        }
        logger_.info("player.audio_smoke_test", "Two-second pause preserved the audio clock");
    } else if (renderedFrames == 30) {
        if (auto sought = controller_.apply(PlayerCommand{
                .kind = player_support::PlayerCommandKind::Seek, .seekTargetMs = 500.0});
            !sought) {
            return core::unexpected(std::move(sought.error()));
        }
    } else if (renderedFrames == 45) {
        if (auto stopped =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Stop});
            !stopped) {
            return core::unexpected(std::move(stopped.error()));
        }
    } else if (renderedFrames == 46) {
        if (auto restarted =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Play});
            !restarted) {
            return core::unexpected(std::move(restarted.error()));
        }
    }
    return {};
}

auto PlayerSmokeBinding::afterTimelineAdvance(PlayerClockContext& context) -> core::Result<void> {
    if (audioSmokeTest_ && context.renderedFrames == 55) {
        if (!context.runtimeFrame) {
            return core::unexpected(std::move(context.runtimeFrame.error()));
        }
        auto* audio = controller_.audio();
        if (audio == nullptr) {
            return core::unexpected(
                core::Error{"player.audio.unopened", "Audio transport was not created"});
        }
        const auto contentBeforeFailure = controller_.session().contentInfo();
        if (!contentBeforeFailure) {
            return core::unexpected(std::move(contentBeforeFailure.error()));
        }
        const auto epochBeforeFailure = controller_.runEpoch();
        // The invalid replacement enters through the same command entry as a valid one. A
        // construction failure must be reported rather than silently skipping the contract check.
        auto invalidSource = playback::PlaybackSource::fromChartText(
            R"json({"format":"cuexis.chart","version":2})json");
        if (!invalidSource) {
            return core::unexpected(std::move(invalidSource.error())
                                        .withContext("operation", "build_invalid_reload_source"));
        }
        PlayerCommand command{.kind = player_support::PlayerCommandKind::Reload};
        command.source = std::move(*invalidSource);
        if (controller_.apply(std::move(command))) {
            return core::unexpected(
                core::Error{"player.audio_smoke_test.failed_reload_accepted",
                            "Invalid replacement chart unexpectedly prepared successfully"});
        }
        const auto contentAfterFailure = controller_.session().contentInfo();
        if (!contentAfterFailure) {
            return core::unexpected(std::move(contentAfterFailure.error()));
        }
        const auto clockAfterFailure = audio->transport().snapshot();
        if (controller_.state() != player_support::PlayerAppState::Failed ||
            controller_.runEpoch() != epochBeforeFailure || controller_.audio() != audio ||
            contentAfterFailure->chartId != contentBeforeFailure->chartId ||
            contentAfterFailure->chartFormatVersion != contentBeforeFailure->chartFormatVersion ||
            contentAfterFailure->timingOffsetMs != contentBeforeFailure->timingOffsetMs ||
            contentAfterFailure->mode != contentBeforeFailure->mode ||
            contentAfterFailure->mainMusicAssetId != contentBeforeFailure->mainMusicAssetId ||
            clockAfterFailure.source.state != audio::PlaybackState::Paused) {
            return core::unexpected(
                core::Error{"player.audio_smoke_test.failed_reload_mutated_state",
                            "Failed reload did not keep A, stop output, and enter Failed"});
        }
        context.logger.info("player.audio_smoke_test",
                            "Failed reload kept A, stopped output, and entered Failed");
    }

    if (audioSmokeTest_ && context.renderedFrames == 60) {
        if (!context.runtimeFrame) {
            return core::unexpected(std::move(context.runtimeFrame.error()));
        }
        auto* audio = controller_.audio();
        if (audio == nullptr) {
            return core::unexpected(
                core::Error{"player.audio.unopened", "Audio transport was not created"});
        }
        if (controller_.state() != player_support::PlayerAppState::Failed) {
            return core::unexpected(core::Error{"player.audio_smoke_test.recovery_not_from_failed",
                                                "F5 recovery did not start from Failed"});
        }
        const auto contentBeforeReload = controller_.session().contentInfo();
        if (!contentBeforeReload) {
            return core::unexpected(std::move(contentBeforeReload.error()));
        }
        const auto epochBeforeReload = controller_.runEpoch();
        const auto clockBeforeReload = audio->transport().snapshot();
        // The formal entry performs the whole transaction: renderer candidate, audio replacement,
        // token precheck, audio activation, Playback commit, renderer activation, discontinuity.
        auto reloadCommand = playerCommandForInput(PlayerInputAction::Reload, controller_.state(),
                                                   controller_.lastRuntimeFrame().chartTimeMs);
        if (auto reloaded = controller_.apply(std::move(reloadCommand)); !reloaded) {
            return core::unexpected(std::move(reloaded.error()));
        }
        const auto contentAfterReload = controller_.session().contentInfo();
        if (!contentAfterReload) {
            return core::unexpected(std::move(contentAfterReload.error()));
        }
        const auto clockAfterReload = audio->transport().snapshot();
        if (controller_.state() != player_support::PlayerAppState::Paused ||
            controller_.runEpoch() != epochBeforeReload + 1 || controller_.audio() != audio ||
            contentAfterReload->chartId != contentBeforeReload->chartId ||
            contentAfterReload->chartFormatVersion != contentBeforeReload->chartFormatVersion ||
            contentAfterReload->mode != contentBeforeReload->mode ||
            contentAfterReload->timingOffsetMs != contentBeforeReload->timingOffsetMs ||
            contentAfterReload->mainMusicAssetId != contentBeforeReload->mainMusicAssetId ||
            clockAfterReload.source.state != audio::PlaybackState::Paused ||
            !std::isfinite(clockAfterReload.source.positionMs) ||
            clockAfterReload.source.positionMs < 0.0 ||
            clockAfterReload.source.positionMs > audioSmokeStartPositionToleranceMs ||
            clockAfterReload.source.discontinuityId <= clockBeforeReload.source.discontinuityId) {
            return core::unexpected(
                core::Error{"player.audio_smoke_test.reload_changed_identity",
                            "F5 did not recover A as a silent Paused@0 restart"});
        }
        context.logger.info("player.audio_smoke_test",
                            "F5 recovered A as a silent Paused@0 restart");
    }

    if (audioSmokeTest_ && context.renderedFrames == 61) {
        if (controller_.state() != player_support::PlayerAppState::Paused) {
            return core::unexpected(
                core::Error{"player.audio_smoke_test.recovery_not_paused",
                            "Recovered content was not paused before the resume check"});
        }
        auto* audio = controller_.audio();
        if (audio == nullptr) {
            return core::unexpected(
                core::Error{"player.audio.unopened", "Audio transport was not created"});
        }
        if (auto resumed =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Play});
            !resumed) {
            return core::unexpected(std::move(resumed.error())
                                        .withContext("operation", "resume_after_reload_recovery"));
        }
        if (controller_.state() != player_support::PlayerAppState::Playing ||
            audio->transport().snapshot().source.state != audio::PlaybackState::Playing) {
            return core::unexpected(core::Error{"player.audio_smoke_test.recovery_not_playable",
                                                "Recovered content did not accept Play"});
        }
        context.logger.info("player.audio_smoke_test", "Recovered content accepted Play after F5");
    }

    if (smokeTest_ && context.renderedFrames == 3) {
        // A rejected reload must enter through the command entry and preserve the GPU cache.
        if (auto parsed = playback::PlaybackSource::fromChartText(
                R"json({"format":"cuexis.chart","version":2})json");
            parsed) {
            PlayerCommand command{.kind = player_support::PlayerCommandKind::Reload};
            command.source = std::move(*parsed);
            if (controller_.apply(std::move(command))) {
                return core::unexpected(
                    core::Error{"player.smoke_test.failed_reload_accepted",
                                "Invalid replacement chart unexpectedly prepared successfully"});
            }
        }
        if (!backend_.hasActivePresentation()) {
            return core::unexpected(
                core::Error{"player.smoke_test.failed_reload_mutated_state",
                            "Failed presentation reload did not preserve the active GPU cache"});
        }
        context.logger.info("player.smoke_test",
                            "Failed reload preserved the active OpenGL presentation cache");

        // Negative probes: these prepare candidates that must be rejected, and never commit.
        auto replacementSource = makeSource_();
        if (!replacementSource) {
            return core::unexpected(std::move(replacementSource.error()));
        }
        auto rejectedPresentationCandidate = controller_.session().prepareReload(
            std::move(*replacementSource), *context.runtimeFrame,
            playback::ReloadPolicy::KeepChartTime);
        if (!rejectedPresentationCandidate) {
            return core::unexpected(std::move(rejectedPresentationCandidate.error()));
        }
        const auto unsupportedPresentation = context.renderer.prepare(
            *rejectedPresentationCandidate,
            {.version = 2, .portableProfileVersion = 2, .enableDebugPass = true});
        if (unsupportedPresentation || !backend_.hasActivePresentation()) {
            return core::unexpected(
                core::Error{"player.smoke_test.failed_adapter_prepare_mutated_state",
                            "Failed adapter preparation did not preserve the active GPU cache"});
        }
        context.logger.info(
            "player.smoke_test",
            "Failed adapter preparation preserved the active OpenGL presentation cache");

        auto legacyProjectPath = projectDirectory_(legacySmokeTestProjectDirectory);
        if (!legacyProjectPath) {
            return core::unexpected(std::move(legacyProjectPath.error()));
        }
        auto legacySource = playback::PlaybackSource::fromFilesystemProject(*legacyProjectPath);
        if (!legacySource) {
            return core::unexpected(std::move(legacySource.error()));
        }
        auto legacyReplacement = controller_.session().prepareReload(
            std::move(*legacySource), *context.runtimeFrame, playback::ReloadPolicy::KeepChartTime);
        if (!legacyReplacement) {
            return core::unexpected(std::move(legacyReplacement.error()));
        }
        if (legacyReplacement->presentationManifest() != nullptr) {
            return core::unexpected(core::Error{"player.smoke_test.legacy_fixture_portable",
                                                "The legacy fixture unexpectedly became portable"});
        }
        const auto legacyPresentation =
            context.renderer.prepare(*legacyReplacement, {.enableDebugPass = true});
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        constexpr auto expectedContextError = "host.rpa.context_stale";
#else
        constexpr auto expectedContextError = "playback.presentation.invalid_context";
#endif
        if (legacyPresentation || legacyPresentation.error().code() != expectedContextError ||
            !backend_.hasActivePresentation()) {
            return core::unexpected(core::Error{
                "player.smoke_test.legacy_adapter_prepare_accepted",
                "OpenGL accepted a legacy candidate or changed the active presentation"});
        }
        context.logger.info("player.smoke_test",
                            "Legacy presentation candidate was rejected before Playback commit");
    }

    if (smokeTest_ && context.renderedFrames == 4) {
        // Negative probe: a competing candidate must be rejected and must not displace the first.
        auto replacementSource = makeSource_();
        if (!replacementSource) {
            return core::unexpected(std::move(replacementSource.error()));
        }
        auto replacement = controller_.session().prepareReload(
            std::move(*replacementSource), *context.runtimeFrame,
            playback::ReloadPolicy::RestartAtZero);
        if (!replacement) {
            return core::unexpected(std::move(replacement.error()));
        }
        auto replacementPresentation =
            context.renderer.prepare(*replacement, {.enableDebugPass = true});
        if (!replacementPresentation) {
            return core::unexpected(std::move(replacementPresentation.error())
                                        .withContext("operation", "prepare_smoke_reload"));
        }

        auto competingSource = makeSource_();
        if (!competingSource) {
            context.renderer.discard(std::move(*replacementPresentation));
            return core::unexpected(std::move(competingSource.error()));
        }
        auto competingReplacement =
            controller_.session().prepareReload(std::move(*competingSource), *context.runtimeFrame,
                                                playback::ReloadPolicy::RestartAtZero);
        if (!competingReplacement) {
            context.renderer.discard(std::move(*replacementPresentation));
            return core::unexpected(std::move(competingReplacement.error()));
        }
        const auto competingPresentation =
            context.renderer.prepare(*competingReplacement, {.enableDebugPass = true});
        if (competingPresentation ||
            competingPresentation.error().code() !=
                "render.opengl.presentation.candidate_outstanding" ||
            !replacementPresentation->valid() || !backend_.hasActivePresentation()) {
            context.renderer.discard(std::move(*replacementPresentation));
            return core::unexpected(core::Error{
                "player.smoke_test.outstanding_candidate_overwritten",
                "A second OpenGL candidate was accepted or invalidated the first candidate"});
        }
        // The probe is complete. The formal entry performs the committed transaction, and the
        // frame loop re-advances this frame against the new bundle.
        context.renderer.discard(std::move(*replacementPresentation));
        context.logger.info("player.smoke_test",
                            "Outstanding candidate rejection preserved the first candidate");
        if (auto reloaded = controller_.apply(
                PlayerCommand{.kind = player_support::PlayerCommandKind::Reload,
                              .reloadPolicy = player_support::PlayerReloadPolicy::RestartAtZero});
            !reloaded) {
            return core::unexpected(std::move(reloaded.error()));
        }
        if (auto played =
                controller_.apply(PlayerCommand{.kind = player_support::PlayerCommandKind::Play});
            !played) {
            return core::unexpected(
                std::move(played.error()).withContext("operation", "resume_after_smoke_reload"));
        }
        // Reload publishes a paused bundle. Resume it so the next deterministic smoke frame
        // advances to its sampled chart time instead of repeating the zero-time reload frame.
        context.logger.info("player.smoke_test",
                            "Successful reload activated a complete OpenGL presentation cache");
    }
    return {};
}

auto PlayerSmokeBinding::beforeSubmit() -> core::Result<void> {
    borrowedProbe_.reset();
    probedFrame_ = nullptr;
    return render_opengl::detail::OpenGlDiagnosticsAccess::setPixelReadback(backend_, true);
}

auto PlayerSmokeBinding::beforeLaidOutSubmit(const playback::experimental::LaidOutFrame& frame,
                                             const playback::experimental::FrameTarget& target,
                                             std::uint32_t renderedFrames) -> core::Result<void> {
    if (renderedFrames != 1) {
        return {};
    }
    auto probed = render_opengl::detail::OpenGlDiagnosticsAccess::probeBorrowedFramePair(
        backend_, frame, target);
    if (!probed) {
        return core::unexpected(std::move(probed.error()));
    }
    borrowedProbe_ = std::move(*probed);
    probedFrame_ = &frame;
    return {};
}

auto PlayerSmokeBinding::notePresented(const PlayerPresentedFrame& presented)
    -> core::Result<void> {
    const auto borrowed = std::exchange(borrowedProbe_, std::nullopt);
    const auto* frame = std::exchange(probedFrame_, nullptr);
    if (presented.renderedFrames != 1) {
        return {};
    }
    if (!borrowed || frame == nullptr) {
        return core::unexpected(core::Error{"player.smoke_test.borrowed_probe_missing",
                                            "Smoke frame 1 requires both borrowed probes"});
    }
    if (presented.laidOutFrame != frame) {
        return core::unexpected(core::Error{"player.smoke_test.frame_mismatch",
                                            "Borrowed probes did not observe the presented frame"});
    }
    const auto& drawSummary = presented.summary;
    const auto omittedDigest = presentation_renderer::summaryDigest(borrowed->omitted.summary);
    const auto emptyDigest = presentation_renderer::summaryDigest(borrowed->empty.summary);
    const auto populatedDigest = presentation_renderer::summaryDigest(drawSummary);
    if (borrowed->omitted.summary.debugPassEnabled != borrowed->empty.summary.debugPassEnabled ||
        borrowed->omitted.summary.debugPassEnabled != drawSummary.debugPassEnabled ||
        omittedDigest != emptyDigest || omittedDigest != populatedDigest) {
        return core::unexpected(
            core::Error{"player.smoke_test.debug_summary_mismatch",
                        "OpenGL Debug summary differs across scene argument forms"}
                .withContext("omitted_digest", std::to_string(omittedDigest))
                .withContext("empty_digest", std::to_string(emptyDigest))
                .withContext("populated_digest", std::to_string(populatedDigest)));
    }
    logger_.info("player.smoke_test",
                 "Debug summary parity held for omitted, empty, and populated scenes");
    return {};
}

auto PlayerSmokeBinding::validatePresented(const PlayerPresentedFrame& presented)
    -> core::Result<void> {
    const auto& drawSummary = presented.summary;
    const auto pixelProbe = backend_.lastPixelProbe();
    const auto digest = presentation_renderer::summaryDigest(drawSummary);
    if (auto validated =
            validateFrame(presented.renderedFrames, presented.snapshot, drawSummary, pixelProbe);
        !validated) {
        return core::unexpected(std::move(validated.error()));
    }
    logger_.info("player.smoke_test",
                 std::string{"Frame "} + std::to_string(presented.renderedFrames) + " summary=" +
                     std::to_string(digest) + " pixel=" + std::to_string(pixelProbe.rgba[0]) + "," +
                     std::to_string(pixelProbe.rgba[1]) + "," + std::to_string(pixelProbe.rgba[2]) +
                     "," + std::to_string(pixelProbe.rgba[3]) +
                     " render_us=" + std::to_string(presented.renderMicroseconds));
    if (presented.renderedFrames == 0) {
        if (auto minimized = verifyMinimizeRestore(presented, digest, pixelProbe); !minimized) {
            return core::unexpected(std::move(minimized.error()));
        }
    }
    return {};
}

auto PlayerSmokeBinding::waitForMinimized(bool wantMinimized) -> core::Result<void> {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (std::chrono::steady_clock::now() < deadline) {
        if (window_.pollEvents().quitRequested) {
            return core::unexpected(
                core::Error{"player.smoke_test.minimize_quit",
                            "The smoke window closed during minimize or restore"});
        }
        auto state = window_.minimized();
        if (!state) {
            return core::unexpected(std::move(state.error()));
        }
        if (*state == wantMinimized) {
            return {};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{16});
    }
    return core::unexpected(core::Error{"player.smoke_test.minimize_timeout",
                                        wantMinimized ? "The smoke window did not minimize"
                                                      : "The smoke window did not restore"});
}

auto PlayerSmokeBinding::verifyMinimizeRestore(const PlayerPresentedFrame& presented,
                                               std::uint64_t baselineDigest,
                                               const render_opengl::OpenGlPixelProbe& baselineProbe)
    -> core::Result<void> {
    if (!presented.renderer.hasActivePresentation()) {
        return core::unexpected(core::Error{"player.smoke_test.minimize_lost_cache",
                                            "Minimize started without an active presentation"});
    }
    if (auto minimized = window_.setMinimized(true); !minimized) {
        return core::unexpected(std::move(minimized.error()));
    }
    if (auto waited = waitForMinimized(true); !waited) {
        return core::unexpected(std::move(waited.error()));
    }
    auto minimizedSize = window_.drawableSize();
    if (!minimizedSize) {
        return core::unexpected(std::move(minimizedSize.error()));
    }
    const auto suspendedWidth = static_cast<std::uint32_t>(std::max(minimizedSize->width, 0));
    const auto suspendedHeight = static_cast<std::uint32_t>(std::max(minimizedSize->height, 0));
    if (auto resized = presented.renderer.resize(suspendedWidth, suspendedHeight); !resized) {
        return core::unexpected(std::move(resized.error()));
    }
    if (suspendedWidth == 0 || suspendedHeight == 0) {
        playback::FrameSnapshot suspendedSnapshot;
        if (auto extracted = presented.controller.session().extractFrame(
                {.width = suspendedWidth, .height = suspendedHeight}, suspendedSnapshot);
            !extracted) {
            return core::unexpected(std::move(extracted.error()));
        }
        auto suspended = presented.renderer.submit(suspendedSnapshot, nullptr);
        if (suspended) {
            return core::unexpected(core::Error{"player.smoke_test.minimize_still_submitted",
                                                "A zero-size minimized surface still submitted"});
        }
        if (suspended.error().code() != "presentation.renderer.surface.zero_size") {
            return core::unexpected(std::move(suspended.error()));
        }
    }
    if (!presented.renderer.hasActivePresentation()) {
        return core::unexpected(core::Error{"player.smoke_test.minimize_lost_cache",
                                            "Minimize dropped the active presentation"});
    }
    logger_.info("player.smoke_test", std::string{"Minimized drawable "} +
                                          std::to_string(minimizedSize->width) + "x" +
                                          std::to_string(minimizedSize->height));

    if (auto restored = window_.setMinimized(false); !restored) {
        return core::unexpected(std::move(restored.error()));
    }
    if (auto waited = waitForMinimized(false); !waited) {
        return core::unexpected(std::move(waited.error()));
    }
    auto restoredSize = window_.drawableSize();
    if (!restoredSize || restoredSize->width <= 0 || restoredSize->height <= 0) {
        return core::unexpected(core::Error{"player.smoke_test.restore_size_invalid",
                                            "The restored smoke window has no drawable size"});
    }
    const auto width = static_cast<std::uint32_t>(restoredSize->width);
    const auto height = static_cast<std::uint32_t>(restoredSize->height);
    if (auto resized = presented.renderer.resize(width, height); !resized) {
        return core::unexpected(std::move(resized.error()));
    }
    playback::FrameSnapshot restoredSnapshot;
    if (auto extracted = presented.controller.session().extractFrame(
            {.width = width, .height = height}, restoredSnapshot);
        !extracted) {
        return core::unexpected(std::move(extracted.error()));
    }
    render::RenderScene restoredScene;
    if (auto axes = appendSnapshotAxes(restoredSnapshot, restoredScene); !axes) {
        return core::unexpected(std::move(axes.error()));
    }
    auto submitted = presented.renderer.submit(restoredSnapshot, &restoredScene);
    if (!submitted) {
        return core::unexpected(std::move(submitted.error()));
    }
    if (auto presentedFrame = presented.renderer.present(); !presentedFrame) {
        return core::unexpected(std::move(presentedFrame.error()));
    }
    const auto restoredDigest = presentation_renderer::summaryDigest(*submitted);
    if (restoredDigest != baselineDigest) {
        return core::unexpected(core::Error{"player.smoke_test.restore_digest_mismatch",
                                            "Restoring the window changed the presentation digest"}
                                    .withContext("baseline", std::to_string(baselineDigest))
                                    .withContext("restored", std::to_string(restoredDigest)));
    }
    const auto probe = backend_.lastPixelProbe();
    for (std::size_t component = 0; component < 4; ++component) {
        if (probe.rgba[component] != baselineProbe.rgba[component]) {
            return core::unexpected(core::Error{"player.smoke_test.restore_pixel_mismatch",
                                                "Restoring the window changed the center pixel"});
        }
    }
    if (!presented.renderer.hasActivePresentation()) {
        return core::unexpected(core::Error{"player.smoke_test.restore_lost_cache",
                                            "Restore dropped the active presentation"});
    }
    logger_.info("player.smoke_test", std::string{"Restore kept digest "} +
                                          std::to_string(baselineDigest) + " at drawable " +
                                          std::to_string(restoredSize->width) + "x" +
                                          std::to_string(restoredSize->height));
    return {};
}

auto PlayerSmokeBinding::validateFrame(std::uint32_t frameIndex,
                                       const playback::FrameSnapshot& snapshot,
                                       const presentation_renderer::DrawSummary& summary,
                                       const render_opengl::OpenGlPixelProbe& probe)
    -> core::Result<void> {
    const bool expectedEmpty = frameIndex == 2;
    const bool expectedOpaque = frameIndex == 0 || frameIndex == 4;
    if (expectedEmpty) {
        if (!summary.opaque.empty() || !summary.transparent.empty() || probe.presentationDrawn) {
            return core::unexpected(
                core::Error{"player.smoke_test.invisible_frame_drew",
                            "Invisible smoke frame produced presentation draws"});
        }
    } else if (expectedOpaque) {
        if (summary.opaque.size() != 1 || !summary.transparent.empty() ||
            !probe.presentationDrawn) {
            return core::unexpected(core::Error{"player.smoke_test.opaque_frame_invalid",
                                                "Opaque smoke frame did not draw one Mesh"});
        }
    } else if (!summary.opaque.empty() || summary.transparent.size() != 1 ||
               !probe.presentationDrawn) {
        return core::unexpected(core::Error{"player.smoke_test.transparent_frame_invalid",
                                            "Transparent smoke frame did not draw one Mesh"});
    }

    const auto toByte = [](float value) {
        return static_cast<int>(std::lround(std::clamp(value, 0.0F, 1.0F) * 255.0F));
    };
    const std::array clearBytes{toByte(snapshot.clearRed), toByte(snapshot.clearGreen),
                                toByte(snapshot.clearBlue), toByte(snapshot.clearAlpha)};
    int colorDifference = 0;
    for (std::size_t component = 0; component < 3; ++component) {
        colorDifference +=
            std::abs(static_cast<int>(probe.rgba[component]) - clearBytes[component]);
    }
    if (expectedEmpty && colorDifference > 9) {
        return core::unexpected(
            core::Error{"player.smoke_test.clear_pixel_invalid",
                        "Invisible smoke frame did not preserve the clear color"});
    }
    if (!expectedEmpty && colorDifference < 12) {
        return core::unexpected(core::Error{"player.smoke_test.presentation_pixel_missing",
                                            "Visible smoke frame did not change the center pixel"});
    }
    const auto pixelNear = [&probe](const std::array<int, 4>& expected, int tolerance) {
        for (std::size_t component = 0; component < expected.size(); ++component) {
            if (std::abs(static_cast<int>(probe.rgba[component]) - expected[component]) >
                tolerance) {
                return false;
            }
        }
        return true;
    };
    if (expectedOpaque && !pixelNear({255, 204, 51, 255}, 8)) {
        return core::unexpected(
            core::Error{"player.smoke_test.unlit_material_pixel_invalid",
                        "Opaque smoke frame did not produce the expected Unlit Material color"});
    }
    if ((frameIndex == 1 || frameIndex == 5) && !pixelNear({51, 32, 71, 192}, 16)) {
        return core::unexpected(
            core::Error{"player.smoke_test.textured_blend_pixel_invalid",
                        "Transparent smoke frame did not produce the expected textured blend"});
    }
    if (frameIndex == 1 || frameIndex == 5) {
        const auto digest = presentation_renderer::summaryDigest(summary);
        if (digest != presentationSmokeDigest) {
            return core::unexpected(
                core::Error{"player.smoke_test.presentation_digest_mismatch",
                            "OpenGL draw summary differs from the Validation Sink golden"}
                    .withContext("expected", std::to_string(presentationSmokeDigest))
                    .withContext("actual", std::to_string(digest)));
        }
    }
    return {};
}

} // namespace cuexis::player
