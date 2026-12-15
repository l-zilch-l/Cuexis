#include "player_assembly.hpp"

#include "../../execution_host/audio_worker.hpp"

#include <cuexis/audio/audio_config.hpp>
#include <cuexis/audio_sdl/wav_decoder.hpp>
#include <cuexis/player_support/audio_device_profile.hpp>
#include <cuexis/render_opengl/experimental/frame_layout.hpp>
#include <cuexis/version.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace cuexis::player {
namespace {

[[nodiscard]] auto
prepareFrameLayoutOwned(void* object, const playback::PresentationCandidateInput& input,
                        std::span<const playback::experimental::FrameFraming> framings)
    -> core::Result<presentation_renderer::PreparedPresentation> {
    return render_opengl::experimental::prepareLaidOutOwned(
        *static_cast<render_opengl::OpenGlBackend*>(object), input, framings);
}

[[nodiscard]] auto submitFrameLayout(void* object,
                                     const playback::experimental::LaidOutFrame& frame,
                                     const playback::experimental::FrameTarget& currentTarget,
                                     const render::RenderScene* debugScene)
    -> core::Result<presentation_renderer::DrawSummary> {
    return render_opengl::experimental::submitLaidOut(
        *static_cast<render_opengl::OpenGlBackend*>(object), frame, currentTarget, debugScene);
}

// Maps a named window key to one application action. Only key presses act; releases are ignored,
// so holding a key does not repeat the action.
[[nodiscard]] auto inputActionFor(platform_sdl::WindowKey key) -> std::optional<PlayerInputAction> {
    switch (key) {
    case platform_sdl::WindowKey::Space:
        return PlayerInputAction::PlayPause;
    case platform_sdl::WindowKey::Left:
        return PlayerInputAction::SeekBackward;
    case platform_sdl::WindowKey::Right:
        return PlayerInputAction::SeekForward;
    case platform_sdl::WindowKey::R:
        return PlayerInputAction::Retry;
    case platform_sdl::WindowKey::S:
        return PlayerInputAction::Stop;
    case platform_sdl::WindowKey::B:
        return PlayerInputAction::Rebuild;
    case platform_sdl::WindowKey::Escape:
        return PlayerInputAction::Quit;
    case platform_sdl::WindowKey::F5:
        return PlayerInputAction::Reload;
    case platform_sdl::WindowKey::Unknown:
        return std::nullopt;
    }
    return std::nullopt;
}

class SdlPlayerSurface final : public PlayerSurface {
  public:
    explicit SdlPlayerSurface(platform_sdl::SdlWindow& window,
                              std::vector<std::uint32_t> gameplayKeys)
        : window_(window), gameplayKeys_(std::move(gameplayKeys)) {}

    [[nodiscard]] auto pollInput() -> core::Result<PlayerInput> override {
        const auto events = window_.pollEvents();
        PlayerInput input;
        input.quitRequested = events.quitRequested;
        input.focusLost = events.focusLost;
        input.actions.reserve(events.keys.size());
        input.keys.reserve(events.keys.size());
        for (const auto& key : events.keys) {
            // The reserved control keys never reach the gameplay transition stream: their presses
            // and releases are filtered by physical scancode, even when a held modifier made the
            // named key Unknown. The named action below still routes the control request.
            if (platform_sdl::reservedControlKeyScanCode(key.scanCode)) {
                // A reserved key configured as a gameplay scan code is a binding conflict the
                // judgement admission rejects before any run; the surface keeps the historical
                // defensive behaviour and sends neither a named command nor a gameplay transition.
                if (key.pressed && std::find(gameplayKeys_.begin(), gameplayKeys_.end(),
                                             key.scanCode) == gameplayKeys_.end()) {
                    if (auto action = inputActionFor(key.key); action.has_value()) {
                        input.actions.push_back(*action);
                    }
                }
                continue;
            }
            input.keys.push_back({key.scanCode, key.pressed, key.timestampNs});
            if (!key.pressed || std::find(gameplayKeys_.begin(), gameplayKeys_.end(),
                                          key.scanCode) != gameplayKeys_.end()) {
                continue;
            }
            if (auto action = inputActionFor(key.key); action.has_value()) {
                input.actions.push_back(*action);
            }
        }
        return input;
    }

    [[nodiscard]] auto drawableSize() -> core::Result<PlayerDrawableSize> override {
        auto minimized = window_.minimized();
        if (!minimized) {
            return core::unexpected(std::move(minimized.error()));
        }
        if (*minimized) {
            return PlayerDrawableSize{};
        }
        auto size = window_.drawableSize();
        if (!size) {
            return core::unexpected(std::move(size.error()));
        }
        return PlayerDrawableSize{.width = size->width, .height = size->height};
    }

  private:
    platform_sdl::SdlWindow& window_;
    std::vector<std::uint32_t> gameplayKeys_;
};

class SdlPlayerAudioSeat final : public PlayerAudioSeat {
  public:
    SdlPlayerAudioSeat(audio_sdl::SdlAudioSubsystem subsystem,
                       audio_sdl::SdlAudioTransport transport)
        : subsystem_(std::move(subsystem)), transport_(std::move(transport)) {}

    [[nodiscard]] auto transport() -> audio::IAudioTransport& override {
        return transport_;
    }

    [[nodiscard]] auto recheckBoundDevice() -> core::Result<void> override {
        return transport_.recheckBoundDevice();
    }

    [[nodiscard]] auto isolateCallbacks() -> core::Result<bool> {
        return transport_.isolateCallbacks();
    }

    [[nodiscard]] auto cancelReplacement() noexcept -> core::Result<void> override {
        transport_.cancelReplacement();
        return {};
    }

