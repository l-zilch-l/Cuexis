#include "player_control_fixture.hpp"

#include <cstddef>

// Load, rejection, failure and ChartClock transport cases.

TEST_CASE("PlayerController loads ChartClock content and publishes one bundle",
          "[player][control][command]") {
    Fixture fixture;

    REQUIRE(fixture.load(chartClockProject).has_value());

    CHECK(fixture.controller->state() == PlayerAppState::Loaded);
    CHECK(fixture.controller->mode() == PlaybackMode::ChartClock);
    CHECK(fixture.controller->sessionConfig().clockMode == PlaybackClockMode::ChartClock);
    CHECK(fixture.controller->audio() == nullptr);
    CHECK_FALSE(fixture.controller->activeAudioHandle().has_value());
    CHECK_FALSE(fixture.controller->lastRuntimeFrame().chartTimeMs > 0.0);
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.renderer.status().activeResourceCount > 0);
    CHECK_FALSE(fixture.renderer.status().candidateOutstanding);
    CHECK(fixture.audio.openCalls == 0);

    // A transaction publishes the replaced bundle exactly once.
    CHECK(fixture.controller->consumeBundleReplaced());
    CHECK_FALSE(fixture.controller->consumeBundleReplaced());

    const auto bundle = snapshotBundle(fixture);
    CHECK(bundle.mode == PlaybackMode::ChartClock);
    CHECK_FALSE(bundle.mainMusicAssetId.has_value());
    CHECK(bundle.chartFormatVersion >= 1);
}

TEST_CASE("PlayerController rejects transport commands before content is loaded",
          "[player][control][command]") {
    Fixture fixture;

    CHECK(fixture.controller->state() == PlayerAppState::Empty);

    // The command table owns the decision, so a transport command without content is rejected
    // before any target validation runs.
    for (const auto kind :
         {PlayerCommandKind::Play, PlayerCommandKind::Pause, PlayerCommandKind::Stop,
          PlayerCommandKind::Seek, PlayerCommandKind::Reload}) {
        const auto rejected = fixture.apply(PlayerCommand{.kind = kind});
        REQUIRE_FALSE(rejected.has_value());
        INFO("command: " << cuexis::player_support::playerCommandName(kind));
        CHECK(rejected.error().code() == "player.command.not_loaded");
    }
    const auto negativeBeforeLoad = fixture.seek(-1.0);
    REQUIRE_FALSE(negativeBeforeLoad.has_value());
    CHECK(negativeBeforeLoad.error().code() == "player.command.not_loaded");

    // Rebuild without content and without a failure has nothing to recreate.
    const auto rebuild = fixture.rebuild();
    REQUIRE_FALSE(rebuild.has_value());
    CHECK(rebuild.error().code() == "player.command.not_loaded");
    CHECK(fixture.controller->state() == PlayerAppState::Empty);
    CHECK_FALSE(fixture.renderer.status().active);

    REQUIRE(fixture.load(chartClockProject).has_value());

    // Seek target validation is what rejects an unusable target once content is loaded.
    const auto negative = fixture.seek(-1.0);
    REQUIRE_FALSE(negative.has_value());
    CHECK(negative.error().code() == "player.command.seek_negative");

    const auto notFinite = fixture.seek(std::nan(""));
    REQUIRE_FALSE(notFinite.has_value());
    CHECK(notFinite.error().code() == "player.command.seek_not_finite");

    CHECK(fixture.controller->state() == PlayerAppState::Loaded);
}

TEST_CASE("PlayerController rejects a re-entrant command while a transaction owns the application",
          "[player][control][command]") {
    Fixture fixture;

    // The source port runs inside the load transaction, which is exactly the window in which a
    // second command must not be allowed to interleave.
    fixture.onMakeSource = [&fixture]() {
        if (fixture.reentrantCommand.has_value()) {
            const auto nested = fixture.controller->apply(std::move(*fixture.reentrantCommand));
            fixture.reentrantCommand.reset();
            if (!nested) {
                fixture.reentrantError = nested.error();
            }
        }
    };
    fixture.reentrantCommand.emplace(PlayerCommand{.kind = PlayerCommandKind::Load});

    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.reentrantError.has_value());
    CHECK(fixture.reentrantError->code() == "player.command.transaction_in_progress");
    CHECK(fixture.controller->state() == PlayerAppState::Loaded);
    CHECK(fixture.renderer.status().active);
}

TEST_CASE("PlayerController reports a repeated command as a duplicate rejection",
          "[player][control][command]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.play().has_value());

    const auto again = fixture.play();
    REQUIRE_FALSE(again.has_value());
    CHECK(again.error().code() == "player.command.duplicate");
    CHECK(contextValue(again.error(), "duplicate") == "true");
    CHECK(fixture.controller->state() == PlayerAppState::Playing);

    REQUIRE(fixture.pause().has_value());
    const auto pausedAgain = fixture.pause();
    REQUIRE_FALSE(pausedAgain.has_value());
    CHECK(pausedAgain.error().code() == "player.command.duplicate");
    CHECK(contextValue(pausedAgain.error(), "duplicate") == "true");

    // A duplicate that is not a state repetition reports the real transition error instead.
    const auto notPlaying = fixture.seek(250.0);
    REQUIRE(notPlaying.has_value());
    const auto stopped = fixture.stop();
    REQUIRE(stopped.has_value());
    const auto stoppedAgain = fixture.stop();
    REQUIRE_FALSE(stoppedAgain.has_value());
    CHECK(stoppedAgain.error().code() == "player.command.duplicate");
    const auto pausedFromStopped = fixture.pause();
    REQUIRE_FALSE(pausedFromStopped.has_value());
    CHECK(pausedFromStopped.error().code() == "player.command.not_playing");
    CHECK(contextValue(pausedFromStopped.error(), "duplicate") == "false");
}

