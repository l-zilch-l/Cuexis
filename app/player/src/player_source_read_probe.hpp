#pragma once

// Test-only read probe for the Player source-resolution path. Only cuexis_player_control_tests
// defines CUEXIS_PLAYER_SOURCE_READ_PROBE, so the Player binary and every installed header are
// unchanged. Each increment marks one carrier open/parse the resolver is about to issue; asset
// blobs read later by content preparation and the gameplay configuration file are not counted.

#include <cstdint>

namespace cuexis::player {

enum class PlayerSourceReadKind : std::uint8_t {
    // A carrier read/parse counted for the aggregate only.
    Carrier,
    // The CXC gameplay package read used to select the entry branch.
    GameplayPackage,
    // A PlaybackSource file factory call (one logical carrier parse for that factory).
    SourceFactory,
    // A plain chart text read.
    ChartText,
    // A locked-entry reopen of the recorded Project or CXC carrier.
    LockedReopen,
};

struct PlayerSourceReadCounts final {
    // All source-resolution carrier reads in this process since the last reset.
    std::uint64_t carrierReads{};
    // How many of those reads were CXC gameplay package loads for entry selection.
    std::uint64_t gameplayPackageLoads{};
    // How many were PlaybackSource file factory calls.
    std::uint64_t sourceFactoryCalls{};
    // How many were direct chart text reads.
    std::uint64_t chartTextReads{};
    // How many were locked-entry reopens (Reload/Retry recovery of the recorded source).
    std::uint64_t lockedReopens{};
};

// Runs after one gameplay-package read is counted. Tests use it to change the carrier between the
// preliminary selection read and the source-construction read that follows it.
using PlayerSourceReadObserver = void (*)(void*) noexcept;

void notePlayerSourceRead(PlayerSourceReadKind kind) noexcept;
void setPlayerSourceReadObserver(PlayerSourceReadObserver observer, void* context) noexcept;
void resetPlayerSourceReadCounts() noexcept;
[[nodiscard]] auto playerSourceReadCounts() noexcept -> PlayerSourceReadCounts;

} // namespace cuexis::player
