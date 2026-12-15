#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/audio/audio_config.hpp>
#include <cuexis/audio/audio_transport.hpp>

#include "../../engine/audio/src/audio_transport_internal.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

TEST_CASE("AudioConfig validates the complete stage 1D range", "[audio][config]") {
    const auto defaults = cuexis::audio::validateAudioConfig({});
    REQUIRE(defaults.has_value());
    CHECK(defaults->targetQueueMs() == 200);
    CHECK(defaults->refillLowWaterMs() == 100);
    CHECK(defaults->gain() == 1.0F);

    CHECK_FALSE(cuexis::audio::validateAudioConfig({.targetQueueMs = 39}).has_value());
    CHECK_FALSE(cuexis::audio::validateAudioConfig({.targetQueueMs = 1001}).has_value());
    CHECK_FALSE(cuexis::audio::validateAudioConfig({.refillLowWaterMs = 9}).has_value());
    CHECK_FALSE(cuexis::audio::validateAudioConfig({.targetQueueMs = 100, .refillLowWaterMs = 100})
                    .has_value());
    CHECK_FALSE(
        cuexis::audio::validateAudioConfig({.gain = std::numeric_limits<float>::quiet_NaN()})
            .has_value());
    CHECK_FALSE(cuexis::audio::validateAudioConfig({.gain = std::numeric_limits<float>::infinity()})
                    .has_value());
    CHECK_FALSE(cuexis::audio::validateAudioConfig({.gain = 1.01F}).has_value());
}

TEST_CASE("AudioClipStore enforces clip count and byte budgets", "[audio][store][limits]") {
    cuexis::audio::AudioClipStore store{{.maxClips = 1, .maxClipBytes = 16, .maxTotalBytes = 16}};
    auto first = cuexis::audio::AudioClip::create(8000, 1, std::vector<float>(4, 0.0F));
    REQUIRE(first.has_value());
    REQUIRE(store.registerClip(std::move(*first)).has_value());

    auto second = cuexis::audio::AudioClip::create(8000, 1, std::vector<float>(1, 0.0F));
    REQUIRE(second.has_value());
    const auto rejected = store.registerClip(std::move(*second));
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "audio.store.capacity");
}

TEST_CASE("AudioClip and store enforce immutable typed lifetime", "[audio][clip][store]") {
    auto clip = cuexis::audio::AudioClip::create(48000, 2, std::vector<float>(960, 0.25F));
    REQUIRE(clip.has_value());
    CHECK(clip->frameCount() == 480);
    CHECK(clip->durationMs() == Catch::Approx(10.0));

    cuexis::audio::AudioClipStore first;
    cuexis::audio::AudioClipStore second;
    const auto handle = first.registerClip(std::move(*clip));
    REQUIRE(handle.has_value());
    CHECK(handle->storeToken == first.storeToken());
    CHECK_FALSE(second.lease(*handle).has_value());

    auto lease = first.lease(*handle);
    REQUIRE(lease.has_value());
    REQUIRE(first.remove(*handle).has_value());
    CHECK_FALSE(first.lease(*handle).has_value());
    CHECK(lease->get()->frameCount() == 480);

    auto replacement = cuexis::audio::AudioClip::create(44100, 1, std::vector<float>(441, 0.5F));
    REQUIRE(replacement.has_value());
    const auto replacementHandle = first.registerClip(std::move(*replacement));
    REQUIRE(replacementHandle.has_value());
    CHECK(replacementHandle->index == handle->index);
    CHECK(replacementHandle->generation != handle->generation);
}

TEST_CASE("AudioClip rejects malformed PCM and non-finite samples", "[audio][clip]") {
    CHECK_FALSE(cuexis::audio::AudioClip::create(7999, 1, {0.0F}).has_value());
    CHECK_FALSE(cuexis::audio::AudioClip::create(48000, 3, {0.0F, 0.0F, 0.0F}).has_value());
    CHECK_FALSE(cuexis::audio::AudioClip::create(48000, 2, {0.0F}).has_value());
    CHECK_FALSE(cuexis::audio::AudioClip::create(48000, 1, {std::numeric_limits<float>::infinity()})
                    .has_value());
}

TEST_CASE("HostClock rejects source regressions within a segment", "[audio][clock]") {
    cuexis::audio::HostClock clock;
    REQUIRE(clock.submit({100.0, cuexis::audio::PlaybackState::Playing, 0}).has_value());
    REQUIRE(clock.submit({125.0, cuexis::audio::PlaybackState::Playing, 0}).has_value());
    CHECK_FALSE(clock.submit({124.0, cuexis::audio::PlaybackState::Playing, 0}).has_value());
    REQUIRE(clock.submit({50.0, cuexis::audio::PlaybackState::Playing, 1}).has_value());
    CHECK(clock.snapshot().positionMs == Catch::Approx(50.0));
}