TEST_CASE("PlayerController keeps the active bundle when content preparation fails",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.play().has_value());
    fixture.controller->noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 4200.0, .simulationDeltaTimeMs = 16.0});
    const auto before = snapshotBundle(fixture);

    auto source = PlaybackSource::fromChartText(std::string{missingResourceChart});
    REQUIRE(source.has_value());
    PlayerCommand command{.kind = PlayerCommandKind::Reload};
    command.source = std::move(*source);

    const auto rejected = fixture.apply(std::move(command));
    REQUIRE_FALSE(rejected.has_value());
    INFO("content preparation rejection: " << rejected.error().code());
    CHECK(rejected.error().code() != "player.command.not_loaded");
    CHECK_FALSE(rejected.error().code() == "player.command.transaction_in_progress");

    checkBundleUnchanged(fixture, before, PlayerAppState::Failed);
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->lastRuntimeFrame().chartTimeMs == Catch::Approx(4200.0));

    // The configured source is still the locked one; F5 recovers without the bad replacement.
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
}

TEST_CASE("PlayerController keeps the active bundle when the renderer candidate fails",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.play().has_value());
    fixture.controller->noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 900.0, .simulationDeltaTimeMs = 16.0});
    const auto before = snapshotBundle(fixture);

    // A lost surface fails the renderer candidate before anything is activated.
    fixture.renderer.markDeviceLost();
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "presentation.renderer.surface.lost");
    CHECK(contextValue(rejected.error(), "operation") == "prepare_presentation");

    checkBundleUnchanged(fixture, before);
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK_FALSE(fixture.renderer.status().candidateOutstanding);

    // Rebuild is the documented recovery for a lost device.
    REQUIRE(fixture.rebuild().has_value());
    CHECK_FALSE(fixture.renderer.status().deviceLost);
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.renderer.status().activeResourceCount == before.activeResourceCount);
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
}

TEST_CASE("PlayerController rejects a candidate that went stale before the precheck",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.controller->mode() == PlaybackMode::CuexisAudio);
    const auto before = snapshotBundle(fixture);

    // A renderer generation change between candidate preparation and the precheck makes the
    // candidate stale. The precheck must reject it instead of activating a token the renderer no
    // longer knows. The clip port is the only application port that runs inside that window.
    bool rebuiltOnce = false;
    fixture.onPrepareClip = [&fixture, &rebuiltOnce]() {
        if (!rebuiltOnce) {
            rebuiltOnce = true;
            REQUIRE(fixture.renderer.rebuild().has_value());
        }
    };

    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rebuiltOnce);
    CHECK(rejected.error().code() == "presentation.renderer.token.stale");
    CHECK(contextValue(rejected.error(), "stage") == "precheck");

    // The bundle, its identity, and its audio handle are untouched, nothing reached the device,
    // and no candidate leaks.
    const auto after = snapshotBundle(fixture);
    CHECK(after.chartId == before.chartId);
    CHECK(after.configIdentity == before.configIdentity);
    CHECK(after.audioHandle == before.audioHandle);
    CHECK(after.state == before.state);
    CHECK(fixture.audio.activateReplacementCalls == 0);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK_FALSE(fixture.renderer.status().candidateOutstanding);

    // Rebuild republishes a complete bundle after the injected generation change.
    fixture.onPrepareClip = {};
    REQUIRE(fixture.rebuild().has_value());
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.renderer.status().activeResourceCount == before.activeResourceCount);
    CHECK(fixture.audio.openCalls == 2);
}

TEST_CASE("PlayerController Load refuses audio content under the default clock without a mode",
          "[player][control][command][mode]") {
    Fixture fixture;

    // The configured source carries a main music track, so the default ChartClock does not match.
    // The controller must refuse instead of re-reading the source and preparing CuexisAudio: an
    // automatic retry after a mode failure is rejected by ADR 0042, and the mode is never guessed
    // from a failed load.
    const auto rejected = fixture.load(audioProject);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "player.command.mode_required");
    // The cause keeps the engine's own diagnosis of why the default clock did not fit.
    REQUIRE(rejected.error().cause() != nullptr);
    CHECK(rejected.error().cause()->code() == "playback.mode.content_mismatch");

    // The refused load is a stopped Failed application; it does not silently downgrade or leave
    // an Empty process that could be loaded twice.
    CHECK(fixture.clipPreparationCalls == 0);
    CHECK(fixture.audio.openCalls == 0);
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->audio() == nullptr);
    CHECK_FALSE(fixture.renderer.status().candidateOutstanding);

    // F5 production carries no mode. The failed default load remembers the clock the content
    // requires, so the recovery reload of the same locked source succeeds and commits silently
    // paused instead of repeating mode_required forever.
    const auto accepted = fixture.reload();
    REQUIRE(accepted.has_value());
    CHECK(fixture.controller->mode() == PlaybackMode::CuexisAudio);
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
}

