#include "compiled_clock_mapping.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cuexis/playback/realtime_clock.hpp>

#include <iterator>

#include <chrono>
#include <cstdint>
#include <limits>
#include <string>

namespace {

using cuexis::playback::ClockFramePosition;
using cuexis::playback::ClockMappingConfiguration;
using cuexis::playback::ClockObservation;
using cuexis::playback::ClockPlaybackState;
using cuexis::playback::ClockQuality;
using cuexis::playback::ClockTicks;
using cuexis::playback::RealtimeClock;
using cuexis::playback::SchedulingProfile;
using cuexis::playback::TailProfile;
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

TEST_CASE("CLK-01 a playing raw anchor adds active elapsed one to one",
          "[player][compiled-clock][clk-01]") {
    const auto configured = mapping(PositionBasis::raw, 3000, 20000, 200, 300);
    // raw anchor 2000 plus 1500 us of active time: p=3500, c=500, L=-19500. The contract vector
    // names the anchor and elapsed separately, so this exercises the playing branch itself.
    const auto sampled = ticks(configured, observation(2000), 1500);
    CHECK(sampled.horizon == -19500);
    CHECK(sampled.observationTick == -19700);
    CHECK(sampled.presentationTick == -19200);
    // Paused and EndOfStream keep the frozen anchor: the same later query adds no elapsed time.
    for (const auto state : {ClockPlaybackState::Paused, ClockPlaybackState::EndOfStream}) {
        const auto frozen = ticks(configured, observation(2000, state), 1500);
        CHECK(frozen.horizon == -20000);
        CHECK(frozen.observationTick == -20200);
        CHECK(frozen.presentationTick == -19700);
    }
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

TEST_CASE("CLK-03 an EOF tail adds active monotonic elapsed and freezes at its terminal",
          "[player][compiled-clock][clk-03]") {
    // The compiled mapping converts raw EOF 523000 with correction 3000 and chart offset 20000 to
    // L0=500000 (test above). The tail clock below receives that corrected presented position
    // (520000) and the same offset (20000); D=700000, W=15 and I=5 build its terminal.
    const auto makeClock = [] {
        const SchedulingProfile profile{1'000'000, 100, 64, "", true};
        const ClockMappingConfiguration config{{20000, 1}, {5, 1}, {0, 1}, {1, 1}};
        auto clock = RealtimeClock::create(profile, config, "rr.compiled-clock", 1);
        REQUIRE(clock);
        return std::move(*clock);
    };
    const auto eof = [] {
        ClockObservation value{};
        value.monotonicDomain = "rr.compiled-clock";
        value.segment = 1;
        value.publicationSequence = 1;
        value.sampleMonotonicUs = 0;
        value.validUntilMonotonicUs = 1'000'000;
        value.errorBoundUs = 25;
        value.presented = ClockFramePosition{520000, 1'000'000};
        value.playback = ClockPlaybackState::EndOfStream;
        value.quality = ClockQuality::Exact;
        return value;
    }();

    SECTION("the terminal is D plus W and active elapsed reaches it one to one") {
        auto clock = makeClock();
        const auto transition =
            clock.startTail(eof, 0, 2, TailProfile{{1, 1}, 5, 100, "", true}, 700000, 15);
        REQUIRE(transition);
        CHECK(transition->terminalHorizon == 700015);
        CHECK(transition->inputDeadline == 5);
        CHECK(transition->lastTimer == 700000);
        CHECK(transition->closeThreshold == 15);
        // elapsed=199999 -> H=699999, still before the terminal; elapsed=200015 -> H=700015 with
        // observation=700010 after subtracting I=5.
        const auto almost = clock.sampleTail(199999);
        REQUIRE(almost);
        CHECK(almost->horizon == 699999);
        CHECK(almost->observationTick == 699994);
        const auto reached = clock.sampleTail(200015);
        REQUIRE(reached);
        CHECK(reached->horizon == 700015);
        CHECK(reached->observationTick == 700010);
        const auto past = clock.sampleTail(300000);
        REQUIRE(past);
        CHECK(past->horizon == 700015);
    }

    SECTION("a paused tail does not accumulate wall time and resumes continuously") {
        auto clock = makeClock();
        REQUIRE(clock.startTail(eof, 0, 2, TailProfile{{1, 1}, 5, 100, "", true}, 700000, 15));
        REQUIRE(clock.sampleTail(199999));
        REQUIRE(clock.pauseTail(199999));
        REQUIRE_FALSE(clock.sampleTail(300000));
        const auto frozen = clock.pausedTailTicks();
        REQUIRE(frozen);
        CHECK(frozen->horizon == 699999);
        REQUIRE(clock.resumeTail(300000, 3));
        const auto resumed = clock.sampleTail(300000);
        REQUIRE(resumed);
        CHECK(resumed->horizon == 699999);
        const auto advanced = clock.sampleTail(300001);
        REQUIRE(advanced);
        CHECK(advanced->horizon == 700000);
    }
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
    SECTION("the validity window edge is inclusive and a pre-sample query is rejected") {
        // A frozen anchor keeps the edge check independent of the playing extrapolation.
        const auto frozen = observation(3500, ClockPlaybackState::Paused);
        const auto atEdge =
            sampleCompiledClock(configured, configured.run, frozen, frozen.validUntilMonotonicUs);
        REQUIRE(atEdge);
        CHECK(atEdge->horizon == -19500);
        const auto before = sampleCompiledClock(configured, configured.run, frozen, -1);
        REQUIRE_FALSE(before);
        CHECK(before.error().code() == "host.rpa.clock_invalid");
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
    SECTION("every mapping identity is required") {
        for (const auto member :
             {&PreparedClockMapping::preparedIdentity, &PreparedClockMapping::timebaseIdentity,
              &PreparedClockMapping::calibrationIdentity}) {
            auto incomplete = configured;
            (incomplete.*member).clear();
            REQUIRE_FALSE(sampleCompiledClock(incomplete, incomplete.run, sample, 0));
        }
    }
}
