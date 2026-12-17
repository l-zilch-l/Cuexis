#pragma once
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include "audio_owner.hpp"
#endif
#include "owner_channel.hpp"
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/audio/audio_transport.hpp>
#include <cuexis/core/result.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <thread>
#include <vector>

namespace cuexis::playback::detail {
struct OwnedAudioClockObservation final {
    audio::AudioClockSnapshot clock;
    std::optional<std::int64_t> sampleMonotonicUs, maximumPresentedFrame;
    std::int64_t errorBoundUs{};
};
// Created and destroyed on the audio service owner, never the real-time callback.
class OwnedAudioDevice {
  public:
    virtual ~OwnedAudioDevice() = default;
    [[nodiscard]] virtual auto transport() noexcept -> audio::IAudioTransport& = 0;
    [[nodiscard]] virtual auto isolateCallbacks() -> core::Result<bool> = 0;
    [[nodiscard]] virtual auto recheckDevice() -> core::Result<void> = 0;
    [[nodiscard]] virtual auto clockObservation() const noexcept
        -> std::optional<OwnedAudioClockObservation> {
        return {};
    }
};
enum class AudioWorkerCommandKind : std::uint8_t {
    decode,
    prepare,
    fence,
    activate,
    activateSilent,
    stop,
    isolate,
    retire,
    close,
    cancel,
    query,
    prepareActive,
    // Ordinary-window device lifecycle requests stay on the existing audio worker and channel.
    // Creation, isolation, unloading and destruction all execute on the worker thread.
    openDevice,
    replaceDevice,
    recycleDevice,
    // Ordinary-window facade work executed on the audio owner with the live device and its
    // worker-owned clip store. Candidate commands cannot be reached through this kind.
    ordinaryOperation
};
struct AudioWorkerCommand final {
    AudioWorkerCommandKind kind{};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    StepRequest step;
#endif
    std::vector<std::byte> encoded;
    std::uint64_t candidateId{};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    StepKey queryKey;
#endif
    // Present only for ordinaryOperation. The worker runs it only in ordinaryPlayback mode,
    // while it owns a usable device; the device and store are borrowed for this call only.
    std::function<core::Result<void>(OwnedAudioDevice&, audio::AudioClipStore&)> ordinaryOperation;
};
struct AudioWorkerReply final {
    std::optional<audio::AudioClipHandle> clip;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<StepReceipt> step;
#endif
};
struct AudioPublication final {
    enum class Fault : std::uint8_t { none, device, service, allocation };
    audio::AudioClockSnapshot clock;
    audio::AudioMetricsSnapshot metrics;
    audio::EffectiveAudioSettings settings;
    std::uint64_t sequence{}, timeDomain{};
    std::int64_t sampleMonotonicUs{};
    std::optional<std::int64_t> maximumPresentedFrame;
    std::int64_t errorBoundUs{};
    bool sampleReady{true};
    std::optional<core::Error> serviceError;
    Fault fault{};
};
struct AudioWorkerOptions final {
    std::uint64_t sessionScope{}, timeDomain{};
    bool testOnly{};
    std::size_t capacity{}, controlReserve{};
    audio::AudioClipStoreLimits clipLimits;
    std::chrono::milliseconds serviceInterval{2};
    // Execution-host workers open the initial device before taking commands. Ordinary Player
    // device transactions clear this so openDevice is a channel request with its own terminal and
    // ACK; device lifecycle requests are admitted only when no execution AudioOwner is bound.
    bool openDeviceOnStart{true};
    // Ordinary Player windows use the same AudioWorker and OwnerChannel without candidate
    // AudioOwner or test profiles. Admission is explicit: ordinaryPlayback=true,
    // openDeviceOnStart=false, testOnly=false, and no test hooks; decode may be empty.
    bool ordinaryPlayback{};
    // Deterministic test gate after local retirement/draining, before exit publication.
    std::function<void()> beforeExitForTest;
    // Optional test-only dispatch gate; called on the audio owner before a taken command is
    // executed and completed. It may block to hold one in-flight audio job, so the host's
    // control_pending drain can be observed against the real owner channel and deadline path.
    std::function<void(std::uint64_t, const AudioWorkerCommand&)> beforeDispatchForTest;
};
class AudioWorker final {
  public:
    using DeviceFactory =
        std::function<core::Result<std::unique_ptr<OwnedAudioDevice>>(audio::AudioClipStore&)>;
    using DecodeClip = std::function<core::Result<audio::AudioClip>(std::span<const std::byte>)>;
    [[nodiscard]] static auto start(AudioWorkerOptions, DeviceFactory, DecodeClip)
        -> core::Result<std::unique_ptr<AudioWorker>>;
    ~AudioWorker();
    AudioWorker(const AudioWorker&) = delete;
    auto operator=(const AudioWorker&) -> AudioWorker& = delete;
    [[nodiscard]] auto post(AudioWorkerCommand, bool control) -> core::Result<std::uint64_t>;
    [[nodiscard]] auto poll(std::uint64_t)
        -> core::Result<std::optional<core::Result<AudioWorkerReply>>>;
    [[nodiscard]] auto acknowledge(std::uint64_t) -> core::Result<void>;
    void waitFor(std::chrono::milliseconds duration);
    void waitForReply(std::uint64_t id, std::chrono::steady_clock::duration duration);
    [[nodiscard]] auto publication() const -> core::Result<AudioPublication>;
    void requestShutdown();
    [[nodiscard]] auto exited() const noexcept -> bool;
    [[nodiscard]] auto admissionClosed() const -> bool;
    [[nodiscard]] auto joinExited() -> core::Result<void>;

  private:
    struct State;
    explicit AudioWorker(std::unique_ptr<State>);
    static void run(State&) noexcept;
    std::unique_ptr<State> state_;
};
} // namespace cuexis::playback::detail