TEST_CASE("PlayerController Load refuses an explicit audio source that names no mode",
          "[player][control][command][mode]") {
    Fixture fixture;

    // An explicit source cannot be re-read at all, so a named mode is the only way through.
    auto explicitSource = projectSource(audioProject);
    REQUIRE(explicitSource.has_value());
    auto command = PlayerCommand{.kind = PlayerCommandKind::Load};
    command.source = std::move(*explicitSource);

    const auto rejected = fixture.apply(std::move(command));
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "player.command.mode_required");
    CHECK(fixture.clipPreparationCalls == 0);
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
}

TEST_CASE("PlayerController reports a decoder-stage clip failure without publishing a bundle",
          "[player][control][command][failure][decoder]") {
    Fixture fixture;

    // The clip port decodes the chart's main music. Failing it exercises the decoder stage the
    // staged-failure acceptance list names, which no earlier case reached.
    fixture.failClipPreparation = true;
    const auto rejected = fixture.loadAudio(audioProject);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.clip.decode_failed");
    // The decoder runs before any device is opened, so the failure is a prepare failure.
    CHECK(fixture.clipPreparationCalls == 1);
    CHECK(fixture.audio.openCalls == 0);

    // A prepare-stage failure stops the application as Failed. It publishes no bundle and no
    // device state.
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->audio() == nullptr);
    CHECK_FALSE(fixture.controller->activeAudioHandle().has_value());
    CHECK(fixture.store.metrics().registeredClips == 0);
    CHECK_FALSE(fixture.renderer.status().active);
    CHECK_FALSE(fixture.renderer.status().candidateOutstanding);

    // With the decoder healthy, F5 reloads the same locked source and commits silently paused.
    fixture.failClipPreparation = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.store.metrics().registeredClips == 1);
}

TEST_CASE("PlayerController keeps the published bundle when a decoder-stage reload fails",
          "[player][control][command][failure][decoder]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    const auto before = snapshotBundle(fixture);
    REQUIRE(before.audioHandle.has_value());

    // Reloading with a failing decoder must not disturb the active bundle, its identity, or its
    // audio handle. It is a content prepare failure, so the contract keeps A, stops its output,
    // and publishes Failed.
    fixture.failClipPreparation = true;
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.clip.decode_failed");

    checkBundleUnchanged(fixture, before, PlayerAppState::Failed);
    CHECK(fixture.store.metrics().registeredClips == 1);
    CHECK(fixture.audio.unloadCalls == 0);
    CHECK(fixture.audio.transport->snapshot().source.state == cuexis::audio::PlaybackState::Paused);

    // F5 with a healthy decoder recovers the same locked source and commits silently paused.
    fixture.failClipPreparation = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
}

TEST_CASE("PlayerController enters Failed when audio activation fails and keeps the old bundle",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.controller->mode() == PlaybackMode::CuexisAudio);
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.openCalls == 1);
    CHECK(fixture.audio.lastGain == Catch::Approx(fixture.gain));
    CHECK(fixture.audio.lastStartPositionMs == Catch::Approx(0.0));

    const auto before = snapshotBundle(fixture);
    REQUIRE(before.audioHandle.has_value());

    // The device is already open, so a reload stages a replacement stream on it.
    fixture.audio.failActivateReplacement = true;
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.audio.replacement_activate_failed");
    CHECK(contextValue(rejected.error(), "stage") == "audio_activate");
    CHECK(fixture.audio.prepareReplacementCalls == 1);
    CHECK(fixture.audio.activateReplacementCalls == 1);

    // A physical device failure is the one step the transaction cannot roll back: the application
    // reports Failed and keeps the published bundle, identity, and handles.
    checkBundleUnchanged(fixture, before, PlayerAppState::Failed);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.audio.unloadCalls == 0);
    CHECK(fixture.renderer.status().active);
}

TEST_CASE("PlayerController enters Failed when the commit fails and keeps the published handles",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    const auto before = snapshotBundle(fixture);
    REQUIRE(before.audioHandle.has_value());

    // The clip port consumes the candidate between preparation and the commit, which is the only
    // application port that runs inside that window.
    fixture.stealPreparedCandidate = true;
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "playback.prepared.invalid");
    CHECK(contextValue(rejected.error(), "stage") == "commit");

    checkBundleUnchanged(fixture, before, PlayerAppState::Failed);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.clipPreparationCalls == 2);
    // The rejected clip was discarded; the active clip and the seat survive.
    CHECK(fixture.store.metrics().registeredClips == 1);
}

