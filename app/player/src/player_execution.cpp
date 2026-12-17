#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#endif
#include "execution_host.hpp"
#include "player_assembly.hpp"
#include "player_control.hpp"
#include "player_execution.hpp"
#include "player_frame_selection.hpp"
#include "player_gameplay.hpp"
#include "player_realtime_owner.hpp"
#include "scripted_playback_trace.hpp"
#include "session_control_policy.hpp"
#include <SDL3/SDL.h>

#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cuexis/audio_sdl/sdl_audio.hpp>
#include <cuexis/audio_sdl/wav_decoder.hpp>
#include <deque>
#include <filesystem>
#include <limits>
#include <thread>
#include <utility>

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
auto testHookString(const char* name) -> std::optional<std::string> {
    std::size_t length = 0;
    if (getenv_s(&length, nullptr, 0, name) != 0 || length == 0)
        return std::nullopt;
    std::string text(length, '\0');
    if (getenv_s(&length, text.data(), text.size(), name) != 0 || length == 0)
        return std::nullopt;
    text.resize(length - 1);
    if (text.empty())
        return std::nullopt;
    return text;
}
auto testHookFrame(const char* name) -> std::optional<std::uint32_t> {
    const auto text = testHookString(name);
    if (!text)
        return std::nullopt;
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text->data(), text->data() + text->size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text->data() + text->size())
        return std::nullopt;
    return value;
}
auto testHookPath(const char* name) -> std::optional<std::filesystem::path> {
    const auto text = testHookString(name);
    if (!text)
        return std::nullopt;
    return std::filesystem::path{*text};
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
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
[[nodiscard]] auto playerTestHookSourceReadCount() noexcept -> std::uint64_t;
#endif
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
    const auto drawableAvailable = [](const playback::experimental::FrameTarget& target) {
        return target.extent.width != 0 && target.extent.height != 0;
    };
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
    const bool testFrozenResume = testHookFrame("CUEXIS_PLAYER_TEST_FROZEN_RESUME") == 1;
    bool testInterruptRetry = false;
    playback::experimental::FrameTarget testPresentTarget{};
    unsigned testRejectedSpace = 0;
    unsigned testMappedTransitions = 0;
#endif
    hostOptions.realtime = SessionRealtimeStart{scheduling, mapping, {1, 1, 1}, "steady.us"};
    ExecutionHost* host = nullptr;
    std::optional<RealtimeClock> captureClock;
    bool readyForCapture = false;
    std::deque<PlayerInputAction> actions;
    struct PendingPause {
        std::uint64_t job;
        HostContext origin;
        session_control::DeviceWaitWindow wait;
        bool expired{}, retry{};
    };
    std::optional<PendingPause> pendingPause;
    auto deviceWait = hostOptions.replyDeadline;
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
                while (publication &&
                       (!publication->sampleReady || !publication->clock.sampleRate) &&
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
    const auto spaceBlocked = [&](const playback::experimental::FrameTarget& target) {
        if (drawableAvailable(target) && !host->frozenRedrawPending(target))
            return false;
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (testFrozenResume && drawableAvailable(target))
            ++testRejectedSpace;
#endif
        logger.info("player.execution.visual_resume_wait", "Space rejected before frozen present");
        return true;
    };
    auto pumpMain = [&]() -> core::Result<void> {
        try {
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            pd5Trace.pump(static_cast<SDL_Window*>(window.lease().nativeHandle()));
#endif
            auto input = take(surface->pollInput());
            const bool wasQuitting = quitting;
            quitting |= input.quitRequested;
            if (pendingPause) {
                // Do not capture against an old audio publication or queue overlapping controls.
                // One Retry intent belongs to this Pause until its owner finishes the transaction.
                for (const auto action : input.actions) {
                    if (action == PlayerInputAction::Quit)
                        quitting = true;
                    else if (action == PlayerInputAction::Retry && !pendingPause->retry) {
                        pendingPause->retry = true;
                        logger.info("player.execution.wait_retry",
                                    "Retry deferred job=" + std::to_string(pendingPause->job));
                    }
                }
                if (quitting && !wasQuitting)
                    logger.info("player.execution.wait_quit",
                                "Quit accepted job=" + std::to_string(pendingPause->job));
                return {};
            }
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
            if (testFrozenResume) {
                for (const auto& key : input.keys)
                    if (key.scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_SPACE))
                        return core::unexpected(error("Space leaked into the gameplay key stream"));
            }
#endif
            if (input.focusLost) {
                focusPauseRequested = true;
                logger.info("player.execution.focus",
                            "Focus lost; reliable Pause requested; no synthetic key releases");
            }
            for (const auto action : input.actions) {
                // Reject on receipt so an early Space cannot survive in the action queue until
                // a later frame succeeds. Recheck deferred actions at the point of use below.
                if (action == PlayerInputAction::PlayPause && host && !stopped &&
                    spaceBlocked(take(readFrameTarget())))
                    continue;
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
            if (!readyForCapture || !host || host->naturalSettled() || faulted ||
                input.keys.empty() || !captureClock ||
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
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                        if (testFrozenResume && captured &&
                            key.scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_D)) {
                            if (host->state() != HostState::running || testMappedTransitions >= 2 ||
                                key.pressed != (testMappedTransitions == 0) ||
                                mapped.channel != "lane.one" ||
                                mapped.domain != "domain.binding.one")
                                return core::unexpected(error("D-14 mapped capture order changed"));
                            ++testMappedTransitions;
                        }
#endif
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
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
    if (testFrozenResume) {
        ports.readFrameTarget = [&] {
            auto current = readFrameTarget();
            if (current)
                testPresentTarget = *current;
            return current;
        };
    }
    // Hold only the requested Pause fence on the real worker. The watchdog also releases it
    // if startup, injection, or event processing fails before the scenario can finish.
    struct AudioGate {
        std::atomic<bool> armed{}, inputSeen{};
        std::atomic<std::uint64_t> job{};
        std::atomic<std::int64_t> enteredUs{};
    };
    std::shared_ptr<AudioGate> gate;
    const auto testWaitAction = testHookFrame("CUEXIS_PLAYER_TEST_AUDIO_WAIT_ACTION");
    const bool testRetryQuit = testWaitAction == 3;
    if (testWaitAction) {
        const auto limit = testHookFrame("CUEXIS_PLAYER_TEST_AUDIO_WAIT_MS");
        const char* track = SDL_getenv("CUEXIS_PLAYER_TEST_AUDIO_TRACK");
        if (!limit || !track || (*testWaitAction != 1 && *testWaitAction != 2 && !testRetryQuit))
            throw Failure{error("Invalid AudioWorker test settings")};
        std::size_t size = 0;
        std::unique_ptr<void, decltype(&SDL_free)> wav{SDL_LoadFile(track, &size), &SDL_free};
        if (!wav || !size)
            throw Failure{error("Could not load AudioWorker test track")};
        const auto* bytes = static_cast<const std::byte*>(wav.get());
        ports.testAudioTrack.assign(bytes, bytes + size);
        deviceWait = std::chrono::milliseconds{*limit};
        hostOptions.deviceWaitUnbounded = *limit == 0;
        gate = std::make_shared<AudioGate>();
        hostOptions.audio.beforeDispatchForTest = [gate](std::uint64_t id,
                                                         const AudioWorkerCommand& command) {
            if (command.kind != AudioWorkerCommandKind::fence || !gate->armed.exchange(false))
                return;
            const auto entered = nowUs();
            gate->job = id;
            gate->enteredUs = entered;
            while (nowUs() - entered < 3'000'000 &&
                   (!gate->inputSeen.load() || nowUs() - entered < 700'000))
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
        };
        ports.audioAcknowledgedForTest = [gate, &logger](std::uint64_t id) {
            if (gate->job == id)
                logger.info("player.execution.wait_ack", "Audio ACK job=" + std::to_string(id));
        };
    }
#endif
    const auto startupInterrupted = [&] { return quitting || faulted || overflow; };
    // The owner, including a partially started host, must be destroyed before the ports and
    // their captured state. The host destructor can still pump while draining an unclosed job.
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<std::int64_t> rendererCloseStartUs;
    std::optional<std::int64_t> rendererCloseElapsedUs;
#endif
    std::unique_ptr<PlayerRealtimeOwner> owner;
    bool compiledRealtime = false;
    auto start = [&](bool startSilent) {
        // Resolve the candidate CXC once. Use the selected source to identify the compiled
        // entry so omitting the separate packed gameplay option still selects the same policy.
        auto opened = take(openConfiguredPlaybackSourceForLoad(options));
        compiledRealtime = opened.compiledGameplayEntry;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        hostOptions.resumePolicy = compiledRealtime || options.gameplayPacked
                                       ? playback::detail::ResumeEpochPolicy::keepRun
                                       : playback::detail::ResumeEpochPolicy::legacyNewRun;
#endif
        hostOptions.frameLayout = makePlayerFrameLayoutBinding(*backend);
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        const auto closeFailureMode = testHookFrame("CUEXIS_PLAYER_TEST_CLOSE_FAIL");
        ports.beforeClosePhase = [&, closeFailureMode, failOnce = true](
                                     ExecutionClosePhase phase) mutable -> core::Result<void> {
            if (phase == ExecutionClosePhase::rendererClose && !rendererCloseStartUs)
                rendererCloseStartUs = nowUs();
            if (phase == ExecutionClosePhase::audioClose && rendererCloseStartUs &&
                !rendererCloseElapsedUs)
                rendererCloseElapsedUs = nowUs() - *rendererCloseStartUs;
            if (phase != ExecutionClosePhase::cleanup)
                return {};
            if (closeFailureMode == 1 && std::exchange(failOnce, false))
                return core::unexpected(core::Error{"player.realtime.close_cleanup_injected",
                                                    "Injected first cleanup failure"});
#if !defined(NDEBUG)
            // Preserve the injected failure through emergency host destruction.
            if (closeFailureMode == 2)
                return core::unexpected(core::Error{"player.realtime.close_cleanup_persistent",
                                                    "Injected persistent cleanup failure"});
#endif
            return {};
        };
#endif
        owner = std::make_unique<PlayerRealtimeOwner>(*backend, hostOptions, ports);
        std::optional<GameplayContent> gameplay;
        // A compiled gameplay-entry.v2 record is already the prepared source; attaching the
        // --gameplay-packed bytes as well would require a second prepared runtime owner.
        if (options.gameplayPacked && !opened.compiledGameplayEntry)
            gameplay.emplace(
                take(readPlayerGameplayContent(*options.gameplayPacked, profile.configuration)));
        take(owner->start(std::move(opened.source), std::move(gameplay), startSilent));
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
        if (startSilent && !host->hasAudio()) {
            pausedPositionUs = 0;
            anchorPositionUs = 0;
            anchorUs = nowUs();
        }
    };
    // Establish a retained frame before controls can freeze a new session.
    const auto prime = [&](bool startPaused) -> bool {
        const auto firstFrameDeadline = nowUs() + 5000000;
        const auto waitForRetained = [&]() -> core::Result<bool> {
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
        };
        if (startPaused) {
            // A new host has no retained frame yet. Present the real zero-position frame while
            // the silent audio binding is still held, then use the same real clock observation as
            // ordinary Pause. The first sample must construct the frozen frame context.
            if (!host->hasAudio()) {
                pausedPositionUs = 0;
                anchorPositionUs = 0;
                anchorUs = nowUs();
            }
            const bool primed = take(host->establishInitialPresentation(
                0, {0.0, 0.0, host->context().clockSegment}, waitForRetained));
            if (!primed || startupInterrupted())
                return false;
            take(host->pause(observation));
            if (!host->pausedCut() || *host->pausedCut() != 0)
                throw Failure{error("Initial Pause did not seal zero")};
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            pd5Trace.firstPresent(host->hasAudio());
#endif
            previousPresentationTick = 0;
            previousPresentationSegment = host->context().clockSegment;
            return true;
        }
        while (!startupInterrupted() && drawableAvailable(take(readFrameTarget()))) {
            const auto clock = take(observation(host->context()));
            const auto decision = take(host->advance(clock));
            if (startupInterrupted())
                return false;
            if (decision.disposition == GameplayAdvanceDisposition::Executed) {
                const auto ticks = take(host->inputTicks(clock));
                const RuntimeFrame initial{static_cast<double>(ticks.presentationTick) / 1000.0,
                                           0.0, host->context().clockSegment};
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                if (testInterruptRetry) {
                    // Lose the drawable after a real publication and delivery, before present.
                    const auto frame =
                        take(host->trySample(ticks.presentationTick, initial, false));
                    if (!frame || frame->context != host->context())
                        throw Failure{error("Retry did not sample its new run")};
                    take(window.setMinimized(true));
                    logger.info("player.execution.visual_retry_sampled",
                                "Lost drawable after sampling the new run before present");
                    return false;
                }
#endif
                const bool primed = take(host->establishInitialPresentation(
                    ticks.presentationTick, initial, waitForRetained));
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
    const auto pauseFinished = [&] {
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
    const auto trackPendingPause = [&] {
        const auto job = host->windowPauseJob();
        if (!job)
            return false;
        pendingPause.emplace(PendingPause{
            *job, host->context(),
            session_control::makeDeviceWaitWindow(std::chrono::steady_clock::now(), deviceWait,
                                                  hostOptions.deviceWaitUnbounded)});
        return true;
    };
    const auto pollPendingPause = [&] {
        if (host->windowPauseJob() != pendingPause->job || host->context() != pendingPause->origin)
            throw Failure{error("Pending Pause identity changed")};
        if (!take(host->pollWindowPause())) {
            if (!pendingPause->expired &&
                pendingPause->wait.expired(std::chrono::steady_clock::now())) {
                pendingPause->expired = true;
                logger.warn("player.execution.wait_timeout",
                            "Still waiting for audio job=" + std::to_string(pendingPause->job));
            }
            host->waitFor(std::chrono::milliseconds{1});
            return;
        }
        if (host->state() != HostState::paused ||
            session_control::identityOf(host->context()) !=
                session_control::identityOf(pendingPause->origin))
            throw Failure{error("Pause completed for a different run")};
        pauseFinished();
        if (pendingPause->retry && !quitting)
            actions.push_back(PlayerInputAction::Retry);
        pendingPause.reset();
    };
    const auto pause = [&] {
        if (compiledRealtime && host->hasAudio() && !host->tail()) {
            take(host->beginWindowPause(observation));
            if (trackPendingPause()) {
                // Include actions received in the same SDL batch or during acceptance.
                for (const auto action : actions)
                    if (action == PlayerInputAction::Retry)
                        pendingPause->retry = true;
                actions.clear();
                return;
            }
        } else {
            take(host->pause(observation));
        }
        pauseFinished();
    };
    const auto closeRealtimeOwner = [&]([[maybe_unused]] const char* reason) -> core::Result<void> {
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
        if (owner->exitCode() != 0)
            logger.warn("player.realtime.exit_predicate_before_close",
                        "owner failed=" + std::string{owner->failed() ? "1" : "0"} +
                            " hostFailed=" + std::string{host->failedUnrecovered() ? "1" : "0"});
#endif
        readyForCapture = false;
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        rendererCloseStartUs.reset();
        rendererCloseElapsedUs.reset();
        const auto closeStartUs = nowUs();
#endif
        auto closed = owner->close();
        if (!closed || owner->exitCode() != 0) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            const auto closeElapsedUs = nowUs() - closeStartUs;
            const auto& firstClose = owner->testFirstCloseError();
            std::string detail{"owner exit=1; closeAttempts="};
            detail += std::to_string(owner->testCloseAttempts());
            detail += " firstClose=";
            detail += firstClose ? firstClose->code() : "none";
            detail += " ";
            detail += firstClose ? firstClose->message() : "";
            detail += " reason=";
            detail += reason;
            detail += " elapsedUs=" + std::to_string(closeElapsedUs);
            detail += " rendererCloseUs=";
            detail += rendererCloseElapsedUs ? std::to_string(*rendererCloseElapsedUs) : "unknown";
            logger.warn("player.realtime.exit_predicate", detail);
#endif
            if (!closed)
                return core::unexpected(std::move(closed.error()));
            return core::unexpected(error("Realtime owner exited with a Failed run"));
        }
        return {};
    };
    const auto closeForRestart = [&](const char* reason) {
        take(closeRealtimeOwner(reason));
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
            start(keepPaused);
            if (!prime(keepPaused)) {
                // Retire provisional audio and workers before waiting for a restored drawable.
                closeForRestart("prime");
                continue;
            }
            readyForCapture = !startupInterrupted();
            return;
        }
    };
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
    const auto logLoadedSource = [&](const char* phase) {
        const auto& context = host->context();
        static constexpr char hexDigits[] = "0123456789abcdef";
        std::string identityHex;
        identityHex.reserve(context.contentIdentity.sha256.size() * 2);
        for (const auto byte : context.contentIdentity.sha256) {
            identityHex.push_back(hexDigits[byte >> 4U]);
            identityHex.push_back(hexDigits[byte & 0x0FU]);
        }
        const auto state = host->state();
        const char* stateText = "other";
        if (state == HostState::paused)
            stateText = "paused";
        else if (state == HostState::running)
            stateText = "running";
        logger.info("player.execution.source",
                    std::string{"phase="} + phase + " contentIdentity=" + identityHex +
                        " logicalReads=" + std::to_string(playerTestHookSourceReadCount()) +
                        " runEpoch=" + std::to_string(context.runEpoch) + " state=" + stateText);
    };
#endif
    load(false);
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
    if (!startupInterrupted() && host != nullptr)
        logLoadedSource("startup");
#endif
    bool terminalExecuted{};
    bool naturallyFinished{};
    bool silentTailReached{};
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
    const auto testEscapeFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES");
    const auto testNaturalQuit = testHookPath("CUEXIS_PLAYER_TEST_NATURAL_QUIT_FILE");
    const auto testStopHoldMs = testHookFrame("CUEXIS_PLAYER_TEST_STOP_HOLD_MS").value_or(0);
    const auto testStopFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_S_AFTER_FRAMES");
    const auto testRetryFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_R_AFTER_FRAMES");
    const auto testReloadFrame = testHookFrame("CUEXIS_PLAYER_TEST_PRESS_F5_AFTER_FRAMES");
    const auto testReadyPath = testHookPath("CUEXIS_PLAYER_TEST_F506_READY_FILE");
    const auto testReadyStart = nowUs();
    const auto testReadyDeadline = testReadyStart + 15'000'000;
    const SDL_WindowID testWindowId =
        SDL_GetWindowID(static_cast<SDL_Window*>(window.lease().nativeHandle()));
    const auto pushTestKey = [testWindowId](SDL_Scancode scanCode, bool pressed = true) {
        SDL_Event event{};
        event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = testWindowId;
        event.key.scancode = scanCode;
        event.key.key = SDL_GetKeyFromScancode(scanCode, SDL_KMOD_NONE, false);
        event.key.down = pressed;
        if (!SDL_PushEvent(&event))
            throw Failure{error("SDL rejected the test key event")};
    };
    std::uint64_t realtimeFrameCount = 0;
    bool testReadyObserved = !testReadyPath.has_value();
    std::uint64_t testGateBaseFrame = 0;
    bool testEscapeSent = false, testStopSent = false, testRetrySent = false;
    bool testReloadSent = false;
#if !defined(NDEBUG)
    enum class FrozenResumeTestStep {
        waitForPause,
        waitForRestore,
        waitForPresent,
        sendResume,
        waitForResume,
        waitForMappedPair,
        minimizeForRetry,
        waitForRetryPause,
        waitForRetryDeferral,
        waitForRetryFrame,
        waitForRetryResume
    };
    auto frozenResumeTestStep = FrozenResumeTestStep::waitForPause;
    HostContext testPausedContext;
    HostContext testRetryContext;
    bool testRetryDeferred = false;
    std::optional<ClockTicks> testPausedTicks;
    std::optional<GameplayExecutionLag> testPausedLag;
    std::uint64_t testPausedInputSequence = 0;
    const auto testFrozenDeadline = nowUs() + 15'000'000;
    if (testFrozenResume && !startupInterrupted())
        take(window.setMinimized(true));
    const auto pushSpacePair = [&] {
        pushTestKey(SDL_SCANCODE_SPACE);
        pushTestKey(SDL_SCANCODE_SPACE, false);
    };
#endif
#endif
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
    bool testWaitInjected = false;
    if (gate && !startupInterrupted()) {
        if (!compiledRealtime || !host->hasAudio())
            throw Failure{error("AudioWorker test requires compiled realtime audio")};
        // R and Space must both be admitted against the still drawable old run.
        if (testRetryQuit) {
            pushTestKey(SDL_SCANCODE_R);
            pushTestKey(SDL_SCANCODE_R, false);
        } else {
            gate->armed = true;
        }
        pushSpacePair();
    }
#endif
    const auto pumpWindow = [&] {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (gate && pendingPause && !testWaitInjected && gate->enteredUs.load() != 0 &&
            nowUs() - gate->enteredUs.load() > 500'000) {
            if (gate->job != pendingPause->job || host->windowPauseJob() != pendingPause->job ||
                host->context() != pendingPause->origin || host->failedUnrecovered())
                throw Failure{error("Pending audio fence changed before input")};
            logger.info("player.execution.wait_input",
                        "Audio fence job=" + std::to_string(pendingPause->job) +
                            " elapsedUs=" + std::to_string(nowUs() - gate->enteredUs.load()) +
                            " epoch=" + std::to_string(host->context().runEpoch));
            for (int press = 0; press < 2; ++press) {
                pushTestKey(SDL_SCANCODE_R);
                pushTestKey(SDL_SCANCODE_R, false);
            }
            if (*testWaitAction == 2 || testRetryQuit)
                pushTestKey(SDL_SCANCODE_ESCAPE);
            testWaitInjected = true;
        }
#endif
        take(pumpMain());
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (gate && testWaitInjected && pendingPause && pendingPause->retry &&
            (*testWaitAction == 1 || quitting))
            gate->inputSeen = true;
#endif
    };
    while (!quitting && !faulted && !overflow) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (testFrozenResume) {
            if (nowUs() >= testFrozenDeadline)
                throw Failure{error("D-14 timed out waiting for a real window transition")};
            const auto target = take(readFrameTarget());
            if (frozenResumeTestStep == FrozenResumeTestStep::waitForPause &&
                !drawableAvailable(target) && host->state() == HostState::paused) {
                testPausedContext = host->context();
                testPausedInputSequence = inputSequence;
                testPausedTicks = take(host->inputTicks(take(observation(testPausedContext))));
                testPausedLag = take(host->lag(take(observation(testPausedContext))));
                take(window.setMinimized(false));
                frozenResumeTestStep = FrozenResumeTestStep::waitForRestore;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::sendResume) {
                pushSpacePair();
                frozenResumeTestStep = FrozenResumeTestStep::waitForResume;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::waitForResume &&
                       host->state() == HostState::running) {
                if (host->context().sessionScope != testPausedContext.sessionScope ||
                    host->context().runEpoch != testPausedContext.runEpoch ||
                    host->context().clockSegment != testPausedContext.clockSegment + 1 ||
                    inputSequence != testPausedInputSequence || testRejectedSpace != 1)
                    throw Failure{error("D-14 explicit Space did not resume the same run once")};
                logger.info("player.execution.visual_resume_confirmed",
                            "Same run resumed after the second Space with no gameplay input");
                pushTestKey(SDL_SCANCODE_D);
                pushTestKey(SDL_SCANCODE_D, false);
                frozenResumeTestStep = FrozenResumeTestStep::waitForMappedPair;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::minimizeForRetry) {
                if (inputSequence != testPausedInputSequence + 2 || testMappedTransitions != 2)
                    throw Failure{error("D-14 expected one captured Press and one Release")};
                logger.info("player.execution.visual_resume_capture",
                            "Captured one Press and one Release on lane.one after Resume");
                take(window.setMinimized(true));
                frozenResumeTestStep = FrozenResumeTestStep::waitForRetryPause;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::waitForRetryPause &&
                       !drawableAvailable(target) && host->state() == HostState::paused) {
                testRetryContext = host->context();
                pushTestKey(SDL_SCANCODE_R);
                frozenResumeTestStep = FrozenResumeTestStep::waitForRetryDeferral;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::waitForRetryDeferral &&
                       testRetryDeferred) {
                if (drawableAvailable(target) || host->context() != testRetryContext ||
                    host->state() != HostState::paused)
                    throw Failure{error("D-14 Retry changed the run while minimized")};
                logger.info("player.execution.visual_retry_deferred",
                            "Retry held on the paused run until drawable restore");
                take(window.setMinimized(false));
                frozenResumeTestStep = FrozenResumeTestStep::waitForRetryFrame;
            } else if (frozenResumeTestStep == FrozenResumeTestStep::waitForRetryFrame &&
                       readyForCapture && host->context().runEpoch != testRetryContext.runEpoch) {
                if (host->state() != HostState::paused)
                    throw Failure{error("D-14 Retry resumed without explicit input")};
                if (inputSequence != 0)
                    throw Failure{error("D-14 Retry admitted early input")};
                if (host->context().sessionScope != testRetryContext.sessionScope ||
                    host->context().runEpoch != testRetryContext.runEpoch + 1)
                    throw Failure{error("D-14 deferred Retry did not prime exactly one new run")};
                // A restore can emit a follow-up resize after the first successful swap.
                // The ordinary paused frame loop must confirm the latest physical target.
                if (drawableAvailable(target) && !host->frozenRedrawPending(target)) {
                    testRetryContext = host->context();
                    pushSpacePair();
                    frozenResumeTestStep = FrozenResumeTestStep::waitForRetryResume;
                }
            } else if (frozenResumeTestStep == FrozenResumeTestStep::waitForRetryResume &&
                       host->state() == HostState::running) {
                if (host->context().sessionScope != testRetryContext.sessionScope ||
                    host->context().runEpoch != testRetryContext.runEpoch ||
                    host->context().clockSegment != testRetryContext.clockSegment + 1 ||
                    inputSequence != 0)
                    throw Failure{error("Retry did not resume only on fresh Space")};
                logger.info("player.execution.visual_retry_resumed",
                            "Fresh Space resumed the restored run");
                pushTestKey(SDL_SCANCODE_ESCAPE);
            }
        }
#endif
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
        ++realtimeFrameCount;
        // The silent swap fixture is already primed. Pump the window, but do not advance its
        // clock or admit gameplay capture while the external script verifies the replacement.
        if (testReadyPath && !testReadyObserved) {
            if (host->hasAudio())
                throw Failure{error("The source swap test requires a silent clock")};
            std::error_code readyError;
            if (std::filesystem::is_regular_file(*testReadyPath, readyError)) {
                anchorUs += nowUs() - testReadyStart;
                readyForCapture = true;
                testReadyObserved = true;
                testGateBaseFrame = realtimeFrameCount;
                logger.info(
                    "player.execution.test_gate",
                    "F506 readiness marker observed; frame=" + std::to_string(realtimeFrameCount) +
                        " retryAfter=" + std::to_string(testRetryFrame.value_or(0)) +
                        " reloadAfter=" + std::to_string(testReloadFrame.value_or(0)) +
                        " escapeAfter=" + std::to_string(testEscapeFrame.value_or(0)));
            } else if (nowUs() >= testReadyDeadline) {
                throw Failure{error("F506 readiness marker was not observed before timeout")};
            } else {
                readyForCapture = false;
                take(pumpMain());
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
                continue;
            }
        }
        if (testReadyObserved) {
            const auto testFrameDue = [&](std::uint32_t frame) {
                return realtimeFrameCount >= testGateBaseFrame + frame;
            };
            std::error_code quitError;
            const bool quitAfterEnd = naturallyFinished && testNaturalQuit && !testEscapeSent &&
                                      std::filesystem::is_regular_file(*testNaturalQuit, quitError);
            if (!testEscapeSent &&
                (quitAfterEnd || (testEscapeFrame && testFrameDue(*testEscapeFrame)))) {
                pushTestKey(SDL_SCANCODE_ESCAPE);
                testEscapeSent = true;
            }
            if (testStopFrame && !testStopSent && testFrameDue(*testStopFrame)) {
                pushTestKey(SDL_SCANCODE_S);
                testStopSent = true;
            }
            if (testRetryFrame && !testRetrySent && testFrameDue(*testRetryFrame)) {
                pushTestKey(SDL_SCANCODE_R);
                testRetrySent = true;
            }
            if (testReloadFrame && !testReloadSent && testFrameDue(*testReloadFrame)) {
                pushTestKey(SDL_SCANCODE_F5);
                testReloadSent = true;
            }
        }
#endif
        pumpWindow();
        if (faulted || overflow || quitting)
            break;
        if (pendingPause) {
            pollPendingPause();
            continue;
        }
        if (naturallyFinished) {
            // Only a new run or replacement may leave the completed scene. Quit is handled
            // by the event pump above, even while no new frames are being requested.
            focusPauseRequested = false;
            if (actions.empty()) {
                host->waitFor(std::chrono::milliseconds{1});
                continue;
            }
            if (actions.front() == PlayerInputAction::PlayPause)
                actions.front() = PlayerInputAction::Retry;
            if (actions.front() != PlayerInputAction::Retry &&
                actions.front() != PlayerInputAction::Reload) {
                actions.pop_front();
                continue;
            }
        }
        if (stopped) {
            // Stop is a run terminal, not a process terminal: keep pumping the window and input
            // loop until an explicit Quit, without advancing or settling the run again.
            if (testStopHoldMs != 0)
                std::this_thread::sleep_for(std::chrono::milliseconds{testStopHoldMs});
            continue;
        }
        const auto drawable = take(readFrameTarget());
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (testFrozenResume && frozenResumeTestStep == FrozenResumeTestStep::waitForRestore &&
            drawableAvailable(drawable)) {
            // The window must already be drawable and no restored frame can have run yet.
            pushSpacePair();
            frozenResumeTestStep = FrozenResumeTestStep::waitForPresent;
            take(pumpMain());
        }
#endif
        if (!naturallyFinished && !drawableAvailable(drawable) &&
            (host->state() == HostState::running || host->state() == HostState::paused)) {
            host->requireFrozenRedraw();
            if (host->state() == HostState::running) {
                pause();
                if (pendingPause)
                    continue;
            }
        }
        // A completed run accepts only Retry/Reload here. Neither needs the retired clock.
        const auto clock = naturallyFinished ? ClockObservation{}
                           : host->tail()    ? host->tail()->eof
                                             : take(observation(host->context()));
        if (!naturallyFinished && clock.playback == ClockPlaybackState::EndOfStream &&
            !host->tail() && !host->naturalSettled() && host->state() == HostState::running) {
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
            // Retry retires the previous run's presentation. Keep the command in the existing
            // queue until the new run can present its own first frame.
            if (compiledRealtime && actions.front() == PlayerInputAction::Retry &&
                !drawableAvailable(drawable)) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                if (testFrozenResume &&
                    frozenResumeTestStep == FrozenResumeTestStep::waitForRetryDeferral)
                    testRetryDeferred = true;
#endif
                host->waitFor(std::chrono::milliseconds{1});
                continue;
            }
            const auto action = actions.front();
            actions.pop_front();
            if (action == PlayerInputAction::PlayPause) {
                if (spaceBlocked(drawable))
                    continue;
                if (host->state() == HostState::running) {
                    pause();
                } else if (host->state() == HostState::paused) {
                    auto resumed = host->resume([&](const HostContext& context) {
                        // Begin the active monotonic clock only after the host admits Resume.
                        // Losing the drawable again before admission leaves the cut unchanged.
                        if (pausedPositionUs) {
                            anchorPositionUs = *pausedPositionUs;
                            anchorUs = nowUs();
                            pausedPositionUs.reset();
                        }
                        return observation(context);
                    });
                    if (!resumed && resumed.error().code() == "host.rpa.frozen_redraw_pending")
                        continue;
                    take(std::move(resumed));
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
            } else if (action == PlayerInputAction::Retry && compiledRealtime) {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                readyForCapture = false;
                const auto previousRunEpoch = host->context().runEpoch;
                take(owner->retry());
                naturallyFinished = false;
                silentTailReached = false;
                terminalExecuted = false;
                captureClock.emplace(take(RealtimeClock::create(scheduling, mapping, "steady.us",
                                                                host->context().clockSegment)));
                captureSegment = host->context().clockSegment;
                anchorUs = nowUs();
                anchorPositionUs = app.profile.outputCorrectionUs;
                pausedPositionUs.reset();
                logicalSegment = 0;
                inputSequence = noAudioSequence = 0;
                seekHistory.reset();
                seekHistoryHorizon = 0;
                previousPresentationTick.reset();
                scoreCursor.reset();
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                pd5Trace.resumed();
#endif
                // A second drawable loss can occur after Retry has already changed runEpoch.
                // Never reload the source or issue a second Retry to recover this new run.
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                testInterruptRetry = testRetryQuit || (testFrozenResume && testRetryDeferred &&
                                                       frozenResumeTestStep ==
                                                           FrozenResumeTestStep::waitForRetryFrame);
                if (testRetryQuit) {
                    if (actions.empty() || actions.front() != PlayerInputAction::PlayPause)
                        throw Failure{error("Expected Space queued in the Retry batch")};
                    gate->armed = true;
                }
#endif
                bool primed = prime(false);
                if (!primed && !startupInterrupted()) {
                    // A Space queued alongside Retry was admitted against the old run. Only
                    // a fresh Space after this run's frozen present may resume it.
                    std::erase(actions, PlayerInputAction::PlayPause);
                    host->requireFrozenRedraw();
                    const auto publishedTick = take(host->pauseForInitialPresentation(observation));
                    if (trackPendingPause()) {
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                        if (testRetryQuit) {
                            if (!actions.empty() ||
                                host->context().runEpoch != previousRunEpoch + 1)
                                throw Failure{error("Retry inherited input from the old run")};
                            logger.info("player.execution.visual_retry_wait",
                                        "Discarded old Space before waiting job=" +
                                            std::to_string(pendingPause->job));
                        }
#endif
                        while (pendingPause && !startupInterrupted()) {
                            pumpWindow();
                            if (!startupInterrupted())
                                pollPendingPause();
                        }
                    } else {
                        pauseFinished();
                    }
                    // Close drains the original job on Quit, even with an unbounded device wait.
                    if (startupInterrupted())
                        break;
                    const auto frozenContext = host->context();
                    // Validate the paused device observation separately. Its clock may have
                    // advanced since the software publication, which remains the baseline for
                    // Resume.
                    static_cast<void>(take(host->inputTicks(take(observation(frozenContext)))));
                    const auto deadline = [&] { return nowUs() + 5000000; };
                    auto until = deadline();
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                    if (testInterruptRetry) {
                        testInterruptRetry = false;
                        take(pumpMain());
                        take(window.setMinimized(false));
                    }
#endif
                    while (!startupInterrupted() && !primed) {
                        take(pumpMain());
                        if (startupInterrupted())
                            break;
                        if (!drawableAvailable(take(readFrameTarget()))) {
                            until = deadline();
                            host->waitFor(std::chrono::milliseconds{1});
                            continue;
                        }
                        if (nowUs() >= until)
                            throw Failure{error("Retry first frame did not present")};
                        primed = take(host->establishInitialPresentation(
                            publishedTick,
                            {static_cast<double>(publishedTick) / 1000.0, 0.0,
                             frozenContext.clockSegment},
                            [&]() -> core::Result<bool> {
                                host->waitFor(std::chrono::milliseconds{1});
                                return false;
                            }));
                    }
                    if (primed && !startupInterrupted()) {
                        if (host->context() != frozenContext || host->state() != HostState::paused)
                            throw Failure{error("Retry recovery lost the paused run")};
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                        // Test the target of this very swap, before a later redraw or resize.
                        if (testFrozenResume && host->frozenRedrawPending(testPresentTarget))
                            throw Failure{error("Retry first present did not confirm the freeze")};
#endif
                        previousPresentationTick = publishedTick;
                        previousPresentationSegment = frozenContext.clockSegment;
                        logger.info("player.execution.visual_retry_restored",
                                    "Retried run presented its first frame while paused");
                    }
                }
                readyForCapture = primed && !startupInterrupted();
                if (readyForCapture)
                    logger.info("player.execution.retry",
                                "Prepared run restarted at zero; runEpoch=" +
                                    std::to_string(previousRunEpoch) + "->" +
                                    std::to_string(host->context().runEpoch));
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                if (readyForCapture)
                    logLoadedSource("retry");
#endif
#endif
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                if (gate && readyForCapture)
                    pushTestKey(SDL_SCANCODE_ESCAPE);
#endif
            } else if (action == PlayerInputAction::Reload) {
                naturallyFinished = false;
                silentTailReached = false;
                terminalExecuted = false;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                pd5Trace.resumed();
#endif
                closeForRestart("reload");
                // F5 is always a replacement-at-zero Paused load, including while A is playing.
                // Retry remains a separate path that reuses A and advances runEpoch.
                load(true);
                if (startupInterrupted())
                    continue;
                logger.info("player.execution.reload",
                            std::string{"RestartAtZero completed; state="} +
                                (host->state() == HostState::paused ? "paused" : "running"));
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
                logLoadedSource("reload");
#endif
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
                if (host->state() == HostState::running) {
                    take(host->pause(observation));
                    pauseFinished();
                }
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
        if (!drawableAvailable(drawable)) {
            host->waitFor(std::chrono::milliseconds{1});
            continue;
        }
        auto ticks = take(host->inputTicks(clock));
        // Keep presenting after an early seal, but never advance a closed judgement again.
        // inputTicks above validates a body EOF; a tail already owns its validated EOF.
        const bool advancing = host->state() == HostState::running && !terminalExecuted;
        bool legacyTailExecuted = false;
        if (advancing && !host->naturalSettled()) {
            auto result = host->advance(clock);
            if (!result && result.error().code() == "host.rpa.control_pending" &&
                host->state() == HostState::running)
                continue;
            auto decision = take(std::move(result));
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
            if (testFrozenResume &&
                frozenResumeTestStep == FrozenResumeTestStep::waitForMappedPair &&
                testMappedTransitions == 2 &&
                decision.disposition == GameplayAdvanceDisposition::Executed)
                frozenResumeTestStep = FrozenResumeTestStep::minimizeForRetry;
#endif
            if (decision.disposition == GameplayAdvanceDisposition::Failed ||
                decision.disposition == GameplayAdvanceDisposition::ClockInvalidNotExecuted)
                throw Failure{decision.error.value_or(error("Execution advance failed"))};
            legacyTailExecuted = !compiledRealtime && owner->tailExecuted(decision);
        }
        const bool settledEof = advancing && host->naturalSettled() &&
                                clock.playback == ClockPlaybackState::EndOfStream;
        if (settledEof || legacyTailExecuted) {
            if (settledEof)
                take(owner->finishNatural());
            logger.info("player.execution.tail.complete",
                        settledEof ? "Audio EOF and gameplay settlement confirmed"
                                   : "Declared terminal horizon actually executed");
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
            // The trace still requires its explicit Close after EOF. Frames while waiting
            // are frozen redraws and do not certify a longer steady execution trajectory.
            if (pd5Trace.active()) {
                terminalExecuted = true;
                pd5Trace.terminalExecuted();
            }
#endif
            if (!terminalExecuted) {
                if (settledEof) {
                    naturallyFinished = true;
                    readyForCapture = false;
                    continue;
                }
                break;
            }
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
        // trySample committed this frame. Latch a finite silent end independently of the
        // sealed judgement. Never manufacture either fact from an empty delivery queue.
        if (advancing && host->silentEndReached(ticks.presentationTick))
            silentTailReached = true;
        const bool finalSilentFrame = advancing && silentTailReached && host->naturalSettled();
        const auto finishSilent = [&] {
            readyForCapture = false;
            take(owner->finishNatural());
            naturallyFinished = true;
            logger.info("player.lifecycle.natural_end",
                        "Silent presentation and gameplay settlement confirmed");
        };
        if (!delivered) {
            if (finalSilentFrame) {
                finishSilent();
                continue;
            }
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
        if (!compiledRealtime && frame.source && frame.source->hasFold &&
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
        auto presentation = host->present(frame);
        if (finalSilentFrame)
            finishSilent();
        auto presented = take(std::move(presentation));
        if (presented.status == PresentStatus::dropped) {
            // A stale deadline or a changed target is not a renderer fault: drop this attempt and
            // request a new frame for the current target.
            continue;
        }
        if (presented.status != PresentStatus::succeeded)
            throw Failure{error("Present was not confirmed")};
#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG)
        if (testFrozenResume && frozenResumeTestStep == FrozenResumeTestStep::waitForPresent) {
            if (testRejectedSpace != 1 || host->state() != HostState::paused ||
                host->context() != testPausedContext || presented.context != testPausedContext ||
                frame.retainedSerial == 0 || inputSequence != testPausedInputSequence ||
                host->frozenRedrawPending(take(readFrameTarget())))
                throw Failure{error("D-14 early Space was not rejected before a same-run present")};
            const auto frozenClock = take(observation(testPausedContext));
            const auto frozenTicks = take(host->inputTicks(frozenClock));
            const auto frozenLag = take(host->lag(take(observation(testPausedContext))));
            if (frozenTicks.observationTick != testPausedTicks->observationTick ||
                frozenTicks.presentationTick != testPausedTicks->presentationTick ||
                frozenLag.clockHorizon != testPausedLag->clockHorizon ||
                frozenLag.frontierLag != testPausedLag->frontierLag ||
                frozenLag.foldedWorkTick != testPausedLag->foldedWorkTick ||
                frozenLag.sealedFactCursor != testPausedLag->sealedFactCursor ||
                frozenLag.foldedFactCursor != testPausedLag->foldedFactCursor)
                throw Failure{error("D-14 position or judgement advanced before frozen present")};
            logger.info("player.execution.visual_frozen_present",
                        "Same-run frozen redraw presented with unchanged position and judgement");
            frozenResumeTestStep = FrozenResumeTestStep::sendResume;
        }
#endif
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
        auto closed = closeRealtimeOwner("exit");
        if (!closed)
            return core::unexpected(std::move(closed.error()));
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