    [[nodiscard]] auto prepareReplacement(audio::AudioClipHandle handle, double positionMs)
        -> core::Result<void> override {
        return transport_.prepareReplacement(handle, positionMs);
    }

    [[nodiscard]] auto activateReplacement() -> core::Result<void> override {
        return transport_.activateReplacement();
    }

    [[nodiscard]] auto applyGain(float gain) -> core::Result<void> override {
        return transport_.applyGain(gain);
    }

    [[nodiscard]] auto unload() -> core::Result<void> override {
        return transport_.unload();
    }

  private:
    // Declared first so the transport is destroyed before the subsystem it was created from.
    audio_sdl::SdlAudioSubsystem subsystem_;
    audio_sdl::SdlAudioTransport transport_;
};

[[nodiscard]] auto openSeatForProfile(const player_support::AudioDeviceProfile& profile,
                                      audio::AudioClipStore& store, audio::AudioClipHandle handle,
                                      double gain, double startPositionMs, PlayerLogger& logger)
    -> core::Result<std::unique_ptr<PlayerAudioSeat>> {
    auto config = audio::validateAudioConfig({});
    if (!config) {
        return core::unexpected(std::move(config.error()));
    }
    auto createdSubsystem = audio_sdl::SdlAudioSubsystem::create();
    if (!createdSubsystem) {
        return core::unexpected(std::move(createdSubsystem.error()));
    }
    auto subsystem = std::move(*createdSubsystem);
    core::Result<audio_sdl::SdlAudioTransport> createdTransport =
        core::unexpected(core::Error{"player.audio.unopened", "Audio transport was not created"});
    if (profile.selector == player_support::AudioSelectorKind::SystemDefault) {
        createdTransport = audio_sdl::SdlAudioTransport::create(subsystem, store, *config);
    } else {
        auto devices = subsystem.enumeratePlaybackDevices();
        if (!devices) {
            return core::unexpected(std::move(devices.error()));
        }
        std::vector<player_support::AudioOutputDevice> listed;
        listed.reserve(devices->size());
        for (const auto& device : *devices) {
            listed.push_back(player_support::AudioOutputDevice{.driver = device.driver,
                                                               .deviceName = device.deviceName});
        }
        auto matched = player_support::matchAudioDevice(profile, listed);
        if (!matched) {
            return core::unexpected(std::move(matched.error()));
        }
        const audio_sdl::PlaybackDeviceRecord* selected = nullptr;
        for (const auto& device : *devices) {
            if (device.driver == matched->driver && device.deviceName == matched->deviceName) {
                if (selected != nullptr) {
                    return core::unexpected(
                        core::Error{"player.audio_profile.ambiguous",
                                    "More than one output device matches the profile"});
                }
                selected = &device;
            }
        }
        if (selected == nullptr) {
            return core::unexpected(core::Error{"player.audio_profile.unmatched",
                                                "No output device matches the explicit profile"});
        }
        createdTransport = audio_sdl::SdlAudioTransport::createForDevice(
            subsystem, store, *config,
            audio_sdl::PlaybackDeviceTarget{.instanceId = selected->instanceId,
                                            .driver = selected->driver,
                                            .deviceName = selected->deviceName});
    }
    if (!createdTransport) {
        return core::unexpected(std::move(createdTransport.error()));
    }
    auto transport = std::move(*createdTransport);
    if (auto gained = transport.applyGain(static_cast<float>(gain)); !gained) {
        return core::unexpected(std::move(gained.error()));
    }
    if (auto loaded = transport.load(handle); !loaded) {
        return core::unexpected(std::move(loaded.error()));
    }
    // A newly opened device starts at the source origin, so a transaction that preserved its
    // position positions the fresh stream before it is published. The seat is not playing yet, and
    // this still happens inside the step that is allowed to fail on a physical device.
    if (startPositionMs > 0.0) {
        if (auto sought = transport.seekMs(startPositionMs); !sought) {
            return core::unexpected(std::move(sought.error()));
        }
    }
    const auto settings = transport.effectiveSettings();
    logger.info("player.audio",
                std::string{"Source: "} + std::to_string(settings.sourceSampleRate) + " Hz / " +
                    std::to_string(settings.sourceChannels) +
                    " ch, device: " + std::to_string(settings.deviceSampleRate) + " Hz / " +
                    std::to_string(settings.deviceChannels) +
                    " ch, buffer: " + std::to_string(settings.deviceBufferFrames) +
                    " frames, latency: " + std::to_string(settings.estimatedOutputLatencyMs) +
                    " ms");
    return std::make_unique<SdlPlayerAudioSeat>(std::move(subsystem), std::move(transport));
}

using ClipCopy = std::shared_ptr<audio::AudioClip>;
using OwnedAudioDevice = playback::detail::OwnedAudioDevice;
using WorkerCommand = playback::detail::AudioWorkerCommand;
using WorkerCommandKind = playback::detail::AudioWorkerCommandKind;
using WorkerOptions = playback::detail::AudioWorkerOptions;

[[nodiscard]] auto nextOrdinaryTimeDomain() noexcept -> std::uint64_t {
    static std::atomic<std::uint64_t> next{1};
    const auto value = next.fetch_add(1, std::memory_order_relaxed);
    return value == 0 ? std::uint64_t{1} : value;
}

[[nodiscard]] auto operationExceptionError() noexcept -> core::Error {
    return core::Error::interned(core::intern("player.audio.operation_exception"),
                                 core::intern("Audio worker operation could not be completed"));
}

[[nodiscard]] auto reentrantOperationError() noexcept -> core::Error {
    return core::Error::interned(
        core::intern("player.audio.reentrant"),
        core::intern("An audio operation is already waiting on the owner thread"));
}

[[nodiscard]] auto workerExitedError() noexcept -> core::Error {
    return core::Error::interned(
        core::intern("player.audio.worker_exited"),
        core::intern("Audio worker exited before completing the operation"));
}

[[nodiscard]] auto pumpFailedError() noexcept -> core::Error {
    return core::Error::interned(
        core::intern("player.audio.pump_failed"),
        core::intern("Event pumping failed while waiting for the audio worker"));
}

[[nodiscard]] auto clipConsumedError() noexcept -> core::Error {
    return core::Error::interned(
        core::intern("player.audio.clip_consumed"),
        core::intern("The copied audio clip was already registered with the worker store"));
}

[[nodiscard]] auto copyClipFromStore(audio::AudioClipStore& store, audio::AudioClipHandle handle)
    -> core::Result<ClipCopy> {
    try {
        auto lease = store.lease(handle);
        if (!lease) {
            return core::unexpected(
                std::move(lease.error()).withContext("operation", "lease_audio_clip"));
        }
        auto copied = std::make_shared<audio::AudioClip>(**lease);
        lease->reset();
        return copied;
    } catch (...) {
        return core::unexpected(operationExceptionError());
    }
}

[[nodiscard]] auto takeWorkerClip(ClipCopy& clip, audio::AudioClipStore& store)
    -> core::Result<audio::AudioClipHandle> {
    if (!clip) {
        return core::unexpected(clipConsumedError());
    }
    auto owned = std::move(clip);
    return store.registerClip(std::move(*owned));
}

class ScopedClipRegistration final {
  public:
    ScopedClipRegistration(audio::AudioClipStore& store, PlayerLogger& logger) noexcept
        : store_(&store), logger_(&logger) {}