TEST_CASE("PlayerController enters Failed when the audio device cannot be opened",
          "[player][control][command][failure]") {
    Fixture fixture;
    fixture.audio.failOpen = true;

    const auto rejected = fixture.loadAudio(audioProject);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.audio.device_open_failed");
    CHECK(contextValue(rejected.error(), "stage") == "audio_activate");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.audio.openCalls == 1);
    // Nothing was published: no presentation, no clip, and no device.
    CHECK_FALSE(fixture.renderer.status().active);
    CHECK(fixture.store.metrics().registeredClips == 0);
    CHECK(fixture.controller->audio() == nullptr);
    CHECK_FALSE(fixture.controller->activeAudioHandle().has_value());

    // Rebuild has nothing to repair before the first bundle: Failed recovery is the F5 Reload
    // path, which names the clock because the controller never guesses a mode from a failed load.
    fixture.audio.failOpen = false;
    const auto rebuild = fixture.apply(
        PlayerCommand{.kind = PlayerCommandKind::Rebuild, .mode = PlaybackMode::CuexisAudio});
    REQUIRE_FALSE(rebuild.has_value());
    CHECK(rebuild.error().code() == "player.command.not_loaded");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.store.metrics().registeredClips == 1);
}

TEST_CASE("PlayerController recovers Failed through Reload and keeps a non-picture fault",
          "[player][control][command][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    fixture.audio.failActivateReplacement = true;
    REQUIRE_FALSE(fixture.reload().has_value());
    REQUIRE(fixture.controller->state() == PlayerAppState::Failed);

    for (const auto kind : {PlayerCommandKind::Play, PlayerCommandKind::Pause,
                            PlayerCommandKind::Stop, PlayerCommandKind::Seek}) {
        const auto rejected = fixture.apply(PlayerCommand{.kind = kind});
        REQUIRE_FALSE(rejected.has_value());
        INFO("command: " << cuexis::player_support::playerCommandName(kind));
        CHECK(rejected.error().code() == "player.command.failed");
    }
    CHECK(fixture.controller->state() == PlayerAppState::Failed);

    // Reload is admitted from Failed and reaches the injected device step instead of being
    // rejected by the command table.
    const auto reload = fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Reload});
    REQUIRE_FALSE(reload.has_value());
    CHECK(reload.error().code() == "test.audio.replacement_activate_failed");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);

    // Rebuild repairs only the picture. The audio fault is not a picture cause, so the
    // application stays Failed and the source, clip, and audio device are not rebuilt.
    fixture.audio.failActivateReplacement = false;
    const auto sourceReadsBefore = fixture.clipPreparationCalls;
    const auto deviceOpensBefore = fixture.audio.openCalls;
    REQUIRE(fixture.rebuild().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK_FALSE(fixture.renderer.status().deviceLost);
    CHECK(fixture.clipPreparationCalls == sourceReadsBefore);
    CHECK(fixture.audio.openCalls == deviceOpensBefore);

    // F5 Reload re-reads the same locked source and commits silently paused. Play is the explicit
    // resume after the recovery.
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.renderer.status().active);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.store.metrics().registeredClips == 1);
    REQUIRE(fixture.play().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);

    // Load is not a recovery entry any more; only the initial installation is accepted.
    const auto load = fixture.load(chartClockProject);
    REQUIRE_FALSE(load.has_value());
    CHECK(load.error().code() == "player.command.load_initial_only");
    CHECK(fixture.controller->mode() == PlaybackMode::CuexisAudio);
}

TEST_CASE("PlayerController ChartClock transport commands publish one discontinuity each",
          "[player][control][command][clock]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());

    const auto start = fixture.controller->chartClock().sample(0.0);
    REQUIRE(start.has_value());
    const auto startDiscontinuity = start->discontinuityId;

    REQUIRE(fixture.play().has_value());
    auto target = fixture.controller->consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(0.0));
    CHECK_FALSE(fixture.controller->consumeChartSeekTarget().has_value());

    // Pause before the 1750 ms presentation end, then resume at the last presented time.
    fixture.controller->noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 1500.0, .simulationDeltaTimeMs = 16.0});
    REQUIRE(fixture.pause().has_value());
    CHECK_FALSE(fixture.controller->consumeChartSeekTarget().has_value());
    REQUIRE(fixture.play().has_value());
    target = fixture.controller->consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(1500.0));

    // Stop rewinds a ChartClock session to chart time zero and records the Stop boundary
    // explicitly; before that marker the process evidence could not distinguish Stop from a
    // natural end.
    CHECK(fixture.controller->runEndReason() == cuexis::player::PlayerRunEndReason::None);
    REQUIRE(fixture.stop().has_value());
    CHECK(fixture.controller->runEndReason() == cuexis::player::PlayerRunEndReason::Stop);
    target = fixture.controller->consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(0.0));

    // Seeking while stopped is accepted and keeps the stopped state.
    REQUIRE(fixture.seek(2500.0).has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Stopped);
    target = fixture.controller->consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(2500.0));

    const auto end = fixture.controller->chartClock().sample(0.0);
    REQUIRE(end.has_value());
    CHECK(end->discontinuityId > startDiscontinuity);
}

