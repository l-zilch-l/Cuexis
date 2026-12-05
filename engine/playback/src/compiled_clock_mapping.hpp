#pragma once

// Private successor clock mapping for the v3 compiled-clock path. The legacy RealtimeClock entry
// keeps its own installed semantics; this helper is build-only and is consumed by the Playback
// realtime transaction once the compiled timing is available.
//
// Contract: docs/stage_plans/active/stage-07-rr/contracts/runtime-timing.md
//   p   = presented source-equivalent position in rational microseconds (playing: + elapsed 1:1)
//   c   = raw ? max(0, p - deviceCorrectionUs) : p
//   L   = c - chartOffsetUs
//   horizon = R(L), observationTick = R(L - inputCompensationUs),
//   presentationTick = R(L + displayLeadUs)
// R() is the D-21 nearest-integer rounding with ties to even.

#include <cuexis/core/result.hpp>
#include <cuexis/playback/realtime_clock.hpp>

#include <cstdint>
#include <string>

namespace cuexis::playback::detail {

// The identity of one run: the execution scope and the retry epoch, mirroring the owning runtime
// and experimental values without exposing either type here. This private helper never defines a
// second gameplay/settlement value.
struct RunKey final {
    std::uint64_t sessionScope{0}, runEpoch{0};
    friend auto operator==(RunKey, RunKey) noexcept -> bool = default;
};

enum class PositionBasis : std::uint8_t { raw = 0, alreadyCorrected = 1 };

struct PreparedClockMapping final {
    RunKey run{};
    // Bound at prepare/enable time; empty identities are a rejected mapping, never a default.
    std::string preparedIdentity, timebaseIdentity, calibrationIdentity;
    // Copied verbatim from the compiled timing/product; the helper never recomputes offsets.
    std::int64_t chartOffsetUs{0};
    std::int64_t deviceCorrectionUs{0};
    std::int64_t inputCompensationUs{0};
    std::int64_t displayLeadUs{0};
    PositionBasis basis{PositionBasis::raw};
};

// Pure, allocation-free sampling of one validated observation. The caller supplied the observation
// through the existing RealtimeClock validation (domain/segment, sequence, budget, validity); this
// helper still rejects a mismatched run, an unusable observation and an out-of-window query, and
// reports stable clock errors instead of throwing.
[[nodiscard]] auto sampleCompiledClock(const PreparedClockMapping& mapping, RunKey run,
                                       const ClockObservation& observation,
                                       std::int64_t queryMonotonicUs) -> core::Result<ClockTicks>;

} // namespace cuexis::playback::detail