    ~ScopedClipRegistration() noexcept {
        if (!handle_.has_value()) {
            return;
        }
        try {
            if (auto removed = store_->remove(*handle_); !removed) {
                logger_->warn("player.audio", "A temporary audio clip could not be removed");
            }
        } catch (...) {
            logger_->warn("player.audio", "Temporary audio clip cleanup threw an exception");
        }
    }

    ScopedClipRegistration(const ScopedClipRegistration&) = delete;
    auto operator=(const ScopedClipRegistration&) -> ScopedClipRegistration& = delete;

    void track(audio::AudioClipHandle handle) noexcept {
        handle_ = handle;
    }
    void disarm() noexcept {
        handle_.reset();
    }

  private:
    audio::AudioClipStore* store_;
    PlayerLogger* logger_;
    std::optional<audio::AudioClipHandle> handle_;
};

// Owns the SDL seat created by openSeatForProfile and the worker-store handles that back it.
// Every method and field is used only by the AudioWorker owner thread.
class WorkerOwnedAudioDevice final : public OwnedAudioDevice {
  public:
    WorkerOwnedAudioDevice(std::unique_ptr<SdlPlayerAudioSeat> seat,
                           audio::AudioClipHandle activeClip) noexcept
        : seat_(std::move(seat)), activeClip_(activeClip) {}

    [[nodiscard]] auto transport() noexcept -> audio::IAudioTransport& override {
        return seat_->transport();
    }

    [[nodiscard]] auto isolateCallbacks() -> core::Result<bool> override {
        return seat_->isolateCallbacks();
    }

    [[nodiscard]] auto recheckDevice() -> core::Result<void> override {
        return seat_->recheckBoundDevice();
    }

    [[nodiscard]] auto sdlSeat() noexcept -> SdlPlayerAudioSeat& {
        return *seat_;
    }

    [[nodiscard]] auto activeClip() const noexcept -> audio::AudioClipHandle {
        return activeClip_;
    }

    void setActiveClip(audio::AudioClipHandle handle) noexcept {
        activeClip_ = handle;
    }

    [[nodiscard]] auto stagedClip() const noexcept -> std::optional<audio::AudioClipHandle> {
        return stagedClip_;
    }

    void setStagedClip(audio::AudioClipHandle handle) noexcept {
        stagedClip_ = handle;
    }
    void clearStagedClip() noexcept {
        stagedClip_.reset();
    }

  private:
    std::unique_ptr<SdlPlayerAudioSeat> seat_;
    audio::AudioClipHandle activeClip_{};
    std::optional<audio::AudioClipHandle> stagedClip_;
};

class WorkerAudioState final {
  public:
    WorkerAudioState(std::unique_ptr<playback::detail::AudioWorker> workerArg,
                     audio::AudioClipStore& store, PlayerLogger& loggerArg,
                     std::function<void()> pumpArg)
        : worker(std::move(workerArg)), originalStore(store), logger(loggerArg),
          pumpWhileWaiting(std::move(pumpArg)) {}

    [[nodiscard]] auto openDevice() -> core::Result<void> {
        try {
            WorkerCommand command;
            command.kind = WorkerCommandKind::openDevice;
            return submitCommand(std::move(command));
        } catch (...) {
            return core::unexpected(operationExceptionError());
        }
    }

    void recycleDeviceBestEffort() noexcept {
        if (!worker || operationActive.load(std::memory_order_acquire) || worker->exited()) {
            return;
        }
        try {
            WorkerCommand command;
            command.kind = WorkerCommandKind::recycleDevice;
            auto recycled = submitCommand(std::move(command));
            if (!recycled) {
                logger.warn("player.audio", "Audio worker device recycle did not complete");
            }
        } catch (...) {
            logger.warn("player.audio", "Audio worker device recycle failed");
        }
    }