TEST_CASE("PlayerController retries prepared content from zero without re-reading it",
          "[player][control][command][retry]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);
    REQUIRE(fixture.seek(500.0).has_value());

    std::size_t sourceReads = 0;
    fixture.onMakeSource = [&sourceReads]() { ++sourceReads; };
    const auto clipPreparationsBefore = fixture.clipPreparationCalls;
    const auto deviceOpensBefore = fixture.audio.openCalls;

    // Retry reuses the prepared content and the healthy audio seat: no source read, no decode,
    // no device open, and the stream restarts at zero.
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
    CHECK(sourceReads == 0);
    CHECK(fixture.clipPreparationCalls == clipPreparationsBefore);
    CHECK(fixture.audio.openCalls == deviceOpensBefore);
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK(fixture.audio.transport->snapshot().source.positionMs == Catch::Approx(0.0));
    CHECK(fixture.controller->runEpoch() == 1);
}

TEST_CASE(
    "PlayerController fits a Retry transaction with pending pause sources and rejects overlap",
    "[player][control][command][retry][pause][transaction]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    const auto opensBefore = fixture.audio.openCalls;
    REQUIRE(fixture.audio.transport != nullptr);

    // Put the bound device into the real Error state through the fake transport: Retry must then
    // reopen the seat, which is the adapter's device-confirmation step.
    REQUIRE(fixture.audio.transport->pause().has_value());
    fixture.audio.transport->failNextService();
    REQUIRE_FALSE(fixture.audio.transport->play().has_value());
    REQUIRE(fixture.audio.transport->snapshot().source.state ==
            cuexis::audio::PlaybackState::Error);

    const auto deviceErrorAdmitted = [&] {
        // The fake transport reports the device fault; the application state is still the pre-retry
        // Playing state, which is exactly the window a Retry transaction owns.
        return fixture.controller->state();
    }();
    CHECK(deviceErrorAdmitted == PlayerAppState::Playing);

    std::size_t openedDuringRetry = 0;
    std::optional<Error> pauseElevenError;
    std::optional<Error> pauseTwelveError;
    std::optional<Error> overlappingPlayError;
    std::optional<Error> overlappingRetryError;
    std::optional<Error> overlappingReloadError;
    fixture.onOpenAudio = [&] {
        ++openedDuringRetry;
        // Qualified independent Pause requests bind to the future run; nothing freezes in the old
        // one and no second state truth is published before the transaction commits.
        if (const auto pause = fixture.controller->apply(
                PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 11});
            !pause) {
            pauseElevenError = pause.error();
        }
        if (const auto pause = fixture.controller->apply(
                PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 12});
            !pause) {
            pauseTwelveError = pause.error();
        }
        // The same pending source is idempotent, not a second freeze.
        CHECK(fixture.controller->apply(
            PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 11}));
        if (const auto play =
                fixture.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Play});
            !play) {
            overlappingPlayError = play.error();
        }
        if (const auto retry =
                fixture.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
            !retry) {
            overlappingRetryError = retry.error();
        }
        if (const auto reload =
                fixture.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload});
            !reload) {
            overlappingReloadError = reload.error();
        }
    };

    const auto retried = fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
    if (!retried) {
        UNSCOPED_INFO(retried.error().code() << ": " << retried.error().message());
    }
    REQUIRE(retried.has_value());
    CHECK(openedDuringRetry == 1);
    CHECK(fixture.audio.openCalls == opensBefore + 1);
    CHECK_FALSE(pauseElevenError.has_value());
    CHECK_FALSE(pauseTwelveError.has_value());
    REQUIRE(overlappingPlayError.has_value());
    CHECK(overlappingPlayError->code() == "player.command.transaction_in_progress");
    REQUIRE(overlappingRetryError.has_value());
    CHECK(overlappingRetryError->code() == "player.command.transaction_in_progress");
    REQUIRE(overlappingReloadError.has_value());
    CHECK(overlappingReloadError->code() == "player.command.transaction_in_progress");

    // The pending sources bind to the new run: the retry commits silently Paused at zero, without
    // emitting a frame or starting the new seat first.
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.controller->runEpoch() == 1);
    REQUIRE(fixture.audio.transport != nullptr);
    CHECK(fixture.audio.transport->snapshot().source.state ==
          cuexis::audio::PlaybackState::Stopped);

    // A committed transaction binds the pending sources to the new run: the deferred terminals
    // carry no failure, and a fresh read is empty.
    CHECK(fixture.controller->takePendingPauseTerminals().empty());

    // Releasing one source keeps the application paused; the last release resumes only once.
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play, .pauseSource = 11})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play, .pauseSource = 12})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK(fixture.audio.transport->snapshot().source.state ==
          cuexis::audio::PlaybackState::Playing);
    CHECK(fixture.controller->runEpoch() == 1);
}