TEST_CASE("HostClock keeps its last published sample after rejected input",
          "[audio][clock][rollback]") {
    cuexis::audio::HostClock clock;
    REQUIRE(clock.submit({75.0, cuexis::audio::PlaybackState::Playing, 3}).has_value());
    const auto published = clock.snapshot();

    const auto nonFinite = clock.submit(
        {std::numeric_limits<double>::quiet_NaN(), cuexis::audio::PlaybackState::Playing, 3});
    REQUIRE_FALSE(nonFinite.has_value());
    CHECK(nonFinite.error().code() == "audio.clock.position_invalid");

    const auto stoppedAtPosition = clock.submit({1.0, cuexis::audio::PlaybackState::Stopped, 4});
    REQUIRE_FALSE(stoppedAtPosition.has_value());
    CHECK(stoppedAtPosition.error().code() == "audio.clock.stopped_position_invalid");

    const auto regressed = clock.submit({74.0, cuexis::audio::PlaybackState::Playing, 3});
    REQUIRE_FALSE(regressed.has_value());
    CHECK(regressed.error().code() == "audio.clock.segment_regressed");

    const auto afterFailures = clock.snapshot();
    CHECK(afterFailures.positionMs == published.positionMs);
    CHECK(afterFailures.state == published.state);
    CHECK(afterFailures.discontinuityId == published.discontinuityId);

    REQUIRE(clock.submit({0.0, cuexis::audio::PlaybackState::Stopped, 4}).has_value());
    const auto nextSegment = clock.snapshot();
    CHECK(nextSegment.positionMs == 0.0);
    CHECK(nextSegment.state == cuexis::audio::PlaybackState::Stopped);
    CHECK(nextSegment.discontinuityId == 4);
}

TEST_CASE("HostClock snapshot fallback is bounded and scoped to one object lifetime",
          "[audio][clock][fallback]") {
    using cuexis::audio::HostClock;
    using cuexis::audio::PlaybackState;
    using cuexis::audio::SourceClockSample;
    using cuexis::audio::detail::HostClockSnapshotCache;
    using cuexis::audio::detail::HostClockSnapshotRead;
    using cuexis::audio::detail::readHostClockSnapshot;

    const auto checkDefault = [](const SourceClockSample& sample) {
        CHECK(sample.positionMs == 0.0);
        CHECK(sample.state == PlaybackState::Stopped);
        CHECK(sample.discontinuityId == 0);
    };

    HostClockSnapshotCache cache;
    int owner{};
    std::uint32_t attempts{};
    const auto fail = [&]() noexcept -> HostClockSnapshotRead {
        ++attempts;
        return {};
    };

    const auto first = readHostClockSnapshot(cache, &owner, 2, fail);
    CHECK(attempts == 8);
    checkDefault(first);

    const SourceClockSample published{125.0, PlaybackState::Playing, 7};
    attempts = 0;
    const auto captured =
        readHostClockSnapshot(cache, &owner, 2, [&]() noexcept -> HostClockSnapshotRead {
            ++attempts;
            return {published, 2, true};
        });
    CHECK(attempts == 1);
    CHECK(captured.positionMs == published.positionMs);
    CHECK(captured.state == published.state);
    CHECK(captured.discontinuityId == published.discontinuityId);

    attempts = 0;
    const auto fallback = readHostClockSnapshot(cache, &owner, 2, fail);
    CHECK(attempts == 8);
    CHECK(fallback.positionMs == published.positionMs);
    CHECK(fallback.state == published.state);
    CHECK(fallback.discontinuityId == published.discontinuityId);

    attempts = 0;
    const auto reusedAddress = readHostClockSnapshot(cache, &owner, 4, fail);
    CHECK(attempts == 8);
    checkDefault(reusedAddress);

    // A different publication at the same address must invalidate a populated cache.
    attempts = 0;
    checkDefault(readHostClockSnapshot(cache, &owner, 4, fail));
    CHECK(attempts == 8);
    const auto updated = readHostClockSnapshot(
        cache, &owner, 4, [&]() noexcept -> HostClockSnapshotRead { return {published, 6, true}; });
    CHECK(updated.discontinuityId == 7);
    CHECK(readHostClockSnapshot(cache, &owner, 6, fail).positionMs == 125.0);
    int otherOwner{};
    attempts = 0;
    checkDefault(readHostClockSnapshot(cache, &otherOwner, 6, fail));
    CHECK(attempts == 8);

    STATIC_REQUIRE(noexcept(std::declval<const HostClock&>().snapshot()));
}