    [[nodiscard]] auto cancelReplacement() noexcept -> core::Result<void> {
        if (!worker) {
            return core::unexpected(operationExceptionError());
        }
        if (operationActive.load(std::memory_order_acquire)) {
            return core::unexpected(reentrantOperationError());
        }
        if (worker->exited()) {
            return core::unexpected(workerExitedError());
        }
        try {
            return submitOperation([](OwnedAudioDevice& base,
                                      audio::AudioClipStore& workerStore) -> core::Result<void> {
                auto& device = static_cast<WorkerOwnedAudioDevice&>(base);
                if (auto cancelled = device.sdlSeat().cancelReplacement(); !cancelled) {
                    return core::unexpected(std::move(cancelled.error()));
                }
                if (const auto staged = device.stagedClip(); staged.has_value()) {
                    if (auto removed = workerStore.remove(*staged); !removed) {
                        return core::unexpected(std::move(removed.error()));
                    }
                    device.clearStagedClip();
                }
                return {};
            });
        } catch (...) {
            return core::unexpected(operationExceptionError());
        }
    }

    [[nodiscard]] auto load(audio::AudioClipHandle handle) -> core::Result<void> {
        auto clip = copyClipFromStore(originalStore, handle);
        if (!clip) {
            return core::unexpected(std::move(clip.error()));
        }
        return submitOperation(
            [clip = std::move(*clip),
             logger = &logger](OwnedAudioDevice& base,
                               audio::AudioClipStore& workerStore) mutable -> core::Result<void> {
                auto& device = static_cast<WorkerOwnedAudioDevice&>(base);
                if (device.activeClip().valid()) {
                    return core::unexpected(core::Error{"audio.transport.not_empty",
                                                        "Transport must be Empty before load"});
                }
                auto registered = takeWorkerClip(clip, workerStore);
                if (!registered) {
                    return core::unexpected(std::move(registered.error()));
                }
                ScopedClipRegistration cleanup{workerStore, *logger};
                cleanup.track(*registered);
                auto loaded = device.transport().load(*registered);
                if (!loaded) {
                    return core::unexpected(std::move(loaded.error()));
                }
                device.setActiveClip(*registered);
                cleanup.disarm();
                return {};
            });
    }

    [[nodiscard]] auto prepareReplacement(audio::AudioClipHandle handle, double positionMs)
        -> core::Result<void> {
        auto clip = copyClipFromStore(originalStore, handle);
        if (!clip) {
            return core::unexpected(std::move(clip.error()));
        }
        return submitOperation(
            [clip = std::move(*clip), positionMs,
             logger = &logger](OwnedAudioDevice& base,
                               audio::AudioClipStore& workerStore) mutable -> core::Result<void> {
                auto& device = static_cast<WorkerOwnedAudioDevice&>(base);
                if (auto cancelled = device.sdlSeat().cancelReplacement(); !cancelled) {
                    return core::unexpected(std::move(cancelled.error()));
                }
                if (const auto staged = device.stagedClip(); staged.has_value()) {
                    if (auto removed = workerStore.remove(*staged); !removed) {
                        return core::unexpected(std::move(removed.error()));
                    }
                    device.clearStagedClip();
                }
                auto registered = takeWorkerClip(clip, workerStore);
                if (!registered) {
                    return core::unexpected(std::move(registered.error()));
                }
                ScopedClipRegistration cleanup{workerStore, *logger};
                cleanup.track(*registered);
                auto prepared = device.sdlSeat().prepareReplacement(*registered, positionMs);
                if (!prepared) {
                    return core::unexpected(std::move(prepared.error()));
                }
                device.setStagedClip(*registered);
                cleanup.disarm();
                return {};
            });
    }

    [[nodiscard]] auto activateReplacement() -> core::Result<void> {
        return submitOperation([logger = &logger](
                                   OwnedAudioDevice& base,
                                   audio::AudioClipStore& workerStore) -> core::Result<void> {
            auto& device = static_cast<WorkerOwnedAudioDevice&>(base);
            if (!device.stagedClip().has_value()) {
                return core::unexpected(core::Error{"audio.transport.replacement_missing",
                                                    "No replacement clip has been prepared"});
            }
            const auto staged = *device.stagedClip();
            device.clearStagedClip();
            core::Result<void> activated = core::unexpected(operationExceptionError());
            try {
                activated = device.sdlSeat().activateReplacement();
            } catch (...) {
                if (auto removed = workerStore.remove(staged); !removed) {
                    logger->warn("player.audio",
                                 "A rejected replacement clip could not be removed");
                }
                return core::unexpected(operationExceptionError());
            }
            if (!activated) {
                auto error = std::move(activated.error());
                if (auto removed = workerStore.remove(staged); !removed) {
                    logger->warn("player.audio",
                                 "A rejected replacement clip could not be removed");
                }
                return core::unexpected(std::move(error));
            }
            const auto previous = device.activeClip();
            device.setActiveClip(staged);
            if (previous.valid()) {
                if (auto removed = workerStore.remove(previous); !removed) {
                    logger->warn("player.audio", "The previous audio clip could not be removed");
                }
            }
            return {};
        });
    }

    [[nodiscard]] auto recheckBoundDevice() -> core::Result<void> {
        return submitOperation([](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.recheckDevice();
        });
    }

    [[nodiscard]] auto applyGain(float gain) -> core::Result<void> {
        return submitOperation([gain](OwnedAudioDevice& base, audio::AudioClipStore&) {
            return static_cast<WorkerOwnedAudioDevice&>(base).sdlSeat().applyGain(gain);
        });
    }

