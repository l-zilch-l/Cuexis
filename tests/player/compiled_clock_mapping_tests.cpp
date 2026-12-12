#include "compiled_clock_mapping.hpp"

#include <catch2/catch_test_macros.hpp>

#include <iterator>

#include <chrono>
#include <cstdint>
#include <limits>
#include <string>

namespace {

using cuexis::playback::ClockFramePosition;
using cuexis::playback::ClockObservation;
using cuexis::playback::ClockPlaybackState;
using cuexis::playback::ClockQuality;
using cuexis::playback::ClockTicks;
using cuexis::playback::detail::PositionBasis;
using cuexis::playback::detail::PreparedClockMapping;
using cuexis::playback::detail::RunKey;
using cuexis::playback::detail::sampleCompiledClock;

[[nodiscard]] auto mapping(PositionBasis basis = PositionBasis::raw, std::int64_t correction = 3000,
                           std::int64_t chartOffset = 20000, std::int64_t compensation = 200,
                           std::int64_t displayLead = 300) -> PreparedClockMapping {
    PreparedClockMapping value{};
    value.run = RunKey{7, 2};
    value.preparedIdentity = "prepared.rr-clock";
    value.timebaseIdentity = "timebase.rr-clock";
    value.calibrationIdentity = "calibration.rr-clock";
    value.chartOffsetUs = chartOffset;
    value.deviceCorrectionUs = correction;
    value.inputCompensationUs = compensation;
    value.displayLeadUs = displayLead;
    value.basis = basis;
    return value;
}

// One frame at a 1 MHz rate is one rational microsecond, so the CLK vectors can name raw positions
// directly. Playing observations add the query elapsed time 1:1.
[[nodiscard]] auto observation(std::int64_t rawMicroseconds,
                               ClockPlaybackState state = ClockPlaybackState::Playing,
                               std::int64_t validUntil = 1'000'000) -> ClockObservation {
    ClockObservation value{};
    value.monotonicDomain = "rr.compiled-clock";
    value.segment = 3;
    value.publicationSequence = 11;
    value.sampleMonotonicUs = 0;
    value.validUntilMonotonicUs = validUntil;
    value.errorBoundUs = 25;
    value.source = ClockFramePosition{rawMicroseconds, 1'000'000};
    value.presented = ClockFramePosition{rawMicroseconds, 1'000'000};
    value.playback = state;
    value.quality = ClockQuality::Exact;
    return value;
}

[[nodiscard]] auto ticks(const PreparedClockMapping& configured, const ClockObservation& observed,
                         std::int64_t query = 0) -> ClockTicks {
    const auto sampled = sampleCompiledClock(configured, configured.run, observed, query);
    REQUIRE(sampled);
    return *sampled;
}

} // namespace

TEST_CASE("CLK-01 raw correction clamps at zero and chart offset moves the logical position",
          "[player][compiled-clock][clk-01]") {
    const auto configured = mapping();
    // raw 0/2999 clamp to c=0; 3000 is exactly zero after correction; 3001 and 4000 keep 1/1000 us.
    const std::int64_t expectedLogical[] = {-20000, -20000, -20000, -19999, -19000};
    const std::int64_t raws[] = {0, 2999, 3000, 3001, 4000};
    for (std::size_t index = 0; index < std::size(raws); ++index) {
        const auto sampled = ticks(configured, observation(raws[index]));
        CHECK(sampled.horizon == expectedLogical[index]);
        CHECK(sampled.observationTick == expectedLogical[index] - 200);
        CHECK(sampled.presentationTick == expectedLogical[index] + 300);
        CHECK(sampled.segment == 3);
        CHECK(sampled.publicationSequence == 11);
        CHECK(sampled.errorBoundUs == 25);
    }
}