TEST_CASE("HostClock snapshot does not inherit a previous object at a reused address",
          "[audio][clock][fallback][lifetime]") {
    using cuexis::audio::HostClock;
    using cuexis::audio::PlaybackState;

    alignas(HostClock) std::byte storage[sizeof(HostClock)]{};
    auto* first = std::construct_at(reinterpret_cast<HostClock*>(storage));
    REQUIRE(first->submit({125.0, PlaybackState::Playing, 7}).has_value());
    const auto firstSample = first->snapshot();
    CHECK(firstSample.positionMs == 125.0);
    CHECK(firstSample.state == PlaybackState::Playing);
    CHECK(firstSample.discontinuityId == 7);
    std::destroy_at(first);

    auto* second = std::construct_at(reinterpret_cast<HostClock*>(storage));
    const auto initial = second->snapshot();
    CHECK(initial.positionMs == 0.0);
    CHECK(initial.state == PlaybackState::Stopped);
    CHECK(initial.discontinuityId == 0);

    REQUIRE(second->submit({25.0, PlaybackState::Paused, 9}).has_value());
    const auto next = second->snapshot();
    CHECK(next.positionMs == 25.0);
    CHECK(next.state == PlaybackState::Paused);
    CHECK(next.discontinuityId == 9);
    std::destroy_at(second);
}

TEST_CASE("Source clock validation rejects invalid states and stopped positions",
          "[audio][clock]") {
    REQUIRE(
        cuexis::audio::validateSourceClockSample({-25.0, cuexis::audio::PlaybackState::Playing, 0})
            .has_value());
    REQUIRE(
        cuexis::audio::validateSourceClockSample({-10.0, cuexis::audio::PlaybackState::Paused, 0})
            .has_value());
    CHECK_FALSE(
        cuexis::audio::validateSourceClockSample({1.0, cuexis::audio::PlaybackState::Stopped, 0})
            .has_value());
    CHECK_FALSE(
        cuexis::audio::validateSourceClockSample({0.0, cuexis::audio::PlaybackState::Empty, 0})
            .has_value());
    CHECK_FALSE(cuexis::audio::validateSourceClockSample(
                    {0.0, static_cast<cuexis::audio::PlaybackState>(255), 0})
                    .has_value());

    cuexis::audio::HostClock clock;
    REQUIRE(clock.submit({100.0, cuexis::audio::PlaybackState::Playing, 0}).has_value());
    CHECK_FALSE(clock.submit({99.0, cuexis::audio::PlaybackState::Paused, 0}).has_value());
}

TEST_CASE("HostClock concurrent snapshots are self-consistent", "[audio][clock][concurrency]") {
    cuexis::audio::HostClock clock;

    constexpr std::uint64_t iterationCount = 200'000;
    constexpr double positionBaseMs = 100'000'000.0;
    const auto stateFor = [](const std::uint64_t sequence) {
        switch (sequence % 4) {
        case 0:
            return cuexis::audio::PlaybackState::Playing;
        case 1:
            return cuexis::audio::PlaybackState::Paused;
        case 2:
            return cuexis::audio::PlaybackState::Ended;
        default:
            return cuexis::audio::PlaybackState::Error;
        }
    };

    std::atomic<bool> start{false};
    std::atomic<bool> writerDone{false};
    std::atomic<bool> writerFailed{false};
    std::atomic<std::uint64_t> snapshotCount{0};
    std::atomic<std::uint64_t> incoherentCount{0};

    std::thread writer([&] {
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }

        for (std::uint64_t sequence = 1; sequence <= iterationCount; ++sequence) {
            const cuexis::audio::SourceClockSample sample{
                positionBaseMs + static_cast<double>(sequence), stateFor(sequence), sequence};
            if (!clock.submit(sample).has_value()) {
                writerFailed.store(true, std::memory_order_release);
                break;
            }
            if ((sequence & 0x3ffU) == 0) {
                std::this_thread::yield();
            }
        }
        writerDone.store(true, std::memory_order_release);
    });

    std::thread reader([&] {
        while (!start.load(std::memory_order_acquire)) {
            std::this_thread::yield();
        }

        std::uint32_t drainReads = 0;
        for (;;) {
            const auto sample = clock.snapshot();
            snapshotCount.fetch_add(1, std::memory_order_relaxed);

            if (sample.discontinuityId == 0) {
                if (sample.positionMs != 0.0 ||
                    sample.state != cuexis::audio::PlaybackState::Stopped) {
                    incoherentCount.fetch_add(1, std::memory_order_relaxed);
                }
            } else {
                const auto expectedPosition =
                    positionBaseMs + static_cast<double>(sample.discontinuityId);
                if (sample.positionMs != expectedPosition ||
                    sample.state != stateFor(sample.discontinuityId)) {
                    incoherentCount.fetch_add(1, std::memory_order_relaxed);
                }
            }

            if (writerDone.load(std::memory_order_acquire)) {
                if (++drainReads >= 10'000) {
                    break;
                }
            }
            if ((snapshotCount.load(std::memory_order_relaxed) & 0x3ffU) == 0) {
                std::this_thread::yield();
            }
        }
    });

    start.store(true, std::memory_order_release);
    writer.join();
    reader.join();

    INFO("snapshots=" << snapshotCount.load(std::memory_order_relaxed)
                      << ", incoherent=" << incoherentCount.load(std::memory_order_relaxed));
    CHECK_FALSE(writerFailed.load(std::memory_order_acquire));
    CHECK(snapshotCount.load(std::memory_order_relaxed) > 0);
    CHECK(incoherentCount.load(std::memory_order_relaxed) == 0);
}