    [[nodiscard]] auto unload() -> core::Result<void> {
        return submitOperation(
            [logger = &logger](OwnedAudioDevice& base,
                               audio::AudioClipStore& workerStore) -> core::Result<void> {
                auto& device = static_cast<WorkerOwnedAudioDevice&>(base);
                auto unloaded = device.sdlSeat().unload();
                if (!unloaded) {
                    return core::unexpected(std::move(unloaded.error()));
                }
                const auto active = device.activeClip();
                const auto staged = device.stagedClip();
                device.setActiveClip(audio::AudioClipHandle{});
                device.clearStagedClip();
                if (active.valid()) {
                    if (auto removed = workerStore.remove(active); !removed) {
                        logger->warn("player.audio", "An unloaded audio clip could not be removed");
                    }
                }
                if (staged.has_value()) {
                    if (auto removed = workerStore.remove(*staged); !removed) {
                        logger->warn("player.audio", "A staged audio clip could not be removed");
                    }
                }
                return {};
            });
    }

    [[nodiscard]] auto play() -> core::Result<void> {
        return submitOperation([](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.transport().play();
        });
    }

    [[nodiscard]] auto pause() -> core::Result<void> {
        return submitOperation([](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.transport().pause();
        });
    }

    [[nodiscard]] auto stop() -> core::Result<void> {
        return submitOperation([](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.transport().stop();
        });
    }

    [[nodiscard]] auto seekMs(double positionMs) -> core::Result<void> {
        return submitOperation([positionMs](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.transport().seekMs(positionMs);
        });
    }

    [[nodiscard]] auto service() -> core::Result<void> {
        return submitOperation([](OwnedAudioDevice& device, audio::AudioClipStore&) {
            return device.transport().service();
        });
    }

    [[nodiscard]] auto snapshot() const noexcept -> audio::AudioClockSnapshot {
        try {
            std::lock_guard lock{publicationMutex};
            return cachedClock;
        } catch (...) {
            return {};
        }
    }

    [[nodiscard]] auto metrics() const noexcept -> audio::AudioMetricsSnapshot {
        try {
            std::lock_guard lock{publicationMutex};
            return cachedMetrics;
        } catch (...) {
            return {};
        }
    }

    [[nodiscard]] auto effectiveSettings() const noexcept -> audio::EffectiveAudioSettings {
        try {
            std::lock_guard lock{publicationMutex};
            return cachedSettings;
        } catch (...) {
            return {};
        }
    }

  private:
    [[nodiscard]] auto pollCommand(std::uint64_t id)
        -> core::Result<std::optional<core::Result<void>>> {
        auto polled = worker->poll(id);
        if (!polled) {
            if (auto acknowledged = worker->acknowledge(id);
                !acknowledged && acknowledged.error().code() != "host.rpa.context_stale") {
                logger.warn("player.audio", "A failed audio worker reply could not be reclaimed");
            }
            return core::unexpected(std::move(polled.error()));
        }
        if (!polled->has_value()) {
            return std::optional<core::Result<void>>{};
        }
        auto completed = std::move(**polled);
        auto acknowledged = worker->acknowledge(id);
        if (!acknowledged) {
            if (completed) {
                core::Result<void> result = core::unexpected(std::move(acknowledged.error()));
                return std::optional<core::Result<void>>{std::move(result)};
            }
            logger.warn("player.audio", "An audio worker failure reply could not be acknowledged");
            core::Result<void> result = core::unexpected(std::move(completed.error()));
            return std::optional<core::Result<void>>{std::move(result)};
        }
        if (!completed) {
            core::Result<void> result = core::unexpected(std::move(completed.error()));
            return std::optional<core::Result<void>>{std::move(result)};
        }
        return std::optional<core::Result<void>>{core::Result<void>{}};
    }

    [[nodiscard]] auto waitFor(std::uint64_t id) -> core::Result<void> {
        std::optional<core::Error> pumpFailure;
        bool waited = false;
        bool exitObserved = false;
        for (;;) {
            auto polled = pollCommand(id);
            if (!polled) {
                return core::unexpected(std::move(polled.error()));
            }
            if (polled->has_value()) {
                auto completed = std::move(**polled);
                if (!completed) {
                    if (pumpFailure.has_value()) {
                        logger.warn("player.audio",
                                    "Event pumping failed while an audio operation was waiting");
                    }
                    return core::unexpected(std::move(completed.error()));
                }
                if (pumpFailure.has_value()) {
                    core::Result<void> result = core::unexpected(std::move(*pumpFailure));
                    return result;
                }
                return {};
            }
            if (worker->exited()) {
                if (exitObserved) {
                    return core::unexpected(workerExitedError());
                }
                exitObserved = true;
                continue;
            }
            if (waited) {
                waited = false;
                if (!pumpFailure.has_value() && pumpWhileWaiting) {
                    try {
                        pumpWhileWaiting();
                    } catch (...) {
                        pumpFailure.emplace(pumpFailedError());
                    }
                }
                continue;
            }
            worker->waitForReply(id, std::chrono::milliseconds{1});
            waited = true;
        }
    }

