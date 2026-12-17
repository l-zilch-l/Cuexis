#pragma once

// Internal, non-installed two-slot publication state for SDL transport snapshots.

#include <cuexis/audio/audio_transport.hpp>

#include <array>
#include <atomic>
#include <bit>
#include <cstdint>

namespace cuexis::audio_sdl::detail {

static_assert(std::atomic<std::uint64_t>::is_always_lock_free &&
                  std::atomic<std::int64_t>::is_always_lock_free &&
                  std::atomic<std::uint32_t>::is_always_lock_free &&
                  std::atomic<int>::is_always_lock_free,
              "SDL snapshot publication requires lock-free fixed-width atomics");

struct PublishedAudioState final {
    audio::AudioClockSnapshot clock{};
    audio::EffectiveAudioSettings effective{};
};

// A single writer publishes into the inactive slot and then publishes its index. A reader only
// observes the active slot, so it can return the previous complete state when a publisher stops
// forever after making the inactive slot odd. Reads are bounded and do not allocate, throw, wait,
// or cache by object address.
class PublishedAudioStateStore final {
  public:
    static constexpr std::uint32_t maxReadAttempts = 8;

    void publish(const PublishedAudioState& state) noexcept {
        const auto index = inactiveIndex();
        auto& slot = slots_[index];
        slot.sequence.fetch_add(1, std::memory_order_acq_rel);
        std::atomic_thread_fence(std::memory_order_release);
        write(slot, state);
        slot.sequence.fetch_add(1, std::memory_order_release);
        active_.store(index, std::memory_order_release);
    }

    [[nodiscard]] auto snapshot() const noexcept -> PublishedAudioState {
        PublishedAudioState result = emptyState();
        for (std::uint32_t attempt = 0; attempt < maxReadAttempts; ++attempt) {
            const auto index = active_.load(std::memory_order_acquire);
            if (readSlot(slots_[index], result)) {
                return result;
            }
        }
        return emptyState();
    }

    [[nodiscard]] auto clock() const noexcept -> audio::AudioClockSnapshot {
        return snapshot().clock;
    }

    [[nodiscard]] auto effectiveSettings() const noexcept -> audio::EffectiveAudioSettings {
        return snapshot().effective;
    }

    // Internal deterministic test seam. It writes the inactive slot and intentionally leaves its
    // sequence odd, modelling a publisher suspended in the middle of publication. It is not an
    // installed API and never changes the active slot.
    void beginInactiveWriteForTest(const PublishedAudioState& state) noexcept {
        auto& slot = slots_[inactiveIndex()];
        slot.sequence.fetch_add(1, std::memory_order_acq_rel);
        std::atomic_thread_fence(std::memory_order_release);
        write(slot, state);
    }

  private:
    struct Slot final {
        std::atomic<std::uint64_t> sequence{};
        std::atomic<std::int64_t> presentedFrame{};
        std::atomic<std::uint64_t> positionBits{};
        std::atomic<std::uint64_t> latencyBits{};
        std::atomic<std::uint32_t> sampleRate{};
        std::atomic<std::uint64_t> discontinuityId{};
        std::atomic<int> state{static_cast<int>(audio::PlaybackState::Empty)};
        std::atomic<std::uint32_t> effectiveSourceSampleRate{};
        std::atomic<std::uint32_t> effectiveSourceChannels{};
        std::atomic<std::uint32_t> effectiveDeviceSampleRate{};
        std::atomic<std::uint32_t> effectiveDeviceChannels{};
        std::atomic<std::uint32_t> effectiveDeviceBufferFrames{};
        std::atomic<std::uint32_t> effectiveTargetQueueMs{};
        std::atomic<std::uint32_t> effectiveRefillLowWaterMs{};
        std::atomic<std::uint64_t> effectiveEstimatedOutputLatencyBits{};
        std::atomic<std::uint32_t> effectiveFormatConverted{};
        std::atomic<std::uint32_t> effectiveDefaultRouteMayMigrate{};
    };

    [[nodiscard]] auto inactiveIndex() const noexcept -> std::uint32_t {
        return active_.load(std::memory_order_relaxed) ^ 1U;
    }

    static auto emptyState() noexcept -> PublishedAudioState {
        PublishedAudioState result;
        result.clock.source.state = audio::PlaybackState::Empty;
        result.effective.defaultRouteMayMigrate = false;
        return result;
    }