TEST_CASE("PlayerController resolves pending pause sources with the retry failure cause",
          "[player][control][command][retry][pause][transaction][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);

    // The same real device-error admission as the success path: Retry owns the application and
    // reopens the seat, but the device-open step now fails after the Pause requests registered.
    REQUIRE(fixture.audio.transport->pause().has_value());
    fixture.audio.transport->failNextService();
    REQUIRE_FALSE(fixture.audio.transport->play().has_value());
    REQUIRE(fixture.audio.transport->snapshot().source.state ==
            cuexis::audio::PlaybackState::Error);

    std::optional<Error> pauseElevenError;
    std::optional<Error> pauseTwelveError;
    fixture.audio.failOpen = true;
    fixture.onOpenAudio = [&] {
        if (const auto pause = fixture.controller->apply(
                PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 11});
            !pause) {
            pauseElevenError = pause.error();
        }
        if (const auto pause = fixture.controller->apply(
                PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 12});
            !pause) {
            pauseTwelveError = pause.error();
        }
        // The same pending source stays idempotent: it does not add a second deferred terminal.
        CHECK(fixture.controller->apply(
            PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 11}));
    };

    const auto retried = fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
    REQUIRE_FALSE(retried.has_value());
    CHECK(retried.error().code() == "test.audio.device_open_failed");
    CHECK(contextValue(retried.error(), "command") == "retry");
    // The independent Pause requests were accepted against the transaction; they are not the
    // rejected overlap commands.
    CHECK_FALSE(pauseElevenError.has_value());
    CHECK_FALSE(pauseTwelveError.has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->runEpoch() == 0);

    // Contract 343: every request registered for the aborted future run is resolved by the same
    // failure cause as the transaction (it reports no freeze of a run that was never established).
    const auto terminals = fixture.controller->takePendingPauseTerminals();
    REQUIRE(terminals.size() == 2);
    CHECK(terminals[0].pauseSource == 11);
    CHECK(terminals[1].pauseSource == 12);
    for (const auto& terminal : terminals) {
        REQUIRE(terminal.failure.has_value());
        CHECK(terminal.failure->code() == retried.error().code());
        CHECK(terminal.failure->message() == retried.error().message());
        CHECK(contextValue(*terminal.failure, "command") == "retry");
    }
    CHECK(fixture.controller->takePendingPauseTerminals().empty());
}

TEST_CASE("PlayerController retry without pending sources starts the new run immediately",
          "[player][control][command][retry][pause][transaction]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    const auto opensBefore = fixture.audio.openCalls;
    REQUIRE(fixture.audio.transport != nullptr);

    REQUIRE(fixture.audio.transport->pause().has_value());
    fixture.audio.transport->failNextService();
    REQUIRE_FALSE(fixture.audio.transport->play().has_value());
    REQUIRE(fixture.audio.transport->snapshot().source.state ==
            cuexis::audio::PlaybackState::Error);

    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK(fixture.controller->runEpoch() == 1);
    CHECK(fixture.audio.openCalls == opensBefore + 1);
    REQUIRE(fixture.audio.transport != nullptr);
    CHECK(fixture.audio.transport->snapshot().source.state ==
          cuexis::audio::PlaybackState::Playing);
}

TEST_CASE("PlayerController rebuild repairs a picture fault and applies D-14 to playback",
          "[player][control][command][rebuild][fault]") {
    Fixture ordinary;
    REQUIRE(ordinary.load(chartClockProject).has_value());
    std::size_t sourceReads = 0;
    ordinary.onMakeSource = [&sourceReads]() { ++sourceReads; };
    ordinary.controller->markFailed("present");
    CHECK(ordinary.controller->state() == PlayerAppState::Failed);
    REQUIRE(ordinary.rebuild().has_value());
    CHECK(ordinary.controller->state() == PlayerAppState::Loaded);
    CHECK(sourceReads == 0);

    Fixture playing;
    REQUIRE(playing.load(chartClockProject).has_value());
    REQUIRE(playing.play().has_value());
    // Exercise recovery while the run is still active, before its 1750 ms presentation end.
    playing.controller->noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 1500.0, .simulationDeltaTimeMs = 16.0});
    playing.onMakeSource = [&sourceReads]() { ++sourceReads; };
    playing.controller->markFailed("present");
    CHECK(playing.controller->state() == PlayerAppState::Failed);
    REQUIRE(playing.rebuild().has_value());
    CHECK(playing.controller->state() == PlayerAppState::Playing);
    const auto target = playing.controller->consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(1500.0));
    CHECK(sourceReads == 0);
}

TEST_CASE("PlayerController keeps remaining pause reasons after a picture repair",
          "[player][control][command][rebuild][pause]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 1})
                .has_value());
    REQUIRE(fixture.controller->state() == PlayerAppState::Paused);

    fixture.controller->markFailed("present");
    REQUIRE(fixture.controller->state() == PlayerAppState::Failed);
    REQUIRE(fixture.rebuild().has_value());

    // The repaired picture does not turn a paused run into Loaded or Playing while an independent
    // pause reason is still held.
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play, .pauseSource = 1})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
}

TEST_CASE("PlayerController explicit mode Reload recovers audio content",
          "[player][control][command][mode][reload]") {
    Fixture fixture;
    REQUIRE_FALSE(fixture.load(audioProject).has_value());
    REQUIRE(fixture.controller->state() == PlayerAppState::Failed);

    const auto accepted = fixture.apply(
        PlayerCommand{.kind = PlayerCommandKind::Reload, .mode = PlaybackMode::CuexisAudio});
    REQUIRE(accepted.has_value());
    CHECK(fixture.controller->mode() == PlaybackMode::CuexisAudio);
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.controller->audio() != nullptr);
}