    void reclaimCommand(std::uint64_t id) noexcept {
        if (!worker) {
            return;
        }
        try {
            bool waited = false;
            bool pumpFailed = false;
            for (;;) {
                auto polled = worker->poll(id);
                if (!polled) {
                    if (auto acknowledged = worker->acknowledge(id);
                        !acknowledged && acknowledged.error().code() != "host.rpa.context_stale") {
                        logger.warn("player.audio",
                                    "A late audio worker reply could not be reclaimed");
                    }
                    return;
                }
                if (polled->has_value()) {
                    if (auto acknowledged = worker->acknowledge(id); !acknowledged) {
                        logger.warn("player.audio",
                                    "A late audio worker reply could not be acknowledged");
                    }
                    return;
                }
                if (worker->exited()) {
                    return;
                }
                if (waited) {
                    waited = false;
                    if (!pumpFailed && pumpWhileWaiting) {
                        try {
                            pumpWhileWaiting();
                        } catch (...) {
                            pumpFailed = true;
                        }
                    }
                    continue;
                }
                worker->waitForReply(id, std::chrono::milliseconds{1});
                waited = true;
            }
        } catch (...) {
            logger.warn("player.audio", "A late audio worker reply could not be reclaimed");
        }
    }

    void refreshPublication() noexcept {
        if (!worker) {
            return;
        }
        try {
            auto published = worker->publication();
            if (!published) {
                logger.warn("player.audio", "Audio worker publication is unavailable");
                return;
            }
            std::lock_guard lock{publicationMutex};
            cachedClock = published->clock;
            cachedMetrics = published->metrics;
            cachedSettings = published->settings;
        } catch (...) {
            logger.warn("player.audio", "Audio worker publication could not be refreshed");
        }
    }

    [[nodiscard]] auto submitCommand(WorkerCommand command) -> core::Result<void> {
        bool expected = false;
        if (!operationActive.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
            return core::unexpected(reentrantOperationError());
        }
        struct ActiveReset final {
            std::atomic<bool>& active;
            ~ActiveReset() noexcept {
                active.store(false, std::memory_order_release);
            }
        } reset{operationActive};

        std::optional<std::uint64_t> postedId;
        try {
            if (!worker) {
                return core::unexpected(operationExceptionError());
            }
            auto posted = worker->post(std::move(command), false);
            if (!posted) {
                return core::unexpected(
                    std::move(posted.error()).withContext("operation", "post_audio_command"));
            }
            postedId = *posted;
            auto completed = waitFor(*posted);
            postedId.reset();
            refreshPublication();
            return completed;
        } catch (...) {
            if (postedId.has_value()) {
                reclaimCommand(*postedId);
            }
            return core::unexpected(operationExceptionError());
        }
    }

    template <class Operation>
    [[nodiscard]] auto submitOperation(Operation&& operation) -> core::Result<void> {
        try {
            WorkerCommand command;
            command.kind = WorkerCommandKind::ordinaryOperation;
            command.ordinaryOperation = std::forward<Operation>(operation);
            return submitCommand(std::move(command));
        } catch (...) {
            return core::unexpected(operationExceptionError());
        }
    }

    std::unique_ptr<playback::detail::AudioWorker> worker;
    audio::AudioClipStore& originalStore;
    PlayerLogger& logger;
    std::function<void()> pumpWhileWaiting;
    std::atomic<bool> operationActive{false};
    mutable std::mutex publicationMutex;
    audio::AudioClockSnapshot cachedClock{};
    audio::AudioMetricsSnapshot cachedMetrics{};
    audio::EffectiveAudioSettings cachedSettings{};
};

class WorkerAudioTransport final : public audio::IAudioTransport {
  public:
    explicit WorkerAudioTransport(std::shared_ptr<WorkerAudioState> state) noexcept
        : state_(std::move(state)) {}

    ~WorkerAudioTransport() override = default;

    [[nodiscard]] auto load(audio::AudioClipHandle handle) -> core::Result<void> override {
        auto state = state_;
        return state->load(handle);
    }

    [[nodiscard]] auto play() -> core::Result<void> override {
        auto state = state_;
        return state->play();
    }

    [[nodiscard]] auto pause() -> core::Result<void> override {
        auto state = state_;
        return state->pause();
    }

    [[nodiscard]] auto stop() -> core::Result<void> override {
        auto state = state_;
        return state->stop();
    }

    [[nodiscard]] auto seekMs(double positionMs) -> core::Result<void> override {
        auto state = state_;
        return state->seekMs(positionMs);
    }

    [[nodiscard]] auto unload() -> core::Result<void> override {
        auto state = state_;
        return state->unload();
    }

    [[nodiscard]] auto service() -> core::Result<void> override {
        auto state = state_;
        return state->service();
    }

    [[nodiscard]] auto snapshot() const noexcept -> audio::AudioClockSnapshot override {
        return state_->snapshot();
    }

    [[nodiscard]] auto metrics() const noexcept -> audio::AudioMetricsSnapshot override {
        return state_->metrics();
    }

    [[nodiscard]] auto effectiveSettings() const noexcept
        -> audio::EffectiveAudioSettings override {
        return state_->effectiveSettings();
    }

  private:
    std::shared_ptr<WorkerAudioState> state_;
};

class WorkerAudioSeat final : public PlayerAudioSeat {
  public:
    explicit WorkerAudioSeat(std::shared_ptr<WorkerAudioState> state) noexcept
        : state_(std::move(state)), transport_(state_) {}

    ~WorkerAudioSeat() noexcept override {
        if (state_) {
            state_->recycleDeviceBestEffort();
        }
    }

    [[nodiscard]] auto transport() -> audio::IAudioTransport& override {
        return transport_;
    }

    [[nodiscard]] auto recheckBoundDevice() -> core::Result<void> override {
        auto state = state_;
        return state->recheckBoundDevice();
    }

    [[nodiscard]] auto cancelReplacement() noexcept -> core::Result<void> override {
        auto state = state_;
        return state->cancelReplacement();
    }

    [[nodiscard]] auto prepareReplacement(audio::AudioClipHandle handle, double positionMs)
        -> core::Result<void> override {
        auto state = state_;
        return state->prepareReplacement(handle, positionMs);
    }