    static void write(Slot& slot, const PublishedAudioState& state) noexcept {
        slot.presentedFrame.store(state.clock.presentedFrame, std::memory_order_relaxed);
        slot.positionBits.store(std::bit_cast<std::uint64_t>(state.clock.source.positionMs),
                                std::memory_order_relaxed);
        slot.latencyBits.store(std::bit_cast<std::uint64_t>(state.clock.estimatedOutputLatencyMs),
                               std::memory_order_relaxed);
        slot.sampleRate.store(state.clock.sampleRate, std::memory_order_relaxed);
        slot.discontinuityId.store(state.clock.source.discontinuityId, std::memory_order_relaxed);
        slot.state.store(static_cast<int>(state.clock.source.state), std::memory_order_relaxed);
        slot.effectiveSourceSampleRate.store(state.effective.sourceSampleRate,
                                             std::memory_order_relaxed);
        slot.effectiveSourceChannels.store(state.effective.sourceChannels,
                                           std::memory_order_relaxed);
        slot.effectiveDeviceSampleRate.store(state.effective.deviceSampleRate,
                                             std::memory_order_relaxed);
        slot.effectiveDeviceChannels.store(state.effective.deviceChannels,
                                           std::memory_order_relaxed);
        slot.effectiveDeviceBufferFrames.store(state.effective.deviceBufferFrames,
                                               std::memory_order_relaxed);
        slot.effectiveTargetQueueMs.store(state.effective.targetQueueMs, std::memory_order_relaxed);
        slot.effectiveRefillLowWaterMs.store(state.effective.refillLowWaterMs,
                                             std::memory_order_relaxed);
        slot.effectiveEstimatedOutputLatencyBits.store(
            std::bit_cast<std::uint64_t>(state.effective.estimatedOutputLatencyMs),
            std::memory_order_relaxed);
        slot.effectiveFormatConverted.store(state.effective.formatConverted ? 1U : 0U,
                                            std::memory_order_relaxed);
        slot.effectiveDefaultRouteMayMigrate.store(state.effective.defaultRouteMayMigrate ? 1U : 0U,
                                                   std::memory_order_relaxed);
    }

    [[nodiscard]] static auto readSlot(const Slot& slot, PublishedAudioState& result) noexcept
        -> bool {
        const auto before = slot.sequence.load(std::memory_order_acquire);
        if ((before & 1U) != 0) {
            return false;
        }

        PublishedAudioState candidate = emptyState();
        candidate.clock.presentedFrame = slot.presentedFrame.load(std::memory_order_relaxed);
        candidate.clock.source.positionMs =
            std::bit_cast<double>(slot.positionBits.load(std::memory_order_relaxed));
        candidate.clock.estimatedOutputLatencyMs =
            std::bit_cast<double>(slot.latencyBits.load(std::memory_order_relaxed));
        candidate.clock.sampleRate = slot.sampleRate.load(std::memory_order_relaxed);
        candidate.clock.source.discontinuityId =
            slot.discontinuityId.load(std::memory_order_relaxed);
        candidate.clock.source.state =
            static_cast<audio::PlaybackState>(slot.state.load(std::memory_order_relaxed));
        candidate.effective.sourceSampleRate =
            slot.effectiveSourceSampleRate.load(std::memory_order_relaxed);
        candidate.effective.sourceChannels =
            slot.effectiveSourceChannels.load(std::memory_order_relaxed);
        candidate.effective.deviceSampleRate =
            slot.effectiveDeviceSampleRate.load(std::memory_order_relaxed);
        candidate.effective.deviceChannels =
            slot.effectiveDeviceChannels.load(std::memory_order_relaxed);
        candidate.effective.deviceBufferFrames =
            slot.effectiveDeviceBufferFrames.load(std::memory_order_relaxed);
        candidate.effective.targetQueueMs =
            slot.effectiveTargetQueueMs.load(std::memory_order_relaxed);
        candidate.effective.refillLowWaterMs =
            slot.effectiveRefillLowWaterMs.load(std::memory_order_relaxed);
        candidate.effective.estimatedOutputLatencyMs = std::bit_cast<double>(
            slot.effectiveEstimatedOutputLatencyBits.load(std::memory_order_relaxed));
        candidate.effective.formatConverted =
            slot.effectiveFormatConverted.load(std::memory_order_relaxed) != 0;
        candidate.effective.defaultRouteMayMigrate =
            slot.effectiveDefaultRouteMayMigrate.load(std::memory_order_relaxed) != 0;

        // Pair with the writer's release fence. Seeing any newer payload field must make
        // the odd version (or a later version) visible to this final check.
        std::atomic_thread_fence(std::memory_order_acquire);
        const auto after = slot.sequence.load(std::memory_order_relaxed);
        if (before != after || (after & 1U) != 0) {
            return false;
        }
        result = candidate;
        return true;
    }

    std::array<Slot, 2> slots_{};
    std::atomic<std::uint32_t> active_{};
};

} // namespace cuexis::audio_sdl::detail
