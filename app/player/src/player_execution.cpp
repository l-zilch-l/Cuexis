#include "player_execution.hpp"
#include "execution_host.hpp"
#include "player_assembly.hpp"
#include "player_control.hpp"
#include "player_frame_selection.hpp"
#include "player_gameplay.hpp"
#include "player_realtime_owner.hpp"
#include "scripted_playback_trace.hpp"
#include <SDL3/SDL.h>

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cuexis/audio_sdl/sdl_audio.hpp>
#include <cuexis/audio_sdl/wav_decoder.hpp>
#include <deque>
#include <limits>
#include <thread>

namespace cuexis::player {
using namespace playback;
using namespace playback::detail;
namespace {
struct Failure {
    core::Error error;
};
template <class T> auto take(core::Result<T> value) -> T {
    if (!value)
        throw Failure{std::move(value.error())};
    return std::move(*value);
}
void take(core::Result<void> value) {
    if (!value)
        throw Failure{std::move(value.error())};
}
auto nowUs() noexcept -> std::int64_t {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
auto error(const char* text) -> core::Error {
    return {"player.execution.test_only", text};
}
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
// Debug/candidate-only process-test seam: inject a real SDL key-down at a frame number. Release
// builds compile this out, so the production CLI and behavior surface do not grow.
auto testHookFrame(const char* name) -> std::optional<std::uint32_t> {
    std::size_t length = 0;
    if (getenv_s(&length, nullptr, 0, name) != 0 || length == 0)
        return std::nullopt;
    std::string text(length, '\0');
    if (getenv_s(&length, text.data(), text.size(), name) != 0 || length == 0)
        return std::nullopt;
    text.resize(length - 1);
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        return std::nullopt;
    return value;
}
#endif
class SdlDevice final : public OwnedAudioDevice {
  public:
    SdlDevice(audio_sdl::SdlAudioSubsystem subsystem, audio_sdl::SdlAudioTransport transport)
        : subsystem_(std::move(subsystem)), transport_(std::move(transport)) {}
    auto transport() noexcept -> audio::IAudioTransport& override {
        return transport_;
    }
    auto isolateCallbacks() -> core::Result<bool> override {
        return transport_.isolateCallbacks();
    }
    auto recheckDevice() -> core::Result<void> override {
        return transport_.recheckBoundDevice();
    }
    auto clockObservation() const noexcept -> std::optional<OwnedAudioClockObservation> override {
        auto sample = transport_.presentedClockObservation();
        return OwnedAudioClockObservation{sample.clock, sample.sampleMonotonicUs,
                                          sample.maximumPresentedFrame, sample.errorBoundUs};
    }

  private:
    audio_sdl::SdlAudioSubsystem subsystem_;
    audio_sdl::SdlAudioTransport transport_;
};
} // namespace
auto makeExecutionAudioFactory(const player_support::AudioDeviceProfile& profile, float gain)
    -> AudioWorker::DeviceFactory {
    return [profile,
            gain](audio::AudioClipStore& store) -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
        try {
            auto subsystem = audio_sdl::SdlAudioSubsystem::create();
            if (!subsystem)
                return core::unexpected(subsystem.error());
            auto config = audio::validateAudioConfig(
                {audio::AudioDeviceRequest::DefaultPlayback, 100, 50, gain});
            if (!config)
                return core::unexpected(config.error());
            core::Result<audio_sdl::SdlAudioTransport> transport =
                core::unexpected(error("Audio device has not opened"));
            if (profile.selector == player_support::AudioSelectorKind::SystemDefault) {
                transport = audio_sdl::SdlAudioTransport::create(*subsystem, store, *config);
            } else {
                auto devices = subsystem->enumeratePlaybackDevices();
                if (!devices)
                    return core::unexpected(devices.error());
                std::optional<audio_sdl::PlaybackDeviceTarget> target;
                for (const auto& device : *devices)
                    if (device.driver == profile.driver &&
                        device.deviceName == profile.deviceName) {
                        if (target)
                            return core::unexpected(error("Audio device is ambiguous"));
                        target = audio_sdl::PlaybackDeviceTarget{device.instanceId, device.driver,
                                                                 device.deviceName};
                    }
                if (!target)
                    return core::unexpected(error("Audio device is unavailable"));
                transport = audio_sdl::SdlAudioTransport::createForDevice(*subsystem, store,
                                                                          *config, *target);
            }
            if (!transport)
                return core::unexpected(transport.error());
            return std::unique_ptr<OwnedAudioDevice>{
                std::make_unique<SdlDevice>(std::move(*subsystem), std::move(*transport))};
        } catch (...) {
            return core::unexpected(error("Audio device allocation failed"));
        }
    };
}
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto runRealtimePlayer(const PlayerOptions& options, const player_support::AppConfigLoad& app,
                       PlayerLogger& logger, RealtimePlayerDevices devices)
    -> core::Result<void> try {
    if (!options.executionTestOnly)
        return core::unexpected(error("Production budgets are unaccepted"));
    auto profile = take(readPlayerGameplay(options));
    if (!profile.configuration.testOnly ||
        profile.configuration.engine[4] != "gameplay.execution.t4-k4.rpa.v1")
        return core::unexpected(
            error("Explicit testOnly rpa.v1 Gameplay configuration is required"));
    ClockMappingConfiguration mapping{{app.profile.outputCorrectionUs, 1}, {0, 1}, {0, 1}, {1, 1}};
    auto identity = take(RealtimeClock::calibrationIdentity(mapping));
    if (profile.configuration.calibration != identity)
        return core::unexpected(
            error("Gameplay calibration does not match the explicit test clock"));
    logger.info("player.execution", "testOnly: capacities are provisional; error bound 20ms, "
                                    "validity 500ms; no production budget acceptance");
    auto& runtime = devices.runtime;
    auto& window = devices.window;
    auto& backend = devices.backend;
    auto surface = std::move(devices.surface);
    if (!surface)
        return core::unexpected(error("Realtime window has no surface"));
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
    ScriptedPlaybackTrace pd5Trace;
#endif
    SchedulingProfile scheduling{500000, 20000, 4096, "player.b5.test-only.v1", true};
    ExecutionHostOptions hostOptions;
    hostOptions.showFps = options.showFps;
    if (options.clock == PlayerClockOption::Host)
        throw Failure{error("Execution main music requires the explicit Audio clock")};
    hostOptions.sourceMode = options.clock == PlayerClockOption::Audio ? PlaybackMode::HostClock
                                                                       : PlaybackMode::ChartClock;
    hostOptions.session = {128, 32, 4096, 128, 4096, 4096, true, nowUs};
    // The candidate realtime session consumes compiled chart v5/gameplay capsules; the historical
    // stable Playback capability set does not include those candidate capabilities, so the host
    // session would reject the source during preflight.
    hostOptions.session.capabilities = playback::PlaybackCapabilitySet{
        .version = 1,
        .ids = {std::string{playback::capabilityBehaviorEventV2}, "cuexis.chart.v5",
                "cuexis.animation.clip.v2", "cuexis.animation.layers.v1",
                "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
                "cuexis.source.cxt.v2", "cuexis.source.cxc.v1", "cuexis.gameplay.rpa.v1"}};
    hostOptions.session.delivery = {8, 8, 64U * 1024U * 1024U, 32};
    hostOptions.session.observation = {8U * 1024U * 1024U, 128, 8, 4096, 60'000'000, 5'000'000};
    hostOptions.audio.sessionScope = 1;
    hostOptions.audio.timeDomain = 1;
    hostOptions.audio.testOnly = true;
    hostOptions.audio.capacity = 128;
    hostOptions.audio.controlReserve = 32;
    hostOptions.audio.clipLimits = {4, audio::maxDecodedClipBytes, 512U * 1024U * 1024U};
    hostOptions.hostCapacity = 256;
    hostOptions.captureCapacity = 4096;
    hostOptions.captureReserve = 128;
    hostOptions.replyDeadline = std::chrono::seconds{5};
    const auto startupRotation = startupFrameRotation(options);
    const auto readFrameTarget = [&]() -> core::Result<playback::experimental::FrameTarget> {
        auto drawable = surface->drawableSize();
        if (!drawable) {
            return core::unexpected(std::move(drawable.error()));
        }
        const auto minimized = window.minimized();
        if (!minimized)
            return core::unexpected(minimized.error());
        // SDL can retain a positive pixel size while the window is minimized.
        return *minimized ? playback::experimental::FrameTarget{}
                          : fullDrawableTarget(*drawable, startupRotation);
    };
    hostOptions.realtime = SessionRealtimeStart{scheduling, mapping, {1, 1, 1}, "steady.us"};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // A compiled gameplay source is the NEXT v3 run: Resume keeps its RunKey. The legacy path
    // (no compiled gameplay) keeps incrementing runEpoch.
    if (options.gameplayPacked)
        hostOptions.resumePolicy = playback::detail::ResumeEpochPolicy::keepRun;
#endif
    std::unique_ptr<PlayerRealtimeOwner> owner;
    ExecutionHost* host = nullptr;
    std::optional<RealtimeClock> captureClock;
    bool readyForCapture = false;
    std::deque<PlayerInputAction> actions;
    bool quitting = false, stopped = false, overflow = false, faulted = false,
         focusPauseRequested = false;
    std::optional<core::Error> fault;
    std::uint64_t inputSequence = 0, noAudioSequence = 0, captureSegment = 0;
    std::int64_t anchorUs = nowUs(), anchorPositionUs = 0;
    std::optional<std::int64_t> pausedPositionUs;
    std::optional<GameplayReplay> seekHistory;
    std::int64_t seekHistoryHorizon = 0;
    std::optional<std::int64_t> previousPresentationTick;
    std::optional<std::uint64_t> scoreCursor;
    std::optional<DeliveryStatus> lastDeliveryStatus;
    std::uint64_t previousPresentationSegment = 0;
    std::uint64_t backendSegment = 0, logicalSegment = 0, underruns = 0;
    std::uint32_t backendRate = 0;
    auto observation = [&](const HostContext& context) -> core::Result<ClockObservation> {
        try {
            ClockObservation value{};
            value.monotonicDomain = "steady.us";
            value.segment = context.clockSegment;
            if (host->hasAudio()) {
                auto publication = host->audioPublication();
                const auto warmupDeadline = nowUs() + 500000;
                while (publication && !publication->sampleReady &&
                       publication->fault == AudioPublication::Fault::none &&
                       !publication->serviceError && nowUs() < warmupDeadline) {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                    publication = host->audioPublication();
                }
                if (!publication)
                    return core::unexpected(publication.error());
                if (publication->fault != AudioPublication::Fault::none ||
                    publication->serviceError)
                    return core::unexpected(
                        publication->serviceError.value_or(error("Audio owner fault")));
                if (!publication->sequence || !publication->clock.sampleRate ||
                    !publication->sampleReady)
                    return core::unexpected(error("Audio clock is not ready"));
                if (logicalSegment != context.clockSegment) {
                    logicalSegment = context.clockSegment;
                    backendSegment = publication->clock.source.discontinuityId;
                    underruns = publication->metrics.underrunCount;
                    backendRate = publication->clock.sampleRate;
                }
                value.publicationSequence = publication->sequence;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                pd5Trace.audio(publication->sequence, publication->metrics.underrunCount);
                pd5Trace.transport(publication->clock.source.positionMs,
                                   publication->clock.source.state == audio::PlaybackState::Ended);
#endif
                value.sampleMonotonicUs = publication->sampleMonotonicUs;
                value.presented = ClockFramePosition{publication->clock.presentedFrame,
                                                     publication->clock.sampleRate};
                if (publication->maximumPresentedFrame)
                    value.maximumPresented = ClockFramePosition{*publication->maximumPresentedFrame,
                                                                publication->clock.sampleRate};
                value.source = value.presented;
                value.deviceChanged = backendSegment != publication->clock.source.discontinuityId;
                value.underrun = publication->metrics.underrunCount != underruns;
                value.rateChanged = backendRate != publication->clock.sampleRate;
                value.playback = publication->clock.source.state == audio::PlaybackState::Playing
                                     ? ClockPlaybackState::Playing
                                 : publication->clock.source.state == audio::PlaybackState::Ended
                                     ? ClockPlaybackState::EndOfStream
                                 : publication->clock.source.state == audio::PlaybackState::Error
                                     ? ClockPlaybackState::Failed
                                     : ClockPlaybackState::Paused;
                value.errorBoundUs = std::max<std::int64_t>(20000, publication->errorBoundUs);
                value.quality = ClockQuality::Estimated;
            } else {
                value.publicationSequence = ++noAudioSequence;
                value.sampleMonotonicUs = nowUs();
                auto frozen = pausedPositionUs;
                if (host->state() == HostState::controlPreparing && host->pausedCut()) {
                    const auto cut = *host->pausedCut();
                    if ((cut > 0 && app.profile.outputCorrectionUs > INT64_MAX - cut) ||
                        (cut < 0 && app.profile.outputCorrectionUs < INT64_MIN - cut))
                        return core::unexpected(error("Paused clock position overflow"));
                    frozen = cut + app.profile.outputCorrectionUs;
                }
                const auto position =
                    frozen.value_or(anchorPositionUs + value.sampleMonotonicUs - anchorUs);
                value.presented = ClockFramePosition{position, 1000000};
                value.source = value.presented;
                value.playback = frozen ? ClockPlaybackState::Paused : ClockPlaybackState::Playing;
                value.errorBoundUs = 0;
                value.quality = ClockQuality::Exact;
            }
            value.validUntilMonotonicUs = value.sampleMonotonicUs + 500000;
            return value;
        } catch (...) {
            return core::unexpected(error("Clock observation failed"));
        }
    };
    auto pumpMain = [&]() -> core::Result<void> {
        try {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            pd5Trace.pump(static_cast<SDL_Window*>(window.lease().nativeHandle()));
#endif
            auto input = take(surface->pollInput());
            quitting |= input.quitRequested;
            if (input.focusLost) {
                focusPauseRequested = true;
                logger.info("player.execution.focus",
                            "Focus lost; reliable Pause requested; no synthetic key releases");
            }
            for (const auto action : input.actions) {
                if (action == PlayerInputAction::Quit)
                    quitting = true;
                else if (actions.size() < 64) {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                    if (action == PlayerInputAction::PlayPause ||
                        action == PlayerInputAction::Reload)
                        pd5Trace.action(action == PlayerInputAction::Reload,
                                        host && host->state() == HostState::paused);
#endif
                    actions.push_back(action);
                } else
                    overflow = true;
            }
            if (!readyForCapture || !host || faulted || input.keys.empty() || !captureClock ||
                captureSegment != host->context().clockSegment ||
                host->state() == HostState::closing || host->state() == HostState::closed)
                return {};
            auto clock = host->tail() ? core::Result<ClockObservation>{host->tail()->eof}
                                      : observation(host->context());
            if (!clock) {
                faulted = true;
                fault = clock.error();
                return {};
            }
            if (!captureClock || captureSegment != host->context().clockSegment)
                return {};
            // Capture has its own clock replica. Pumping during an owner reply must not advance
            // the coordinator's publication cursor past the observation that reply is using.
            auto ticks = host->tail() ? host->inputTicks(*clock)
                         : clock->playback == ClockPlaybackState::Paused
                             ? captureClock->observePaused(*clock, nowUs())
                         : clock->playback == ClockPlaybackState::EndOfStream
                             ? captureClock->observeEof(*clock, nowUs())
                             : captureClock->sample(*clock, nowUs());
            if (!ticks) {
                faulted = true;
                fault = ticks.error();
                return {};
            }
            for (const auto& key : input.keys)
                for (const auto& mapped : profile.keys)
                    if (mapped.scanCode == key.scanCode) {
                        if (inputSequence == UINT64_MAX ||
                            key.timestampNs > static_cast<std::uint64_t>(INT64_MAX)) {
                            overflow = true;
                            continue;
                        }
                        GameplayInput event{{ticks->observationTick},
                                            ++inputSequence,
                                            key.pressed ? GameplayInputAction::Press
                                                        : GameplayInputAction::Release,
                                            mapped.channel,
                                            mapped.domain,
                                            profile.configuration.sourceClass,
                                            {}};
                        event.rawTimestamps.device = static_cast<std::int64_t>(key.timestampNs);
                        event.rawTimestamps.hostArrival =
                            std::chrono::duration_cast<std::chrono::nanoseconds>(
                                std::chrono::steady_clock::now().time_since_epoch())
                                .count();
                        if (host->hasAudio() && !host->tail())
                            event.rawTimestamps.audioFrame = clock->presented->frame;
                        auto captured = host->capture(std::move(event));
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                        if (captured)
                            pd5Trace.captured();
#endif
                        if (!captured) {
                            if (host->tail() &&
                                captured.error().code() == "host.rpa.control_pending") {
                                logger.info(
                                    "player.execution.tail.input_closed",
                                    "Captured key is outside the declared tail input window");
                                continue;
                            }
                            faulted = true;
                            fault = captured.error();
                        }
                    }
            return {};
        } catch (...) {
            return core::unexpected(error("Main event pump failed"));
        }
    };
    ExecutionHostPorts ports{
        makeExecutionAudioFactory(app.profile, static_cast<float>(app.app.requested.gain)),
        audio_sdl::WavDecoder::decode, pumpMain, [&logger](playback::detail::CompletedRun&& run) {
            if (const auto* score = std::get_if<GameplayNormalizedScoreResult>(&run.result)) {
                logger.info("player.run.completed",
                            "Gameplay run finished; score=" + std::to_string(score->score) +
                                " j=" + std::to_string(score->j) + "/" +
                                std::to_string(score->jMax) + " c=" + std::to_string(score->c) +
                                "/" + std::to_string(score->cMax));
            } else {
                logger.info("player.run.completed", "Gameplay run finished");
            }
        }};
    ports.readFrameTarget = readFrameTarget;
    const auto startupInterrupted = [&] { return quitting || faulted || overflow; };
    const auto drawableAvailable = [](const playback::experimental::FrameTarget& target) {
        return target.extent.width != 0 && target.extent.height != 0;
    };
    // Close while the callbacks' local dependencies still exist during error unwinding.
    auto start = [&]() {
        hostOptions.frameLayout = makePlayerFrameLayoutBinding(*backend);
        owner = std::make_unique<PlayerRealtimeOwner>(*backend, hostOptions, ports);
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (const char* failClose = std::getenv("CUEXIS_PLAYER_TEST_CLOSE_FAIL");
            failClose != nullptr && *failClose != '\0') {
            owner->testSetCloseAttempt([]() -> core::Result<void> {
                return core::unexpected(
                    core::Error{"player.realtime.close_injected", "Injected close failure"});
            });
        }
#endif
        std::optional<GameplayContent> gameplay;
        // A compiled gameplay-entry.v2 record is already the prepared source; attaching the
        // --gameplay-packed bytes as well would require a second prepared runtime owner.
        if (options.gameplayPacked && !candidateSelectsCompiledGameplayEntry(options))
            gameplay.emplace(
                take(readPlayerGameplayContent(*options.gameplayPacked, profile.configuration)));
        take(owner->start(take(openConfiguredPlaybackSource(options)), std::move(gameplay)));
        host = &owner->host();
        captureClock.emplace(take(
            RealtimeClock::create(scheduling, mapping, "steady.us", host->context().clockSegment)));
        captureSegment = host->context().clockSegment;
        anchorUs = nowUs();
        anchorPositionUs = app.profile.outputCorrectionUs;
        pausedPositionUs.reset();
        logicalSegment = 0;
        seekHistory.reset();
        previousPresentationTick.reset();
        scoreCursor.reset();
    };
    // Establish a retained frame before controls can freeze a new session.
    const auto prime = [&]() -> bool {
        const auto firstFrameDeadline = nowUs() + 5000000;
        while (!startupInterrupted() && drawableAvailable(take(readFrameTarget()))) {
            const auto clock = take(observation(host->context()));
            const auto decision = take(host->advance(clock));
            if (startupInterrupted())
                return false;
            if (decision.disposition == GameplayAdvanceDisposition::Executed) {
                const auto ticks = take(host->inputTicks(clock));
                const bool primed = take(host->establishInitialPresentation(
                    ticks.presentationTick,
                    {static_cast<double>(ticks.presentationTick) / 1000.0, 0.0,
                     host->context().clockSegment},
                    [&]() -> core::Result<bool> {
                        if (auto pumped = pumpMain(); !pumped)
                            return core::unexpected(std::move(pumped.error()));
                        if (startupInterrupted())
                            return false;
                        auto target = readFrameTarget();
                        if (!target)
                            return core::unexpected(std::move(target.error()));
                        if (!drawableAvailable(*target))
                            return false;
                        if (nowUs() >= firstFrameDeadline)
                            return core::unexpected(error("Initial frame did not present"));
                        host->waitFor(std::chrono::milliseconds{1});
                        return true;
                    }));
                if (!primed || startupInterrupted())
                    return false;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                pd5Trace.firstPresent(host->hasAudio());
#endif
                previousPresentationTick = ticks.presentationTick;
                previousPresentationSegment = host->context().clockSegment;
                return true;
            }
            if (decision.disposition == GameplayAdvanceDisposition::Failed ||
                decision.disposition == GameplayAdvanceDisposition::ClockInvalidNotExecuted)
                throw Failure{decision.error.value_or(error("Initial frame did not execute"))};
            if (nowUs() >= firstFrameDeadline)
                throw Failure{error("Initial frame did not execute")};
            take(pumpMain());
            host->waitFor(std::chrono::milliseconds{1});
        }
        return false;
    };
    // Closes the owner on every exit (including exceptions) before the caller closes its backend.
    // A close failure on the exception path cannot replace the in-flight failure, so it is logged
    // instead of being silently discarded; the normal return path closes explicitly below and
    // returns the error (D-16).
    struct OwnerCloseGuard final {
        std::unique_ptr<PlayerRealtimeOwner>& owner;
        PlayerLogger& logger;
        ~OwnerCloseGuard() {
            if (!owner || owner->closed())
                return;
            try {
                auto closed = owner->close();
                if (!closed)
                    logger.warn("player.realtime.close",
                                std::string{"Owner close on unwind failed: "} +
                                    std::string{closed.error().message()});
            } catch (...) {
                logger.warn("player.realtime.close", "Owner close on unwind threw");
            }
        }
    } ownerCloseGuard{owner, logger};
    const auto pause = [&] {
        take(host->pause(observation));
        logger.info("player.execution.control",
                    "Paused at cut=" + std::to_string(host->pausedCut().value_or(0)));
        if (!host->hasAudio()) {
            const auto cut = host->pausedCut();
            if (!cut)
                throw Failure{error("Pause did not publish its actual cut")};
            if ((*cut > 0 && app.profile.outputCorrectionUs > INT64_MAX - *cut) ||
                (*cut < 0 && app.profile.outputCorrectionUs < INT64_MIN - *cut))
                throw Failure{error("Paused physical position overflow")};
            pausedPositionUs = *cut + app.profile.outputCorrectionUs;
        }
    };
    const auto closeForRestart = [&] {
        readyForCapture = false;
        take(owner->close());
        if (owner->exitCode() != 0)
            throw Failure{error("Realtime owner exited with a Failed run")};
        owner.reset();
        host = nullptr;
        backend.reset();
    };
    const auto load = [&](bool keepPaused) {
        while (!startupInterrupted()) {
            const auto target = take(readFrameTarget());
            if (!drawableAvailable(target)) {
                take(pumpMain());
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
                continue;
            }
            hostOptions.viewport = target.extent;
            if (!backend) {
                backend.emplace(take(createPlayerBackend(runtime, window, app.app.requested.vsync,
                                                         options.shaderCacheDirectory, logger)));
            }
            start();
            if (!prime()) {
                // Retire provisional audio and workers before waiting for a restored drawable.
                closeForRestart();
                continue;
            }
            if (keepPaused)
                pause();
            readyForCapture = !startupInterrupted();
            return;
        }
    };
    load(false);
    bool terminalExecuted{};
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
    const auto testEscapeFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES");
    const auto testStopHoldMs = testHookFrame("CUEXIS_PLAYER_TEST_STOP_HOLD_MS").value_or(0);
    const auto testStopFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES");
    const auto testRetryFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES");
    const SDL_WindowID testWindowId =
        SDL_GetWindowID(static_cast<SDL_Window*>(window.lease().nativeHandle()));
    const auto pushTestKey = [testWindowId](SDL_Scancode scanCode) {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = testWindowId;
        event.key.scancode = scanCode;
        event.key.key = SDL_GetKeyFromScancode(scanCode, SDL_KMOD_NONE, false);
        event.key.down = true;
        static_cast<void>(SDL_PushEvent(&event));
    };
    std::uint64_t realtimeFrameCount = 0;
    bool testEscapeSent = false, testStopSent = false, testRetrySent = false;
#endif
    while (!quitting && !faulted && !overflow) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
        ++realtimeFrameCount;
        if (testEscapeFrame && !testEscapeSent && realtimeFrameCount >= *testEscapeFrame) {
            pushTestKey(SDL_SCANCODE_ESCAPE);
            testEscapeSent = true;
        }
        if (testStopFrame && !testStopSent && realtimeFrameCount >= *testStopFrame) {
            pushTestKey(SDL_SCANCODE_S);
            testStopSent = true;
        }
        if (testRetryFrame && !testRetrySent && realtimeFrameCount >= *testRetryFrame) {
            pushTestKey(SDL_SCANCODE_R);
            testRetrySent = true;
        }
#endif
        take(pumpMain());
        if (faulted || overflow || quitting)
            break;
        if (stopped) {
            // Stop is a run terminal, not a process terminal: keep pumping the window and input
            // loop until an explicit Quit, without advancing or settling the run again.
            if (testStopHoldMs != 0)
                std::this_thread::sleep_for(std::chrono::milliseconds{testStopHoldMs});
            continue;
        }
        auto clock = host->tail() ? host->tail()->eof : take(observation(host->context()));
        if (clock.playback == ClockPlaybackState::EndOfStream && !host->tail()) {
            // Explicit natural-end marker: the run reached its end of stream without a Stop. The
            // legacy evidence could only infer this boundary from the content duration.
            logger.info("player.lifecycle.natural_end",
                        "Audio end of stream observed; an explicit tail input deadline decides the "
                        "terminal horizon");
            if (!options.executionTailDeadline)
                throw Failure{core::Error{"host.rpa.profile_incomplete",
                                          "EOF requires explicit --execution-tail-input-deadline"}};
            std::int64_t deadline{};
            const auto& text = *options.executionTailDeadline;
            const auto parsed = std::from_chars(text.data(), text.data() + text.size(), deadline);
            if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
                throw Failure{error("Invalid tail input deadline")};
            take(host->beginTail(clock,
                                 {{1, 1}, deadline, 20000, "B5 explicit test-only tail", true}));
            captureSegment = host->context().clockSegment;
        }
        if (focusPauseRequested) {
            focusPauseRequested = false;
            if (host->state() == HostState::running) {
                pause();
            }
            continue;
        }
        if (!actions.empty()) {
            const auto action = actions.front();
            actions.pop_front();
            if (action == PlayerInputAction::PlayPause) {
                if (host->state() == HostState::running) {
                    pause();
                } else if (host->state() == HostState::paused) {
                    if (pausedPositionUs) {
                        anchorPositionUs = *pausedPositionUs;
                        anchorUs = nowUs();
                        pausedPositionUs.reset();
                    }
                    take(host->resume(observation));
                    terminalExecuted = false;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                    pd5Trace.resumed();
#endif
                    captureClock.emplace(take(RealtimeClock::create(
                        scheduling, mapping, "steady.us", host->context().clockSegment)));
                    captureSegment = host->context().clockSegment;
                    logger.info("player.execution.control",
                                "Resumed segment=" + std::to_string(captureSegment));
                }
            } else if (action == PlayerInputAction::Reload) {
                terminalExecuted = false;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                pd5Trace.resumed();
#endif
                const bool keepPaused = host->state() == HostState::paused;
                closeForRestart();
                load(keepPaused);
                if (startupInterrupted())
                    continue;
                logger.info("player.execution.reload",
                            std::string{"RestartAtZero completed; state="} +
                                (host->state() == HostState::paused ? "paused" : "running"));
            } else if (action == PlayerInputAction::Stop) {
                take(owner->stop([&](const HostContext& context) { return observation(context); }));
                logger.info("player.execution.stop",
                            "Gameplay Stop sealed the active run; window remains open");
                stopped = true;
            } else if (action == PlayerInputAction::SeekBackward ||
                       action == PlayerInputAction::SeekForward) {
                auto ticks = clock.playback == ClockPlaybackState::Paused
                                 ? take(captureClock->observePaused(clock, nowUs()))
                                 : take(captureClock->sample(clock, nowUs()));
                if (host->state() == HostState::running)
                    pause();
                if (!seekHistory || ticks.horizon > seekHistoryHorizon) {
                    seekHistory = take(host->archive());
                    seekHistoryHorizon = ticks.horizon;
                }
                auto replay = *seekHistory;
                // Historical forward seeks cannot invent uncaptured future evidence.
                const auto horizon = action == PlayerInputAction::SeekBackward
                                         ? std::max<std::int64_t>(0, ticks.horizon - 5000000)
                                         : std::min(seekHistoryHorizon, ticks.horizon + 5000000);
                auto cut = take(host->replayCut(replay, {horizon}));
                anchorPositionUs = horizon + app.profile.outputCorrectionUs;
                anchorUs = nowUs();
                pausedPositionUs.reset();
                take(host->seek(replay, cut, {horizon}, observation));
                captureClock.emplace(take(RealtimeClock::create(scheduling, mapping, "steady.us",
                                                                host->context().clockSegment)));
                captureSegment = host->context().clockSegment;
            } else {
                logger.info("player.execution.control",
                            "Seek/Rebuild require explicit archive cut or device recovery; "
                            "ordinary playback stopped");
                faulted = true;
                fault = error("This control requires an explicit replay cut");
            }
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            pd5Trace.confirmed();
#endif
            continue;
        }
        auto ticks = take(host->inputTicks(clock));
        if (host->state() == HostState::running && !terminalExecuted) {
            auto result = host->advance(clock);
            if (!result && result.error().code() == "host.rpa.control_pending" &&
                host->state() == HostState::running)
                continue;
            auto decision = take(std::move(result));
            if (host->tail() && decision.disposition == GameplayAdvanceDisposition::Executed &&
                decision.request.horizon.value >= host->tail()->terminalHorizon) {
                logger.info("player.execution.tail.complete",
                            "Declared terminal horizon actually executed");
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                // The trace still requires its explicit Close after EOF. Frames while waiting
                // are frozen redraws and do not certify a longer steady execution trajectory.
                if (pd5Trace.active()) {
                    terminalExecuted = true;
                    pd5Trace.terminalExecuted();
                } else
#endif
                    break;
            }
            if (decision.disposition == GameplayAdvanceDisposition::Failed ||
                decision.disposition == GameplayAdvanceDisposition::ClockInvalidNotExecuted)
                throw Failure{decision.error.value_or(error("Execution advance failed"))};
        }
        const auto delta =
            previousPresentationTick && previousPresentationSegment == host->context().clockSegment
                ? static_cast<double>(ticks.presentationTick - *previousPresentationTick) / 1000.0
                : 0.0;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        const auto pd5RequestStart = nowUs();
        const auto previousTarget = host->frameTarget();
#endif
        auto sampled = host->trySample(ticks.presentationTick,
                                       {static_cast<double>(ticks.presentationTick) / 1000.0, delta,
                                        host->context().clockSegment},
                                       host->state() == HostState::paused || terminalExecuted);
        if (!sampled && sampled.error().code() == "host.rpa.control_pending" &&
            host->state() == HostState::running)
            continue;
        auto delivered = take(std::move(sampled));
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        if (!sameFrameTarget(previousTarget, host->frameTarget())) {
            pd5Trace.confirmed("resize");
        }
#endif
        // A successful request has already committed the logical update, even without delivery.
        previousPresentationTick = ticks.presentationTick;
        previousPresentationSegment = host->context().clockSegment;
        if (!delivered) {
            if (lastDeliveryStatus != host->deliveryStatus()) {
                logger.info(
                    "player.execution.delivery",
                    host->deliveryStatus() == DeliveryStatus::noRetainedFrame
                        ? "NoRetainedFrame: retained redraw unavailable; waiting for legal update"
                        : "Delivery skipped: request unavailable or storage credit held by "
                          "readers");
                lastDeliveryStatus = host->deliveryStatus();
            }
            host->waitFor(std::chrono::milliseconds{1});
            continue;
        }
        lastDeliveryStatus = DeliveryStatus::transferred;
        auto frame = std::move(*delivered);
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        const auto pd5Ready = nowUs();
#endif
        if (frame.source && frame.source->hasFold &&
            (!scoreCursor || *scoreCursor != frame.source->factCursor)) {
            const auto result = take(host->queryGameplay());
            const auto score = take(result.score());
            logger.info("player.execution.judgement",
                        "score=" + std::to_string(score.score) + " combo=" +
                            std::to_string(score.combo) + " hits=" + std::to_string(score.hits) +
                            " misses=" + std::to_string(score.misses) +
                            " factCursor=" + std::to_string(*frame.source->factCursor));
            scoreCursor = frame.source->factCursor;
        }
        auto presented = take(host->present(frame));
        if (presented.status == PresentStatus::dropped) {
            // A stale deadline or a changed target is not a renderer fault: drop this attempt and
            // request a new frame for the current target.
            continue;
        }
        if (presented.status != PresentStatus::succeeded)
            throw Failure{error("Present was not confirmed")};
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        pd5Trace.present(pd5RequestStart, pd5Ready);
#endif
    }
    if (owner) {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        const bool pd5HadAudio = host->hasAudio();
        bool pd5ReplayEqual = true;
        if (pd5Trace.active()) {
            const auto expected = take(host->queryGameplay());
            const auto finalScore = take(expected.score());
            pd5Trace.judgement(finalScore.score, finalScore.hits, finalScore.misses);
            const auto replay = take(host->evaluateReplay(take(host->archive())));
            pd5ReplayEqual = replay.evidenceValid && take(expected.sameResult(replay.result));
        }
#endif
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
        if (owner->exitCode() != 0)
            logger.warn("player.realtime.exit_predicate_before_close",
                        "owner failed=" + std::string{owner->failed() ? "1" : "0"} +
                            " hostFailed=" + std::string{host->failedUnrecovered() ? "1" : "0"});
#endif
        auto closed = owner->close();
        if (!closed)
            return core::unexpected(std::move(closed.error()));
        if (owner->exitCode() != 0) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            const auto& firstClose = owner->testFirstCloseError();
            std::string detail{"owner exit=1; closeAttempts="};
            detail += std::to_string(owner->testCloseAttempts());
            detail += " firstClose=";
            detail += firstClose ? firstClose->code() : "none";
            detail += " ";
            detail += firstClose ? firstClose->message() : "";
            logger.warn("player.realtime.exit_predicate", detail);
#endif
            return core::unexpected(error("Realtime owner exited with a Failed run"));
        }
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        pd5Trace.finish(pd5HadAudio, pd5ReplayEqual);
#endif
    }
    if (overflow)
        return core::unexpected(
            error("Deferred event capacity exceeded; ordinary capture stopped"));
    if (faulted)
        return core::unexpected(fault.value_or(error("Execution is suspended")));
    return {};
} catch (const Failure& failure) {
    return core::unexpected(failure.error);
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
} catch (const std::exception& failure) {
    return core::unexpected(
        error((std::string{"Execution Player trace failed: "} + failure.what()).c_str()));
#endif
} catch (...) {
    return core::unexpected(error("Execution Player allocation failed"));
}
#endif
} // namespace cuexis::player
