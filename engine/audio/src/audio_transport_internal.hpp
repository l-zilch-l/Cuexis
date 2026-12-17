#pragma once

// Private, non-installed helpers for HostClock's bounded snapshot retry path.

#include <cuexis/audio/audio_transport.hpp>

#include <cstdint>

namespace cuexis::audio::detail {

struct HostClockSnapshotRead final {
    SourceClockSample sample{};
    std::uint64_t publication{};
    bool valid{};
};

struct HostClockSnapshotCache final {
    const void* owner{};
    std::uint64_t publication{};
    SourceClockSample sample{};
};

// Only reuse a cached sample for the last completed publication seen on entry. The caller
// supplies the even stamp preceding an in-progress write, including zero for a new clock.
template <class ReadOnce>
auto readHostClockSnapshot(HostClockSnapshotCache& cache, const void* owner,
                           std::uint64_t publication, ReadOnce&& readOnce) noexcept
    -> SourceClockSample {
    if (cache.owner != owner || cache.publication != publication) {
        cache.owner = owner;
        cache.publication = publication;
        cache.sample = {};
    }

    constexpr std::uint32_t maxAttempts = 8;
    for (std::uint32_t attempt = 0; attempt < maxAttempts; ++attempt) {
        auto read = readOnce();
        if (read.valid) {
            cache.publication = read.publication;
            cache.sample = read.sample;
            return read.sample;
        }
    }
    return cache.sample;
}

} // namespace cuexis::audio::detail