TEST_CASE("CLK-01 observation, horizon and presentation apply I and D separately",
          "[player][compiled-clock][clk-01]") {
    const auto configured = mapping(PositionBasis::raw, 3000, 20000, 200, 300);
    // raw 3500 - correction 3000 - chart offset 20000 = L -19500.
    const auto sampled = ticks(configured, observation(3500));
    CHECK(sampled.horizon == -19500);
    CHECK(sampled.observationTick == -19700);
    CHECK(sampled.presentationTick == -19200);
}

TEST_CASE("CLK-01 a negative chart offset starts the source at a positive logical position",
          "[player][compiled-clock][clk-01]") {
    const auto configured = mapping(PositionBasis::raw, 0, -20000, 0, 0);
    const auto sampled = ticks(configured, observation(0));
    CHECK(sampled.horizon == 20000);
    CHECK(sampled.observationTick == 20000);
    CHECK(sampled.presentationTick == 20000);
}

TEST_CASE("CLK-01 an already corrected position equals the raw uncorrected anchor",
          "[player][compiled-clock][clk-01]") {
    // raw 5000 with correction 3000 and corrected position 2000 must agree outside the clamp.
    const auto raw = mapping(PositionBasis::raw);
    const auto corrected = mapping(PositionBasis::alreadyCorrected);
    CHECK(ticks(raw, observation(5000)).horizon == ticks(corrected, observation(2000)).horizon);
    CHECK(ticks(raw, observation(5000)).observationTick ==
          ticks(corrected, observation(2000)).observationTick);
    CHECK(ticks(raw, observation(5000)).presentationTick ==
          ticks(corrected, observation(2000)).presentationTick);
}

TEST_CASE("CLK-03 an EOF anchor converts to the compiled logical position without elapsed time",
          "[player][compiled-clock][clk-03]") {
    const auto configured = mapping(PositionBasis::raw, 3000, 20000, 5, 0);
    // raw EOF 523000 - correction 3000 - chart offset 20000 = L0 500000.
    const auto eof =
        ticks(configured, observation(523000, ClockPlaybackState::EndOfStream), 900'000);
    CHECK(eof.horizon == 500000);
    CHECK(eof.observationTick == 499995);
    // Paused keeps the same frozen position regardless of a later query.
    const auto paused = ticks(configured, observation(523000, ClockPlaybackState::Paused), 900'000);
    CHECK(paused.horizon == eof.horizon);
    CHECK(paused.observationTick == eof.observationTick);
}

TEST_CASE("CLK-01 stale, foreign, unusable and out-of-window samples are rejected",
          "[player][compiled-clock][clk-01]") {
    const auto configured = mapping();
    const auto sample = observation(3500);

    SECTION("a different run is rejected") {
        const auto result = sampleCompiledClock(configured, RunKey{7, 3}, sample, 0);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "host.rpa.clock_invalid");
    }
    SECTION("a query outside the validity window is rejected") {
        const auto result = sampleCompiledClock(configured, configured.run, sample, 1'000'001);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "host.rpa.clock_invalid");
    }
    SECTION("device and rate changes are rejected") {
        auto changed = sample;
        changed.deviceChanged = true;
        REQUIRE_FALSE(sampleCompiledClock(configured, configured.run, changed, 0));
        changed = sample;
        changed.rateChanged = true;
        REQUIRE_FALSE(sampleCompiledClock(configured, configured.run, changed, 0));
        changed = sample;
        changed.underrun = true;
        REQUIRE_FALSE(sampleCompiledClock(configured, configured.run, changed, 0));
    }
    SECTION("a missing position or zero rate is rejected") {
        auto missing = sample;
        missing.presented.reset();
        REQUIRE_FALSE(sampleCompiledClock(configured, configured.run, missing, 0));
        auto zeroRate = sample;
        zeroRate.presented = ClockFramePosition{10, 0};
        REQUIRE_FALSE(sampleCompiledClock(configured, configured.run, zeroRate, 0));
    }
    SECTION("incomplete mapping identities are rejected") {
        auto incomplete = configured;
        incomplete.calibrationIdentity.clear();
        REQUIRE_FALSE(sampleCompiledClock(incomplete, incomplete.run, sample, 0));
    }
}