TEST_CASE("PlayerController retries the configured source after a source-stage failure",
          "[player][control][command][failure][source]") {
    Fixture fixture;
    // The first Load fails before a source identity exists: no lock is recorded.
    fixture.failSourceMake = true;
    REQUIRE_FALSE(fixture.loadAudio(audioProject).has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.sourceMakeCalls == 1);
    CHECK(fixture.controller->audio() == nullptr);

    // F5 asks the factory again because nothing was locked yet, then the audio content is prepared
    // with the clock remembered by the failed first load.
    fixture.failSourceMake = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.controller->mode() == PlaybackMode::CuexisAudio);
    CHECK(fixture.sourceMakeCalls == 2);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.store.metrics().registeredClips == 1);
}

TEST_CASE("PlayerController retry starts a new run from each prepared entry",
          "[player][control][command][retry]") {
    {
        Fixture fixture;
        REQUIRE(fixture.load(chartClockProject).has_value());
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(fixture.controller->runEpoch() == 1);
        // Every accepted Retry is a new run: the run epoch keeps increasing and the old one is not
        // restored by a later command.
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(fixture.controller->runEpoch() == 2);
    }
    {
        // Playing entry: Retry is admitted directly from the running state without any Pause/Stop
        // in between, and it starts a new run from zero.
        Fixture fixture;
        REQUIRE(fixture.load(chartClockProject).has_value());
        REQUIRE(fixture.play().has_value());
        fixture.controller->noteRuntimeFrame(
            cuexis::playback::RuntimeFrame{.chartTimeMs = 1200.0, .simulationDeltaTimeMs = 16.0});
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(fixture.controller->runEpoch() == 1);
        CHECK(fixture.controller->lastRuntimeFrame().chartTimeMs == 0.0);
    }
    {
        Fixture fixture;
        REQUIRE(fixture.load(chartClockProject).has_value());
        REQUIRE(fixture.play().has_value());
        REQUIRE(fixture.pause().has_value());
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(fixture.controller->runEpoch() == 1);
    }
    {
        Fixture fixture;
        REQUIRE(fixture.load(chartClockProject).has_value());
        REQUIRE(fixture.play().has_value());
        REQUIRE(fixture.stop().has_value());
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
    }
    {
        Fixture fixture;
        REQUIRE(fixture.loadAudio(audioProject).has_value());
        REQUIRE(fixture.play().has_value());
        fixture.controller->markFailed("present");
        REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(fixture.controller->runEpoch() == 1);
    }
}

TEST_CASE("PlayerController binds a pause accepted during a Reload to the new run",
          "[player][control][command][pause][reload]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    fixture.onMakeSource = [&fixture]() {
        PlayerCommand pause{.kind = PlayerCommandKind::Pause,
                            .pauseSource = cuexis::player::windowPauseSource};
        REQUIRE(fixture.controller->apply(std::move(pause)).has_value());
    };

    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.controller->runEpoch() == 1);

    // The pending source is held by the new run; releasing it lets Play start.
    REQUIRE(fixture
                .apply(PlayerCommand{.kind = PlayerCommandKind::Play,
                                     .pauseSource = cuexis::player::windowPauseSource})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
}

TEST_CASE("PlayerController keeps pause reasons per source until each is released",
          "[player][control][command][pause]") {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject).has_value());
    REQUIRE(fixture.play().has_value());

    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 1})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 2})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    // The same source is already held and needs no second freeze.
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Pause, .pauseSource = 1})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);

    // Releasing one reason keeps the application paused; releasing the last resumes.
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play, .pauseSource = 1})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Play, .pauseSource = 2})
                .has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK(fixture.controller->runEpoch() == 0);
}

TEST_CASE("PlayerController publishes Failed when a retry cannot start the new run",
          "[player][control][command][retry][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());

    // The seat itself is healthy, so Retry reaches the start step; the injected service failure
    // then makes the new run fail. The application must publish Failed instead of staying Playing
    // after the transport was already rewound.
    const auto before = snapshotBundle(fixture);
    fixture.audio.transport->failNextService();
    const auto retried = fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
    REQUIRE_FALSE(retried.has_value());
    CHECK(retried.error().code() == "audio.fake.service_failed");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    // A failed Retry does not commit a new run: the retained content and device path are A's, the
    // run epoch does not advance, and no extra bundle replacement is published.
    checkBundleUnchanged(fixture, before, PlayerAppState::Failed);
    CHECK(fixture.controller->runEpoch() == 0);
}