    [[nodiscard]] auto activateReplacement() -> core::Result<void> override {
        auto state = state_;
        return state->activateReplacement();
    }

    [[nodiscard]] auto applyGain(float gain) -> core::Result<void> override {
        auto state = state_;
        return state->applyGain(gain);
    }

    [[nodiscard]] auto unload() -> core::Result<void> override {
        auto state = state_;
        return state->unload();
    }

  private:
    std::shared_ptr<WorkerAudioState> state_;
    WorkerAudioTransport transport_;
};

} // namespace

auto playerExecutableBase() -> core::Result<std::filesystem::path> {
    return platform_sdl::executableBasePath();
}

auto playerProjectDirectory(std::string_view directory) -> core::Result<std::filesystem::path> {
    auto basePath = platform_sdl::executableBasePath();
    if (!basePath) {
        return core::unexpected(std::move(basePath.error()));
    }
    return *basePath / "assets" / "projects" / directory;
}

auto preparePlayerAudioClip(playback::PreparedPlayback& prepared, audio::AudioClipStore& store)
    -> core::Result<audio::AudioClipHandle> {
    const auto source = prepared.mainMusicSource();
    if (!source) {
        return core::unexpected(core::Error{"player.audio.source_missing",
                                            "Prepared audio playback has no main music source"});
    }
    auto decoded = audio_sdl::WavDecoder::decode(source->bytes);
    if (!decoded) {
        return core::unexpected(
            std::move(decoded.error()).withContext("asset_id", std::string{source->assetId}));
    }
    auto handle = store.registerClip(std::move(*decoded));
    if (!handle) {
        return core::unexpected(
            std::move(handle.error()).withContext("asset_id", std::string{source->assetId}));
    }
    return *handle;
}

auto makePlayerAudioOpener(const player_support::AudioDeviceProfile& profile,
                           audio::AudioClipStore& store, PlayerLogger& logger)
    -> PlayerAudioOpener {
    return [&profile, &store,
            &logger](const std::optional<audio::AudioClipHandle>& clip, double gain,
                     double startPositionMs) -> core::Result<std::unique_ptr<PlayerAudioSeat>> {
        if (!clip.has_value()) {
            // The target has no audio track, so the control layer drops any previous device.
            return std::unique_ptr<PlayerAudioSeat>{};
        }
        return openSeatForProfile(profile, store, *clip, gain, startPositionMs, logger);
    };
}

auto makeWorkerAudioOpener(const player_support::AudioDeviceProfile& profile,
                           audio::AudioClipStore& store, PlayerLogger& logger,
                           std::function<void()> pumpWhileWaiting) -> PlayerAudioOpener {
    return [&profile, &store, &logger, pump = std::move(pumpWhileWaiting)](
               const std::optional<audio::AudioClipHandle>& clip, double gain,
               double startPositionMs) -> core::Result<std::unique_ptr<PlayerAudioSeat>> {
        if (!clip.has_value()) {
            return std::unique_ptr<PlayerAudioSeat>{};
        }
        try {
            auto clipCopy = copyClipFromStore(store, *clip);
            if (!clipCopy) {
                return core::unexpected(
                    std::move(clipCopy.error()).withContext("operation", "copy_audio_clip"));
            }
            WorkerOptions options;
            options.ordinaryPlayback = true;
            options.openDeviceOnStart = false;
            options.testOnly = false;
            options.timeDomain = nextOrdinaryTimeDomain();
            options.capacity = 16;
            options.controlReserve = 4;

            auto factory = [profilePtr = &profile, loggerPtr = &logger, clip = std::move(*clipCopy),
                            gain, startPositionMs](audio::AudioClipStore& workerStore) mutable
                -> core::Result<std::unique_ptr<OwnedAudioDevice>> {
                auto registered = takeWorkerClip(clip, workerStore);
                if (!registered) {
                    return core::unexpected(std::move(registered.error()));
                }
                ScopedClipRegistration cleanup{workerStore, *loggerPtr};
                cleanup.track(*registered);
                auto opened = openSeatForProfile(*profilePtr, workerStore, *registered, gain,
                                                 startPositionMs, *loggerPtr);
                if (!opened) {
                    return core::unexpected(std::move(opened.error()));
                }
                if (!*opened) {
                    return core::unexpected(core::Error{"player.audio.open_failed",
                                                        "Audio device opener returned no seat"});
                }
                std::unique_ptr<PlayerAudioSeat> base = std::move(*opened);
                std::unique_ptr<SdlPlayerAudioSeat> seat{
                    static_cast<SdlPlayerAudioSeat*>(base.release())};
                auto device =
                    std::make_unique<WorkerOwnedAudioDevice>(std::move(seat), *registered);
                cleanup.disarm();
                return std::unique_ptr<OwnedAudioDevice>{std::move(device)};
            };
            auto worker = playback::detail::AudioWorker::start(
                options, std::move(factory), playback::detail::AudioWorker::DecodeClip{});
            if (!worker) {
                return core::unexpected(
                    std::move(worker.error()).withContext("operation", "start_audio_worker"));
            }
            auto state =
                std::make_shared<WorkerAudioState>(std::move(*worker), store, logger, pump);
            if (auto opened = state->openDevice(); !opened) {
                return core::unexpected(
                    std::move(opened.error()).withContext("operation", "open_audio_device"));
            }
            return std::unique_ptr<PlayerAudioSeat>{
                std::make_unique<WorkerAudioSeat>(std::move(state))};
        } catch (...) {
            return core::unexpected(operationExceptionError());
        }
    };
}