TEST_CASE("PlayerController HostClock Stop uses the injected realtime owner seam",
          "[player][control][stop][realtime]") {
    Fixture fixture;
    fixture.sourceProject = std::string{audioProject};
    REQUIRE(
        fixture
            .apply(PlayerCommand{.kind = PlayerCommandKind::Load, .mode = PlaybackMode::HostClock})
            .has_value());
    REQUIRE(fixture.play().has_value());
    CHECK(fixture.stopExecutionCalls == 0);

    REQUIRE(fixture.stop().has_value());
    CHECK(fixture.stopExecutionCalls == 1);
    CHECK(fixture.controller->state() == PlayerAppState::Stopped);
    CHECK(fixture.controller->runEndReason() == cuexis::player::PlayerRunEndReason::Stop);
    const auto again = fixture.stop();
    REQUIRE_FALSE(again.has_value());
    CHECK(again.error().code() == "player.command.duplicate");
    CHECK(fixture.stopExecutionCalls == 1);

    Fixture chart;
    REQUIRE(chart.load(chartClockProject).has_value());
    REQUIRE(chart.play().has_value());
    REQUIRE(chart.stop().has_value());
    CHECK(chart.stopExecutionCalls == 0);

    Fixture failed;
    failed.sourceProject = std::string{audioProject};
    REQUIRE(
        failed
            .apply(PlayerCommand{.kind = PlayerCommandKind::Load, .mode = PlaybackMode::HostClock})
            .has_value());
    REQUIRE(failed.play().has_value());
    failed.failStopExecution = true;
    const auto rejected = failed.stop();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.host_stop.failed");
    CHECK(failed.stopExecutionCalls == 1);
}

TEST_CASE("PlayerController retries a naturally ended run from the retained healthy content",
          "[player][control][command][retry][entry][d13]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    const auto loadedClip = fixture.controller->activeAudioHandle();
    REQUIRE(loadedClip.has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);
    REQUIRE(fixture.sourceMakeCalls == 1);
    const auto opensBefore = fixture.audio.openCalls;
    const auto clipPreparationsBefore = fixture.clipPreparationCalls;

    // The real fake device reaches end of stream; the controller observes the transport fact and
    // retires the run with an explicit natural-end marker.
    REQUIRE(fixture.audio.transport->advance(5000.0).has_value());
    const auto ended = fixture.audio.transport->snapshot();
    REQUIRE(ended.source.state == cuexis::audio::PlaybackState::Ended);
    fixture.controller->observeTransport(ended.source);
    REQUIRE(fixture.controller->state() == PlayerAppState::Stopped);
    REQUIRE(fixture.controller->runEndReason() == cuexis::player::PlayerRunEndReason::NaturalEnd);

    // D-13: Retry from the natural end reuses the parsed content, the healthy decoded clip and the
    // open device; it starts a new run at zero instead of replaying the old progress.
    REQUIRE(fixture.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Playing);
    CHECK(fixture.controller->runEpoch() == 1);
    CHECK(fixture.controller->runEndReason() == cuexis::player::PlayerRunEndReason::None);
    CHECK(fixture.sourceMakeCalls == 1);
    CHECK(fixture.clipPreparationCalls == clipPreparationsBefore);
    CHECK(fixture.audio.openCalls == opensBefore);
    CHECK(fixture.controller->activeAudioHandle() == loadedClip);
    CHECK(fixture.audio.transport->snapshot().source.positionMs == Catch::Approx(0.0));
    CHECK(fixture.controller->lastRuntimeFrame().chartTimeMs == 0.0);
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Ordinary playback never created a judgement/score/combo/adapter state to inherit.
    CHECK(fixture.controller->gameplay() == nullptr);
#endif
}

TEST_CASE("PlayerController picture repair resume failure is a fault, not a silent pause",
          "[player][control][command][rebuild][fault][d14]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    const auto loadedClip = fixture.controller->activeAudioHandle();
    REQUIRE(loadedClip.has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);
    fixture.controller->noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 1750.0, .simulationDeltaTimeMs = 16.0});

    // A presentation fault freezes the playing run; no independent pause reason is held.
    fixture.controller->markFailed("present");
    REQUIRE(fixture.controller->state() == PlayerAppState::Failed);
    REQUIRE(fixture.audio.transport->snapshot().source.state ==
            cuexis::audio::PlaybackState::Paused);

    // D-14's automatic resume from the frozen position fails on the real device. The application
    // must report the existing failure class instead of publishing a silent Paused state.
    fixture.audio.transport->failNextService();
    const auto rebuilt = fixture.rebuild();
    if (!rebuilt) {
        UNSCOPED_INFO(rebuilt.error().code() << ": " << rebuilt.error().message());
    }
    REQUIRE_FALSE(rebuilt.has_value());
    CHECK(rebuilt.error().code() == "audio.fake.service_failed");
    // The play step records command=play; the automatic rebuild then appends a second context entry
    // with the same key (command=rebuild), so both values must be asserted instead of the first
    // one.
    std::size_t playCommands = 0;
    std::size_t rebuildCommands = 0;
    for (const auto& entry : rebuilt.error().context()) {
        playCommands += entry.key == "command" && entry.value == "play" ? 1 : 0;
        rebuildCommands += entry.key == "command" && entry.value == "rebuild" ? 1 : 0;
    }
    CHECK(playCommands == 1);
    CHECK(rebuildCommands == 1);
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.audio.transport->snapshot().source.state == cuexis::audio::PlaybackState::Error);
    CHECK(fixture.controller->activeAudioHandle() == loadedClip);
    CHECK(fixture.controller->runEpoch() == 0);
}