auto createPlayerRuntime(PlayerLogger& logger) -> core::Result<platform_sdl::SdlRuntime> {
    auto runtimeResult = platform_sdl::SdlRuntime::create();
    if (!runtimeResult) {
        return core::unexpected(
            std::move(runtimeResult.error()).withContext("operation", "initialize_sdl"));
    }
    auto runtime = std::move(*runtimeResult);
    const auto videoDriver = runtime.videoDriver();
    logger.info("player.sdl",
                std::string{"Video driver: "} +
                    (videoDriver.empty() ? std::string{"unknown"} : std::string{videoDriver}));
    return runtime;
}

auto createPlayerWindow(platform_sdl::SdlRuntime& runtime,
                        const player_support::UserPreferences& requested)
    -> core::Result<platform_sdl::SdlWindow> {
    platform_sdl::WindowConfig windowConfig{};
    windowConfig.title = std::string{"Cuexis Player "} + std::string{version::display};
    windowConfig.width = requested.windowWidth;
    windowConfig.height = requested.windowHeight;
    windowConfig.fullscreen = requested.fullscreen;
    windowConfig.resizable = true;
    windowConfig.highDpi = true;
    windowConfig.openGl = true;
    auto windowResult = platform_sdl::SdlWindow::create(runtime, windowConfig);
    if (!windowResult) {
        return core::unexpected(
            std::move(windowResult.error()).withContext("operation", "create_player_window"));
    }
    return std::move(*windowResult);
}

auto createPlayerShellWindow(platform_sdl::SdlRuntime& runtime,
                             const player_support::UserPreferences& requested,
                             std::string_view title) -> core::Result<platform_sdl::SdlWindow> {
    platform_sdl::WindowConfig windowConfig{};
    windowConfig.title = std::string{title};
    windowConfig.width = requested.windowWidth;
    windowConfig.height = requested.windowHeight;
    windowConfig.resizable = true;
    windowConfig.highDpi = true;
    windowConfig.openGl = false;
    auto windowResult = platform_sdl::SdlWindow::create(runtime, windowConfig);
    if (!windowResult) {
        return core::unexpected(
            std::move(windowResult.error()).withContext("operation", "create_player_shell_window"));
    }
    return std::move(*windowResult);
}

auto createPlayerBackend(platform_sdl::SdlRuntime& runtime, platform_sdl::SdlWindow& window,
                         bool vsync, const std::optional<std::filesystem::path>& shaderCache,
                         PlayerLogger& logger) -> core::Result<render_opengl::OpenGlBackend> {
    auto openGlConfig = render_opengl::OpenGlConfig{};
    openGlConfig.logSink = logger.sink();
    openGlConfig.vsync = vsync;
    auto configureResult = render_opengl::configureOpenGlContext(runtime, openGlConfig);
    if (!configureResult) {
        return core::unexpected(
            std::move(configureResult.error()).withContext("operation", "configure_opengl"));
    }
    auto backendResult = render_opengl::OpenGlBackend::create(window, std::move(*configureResult));
    if (!backendResult) {
        return core::unexpected(
            std::move(backendResult.error()).withContext("operation", "create_opengl_backend"));
    }
    auto backend = std::move(*backendResult);
    if (shaderCache.has_value()) {
        backend.setShaderCacheDirectory(*shaderCache);
    }
    const auto& openGlInfo = backend.info();
    logger.info("player.opengl", std::string{"Version: "} + openGlInfo.version);
    logger.info("player.opengl", std::string{"Vendor: "} + openGlInfo.vendor);
    logger.info("player.opengl", std::string{"Renderer: "} + openGlInfo.renderer);
    return backend;
}

auto makePlayerFrameLayoutBinding(render_opengl::OpenGlBackend& backend)
    -> playback::detail::FrameLayoutRendererBinding {
    playback::detail::FrameLayoutRendererBinding binding;
    binding.renderer = &backend;
    binding.object = &backend;
    binding.prepareOwned = &prepareFrameLayoutOwned;
    binding.submit = &submitFrameLayout;
    return binding;
}

auto logEffectiveWindow(platform_sdl::SdlWindow& window,
                        const player_support::UserPreferences& requested, bool requestedVsync,
                        double appliedGain, bool audioDeviceOpen, std::string_view profileId,
                        PlayerLogger& logger) -> core::Result<void> {
    const auto drawable = window.drawableSize();
    if (!drawable) {
        return core::unexpected(std::move(drawable.error()));
    }
    const auto fullscreen = window.fullscreen();
    if (!fullscreen) {
        return core::unexpected(std::move(fullscreen.error()));
    }
    player_support::EffectiveSettings effective;
    effective.requested = requested;
    effective.appliedWindowWidth = drawable->width;
    effective.appliedWindowHeight = drawable->height;
    effective.appliedFullscreen = *fullscreen;
    effective.requestedVsync = requestedVsync;
    effective.appliedGain = appliedGain;
    effective.appliedProfileId = std::string{profileId};
    effective.audioDeviceOpen = audioDeviceOpen;
    logger.info("player.config", std::string{"Effective window "} +
                                     std::to_string(effective.appliedWindowWidth) + "x" +
                                     std::to_string(effective.appliedWindowHeight) + ", " +
                                     (effective.appliedFullscreen ? "fullscreen" : "windowed") +
                                     ", audio " + (effective.audioDeviceOpen ? "open" : "closed"));
    return {};
}

auto makePlayerSurface(platform_sdl::SdlWindow& window, std::vector<std::uint32_t> gameplayKeys)
    -> std::unique_ptr<PlayerSurface> {
    return std::make_unique<SdlPlayerSurface>(window, std::move(gameplayKeys));
}

} // namespace cuexis::player
