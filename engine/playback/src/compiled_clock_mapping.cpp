#include "compiled_clock_mapping.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <string_view>

namespace cuexis::playback::detail {
namespace {

// These checked arithmetic and D-21 rounding helpers mirror engine/playback/src/realtime_clock.cpp.
// They stay local so this private successor path never changes the installed RealtimeClock entry.
struct Rational final {
    std::int64_t numerator{0}, denominator{1};
};

auto invalid(std::string_view reason) -> core::Error {
    return core::Error{"host.rpa.clock_invalid", std::string{reason}};
}

auto magnitude(std::int64_t x) -> std::uint64_t {
    return x < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(x) : static_cast<std::uint64_t>(x);
}

auto checkedAdd(std::int64_t a, std::int64_t b) -> std::int64_t {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b))
        throw std::overflow_error{"clock sum"};
    return a + b;
}

auto checkedMultiply(std::int64_t a, std::int64_t b) -> std::int64_t {
    const bool negative = (a < 0) != (b < 0);
    const auto limit = static_cast<std::uint64_t>(INT64_MAX) + (negative ? 1U : 0U);
    const auto x = magnitude(a), y = magnitude(b);
    if (y && x > limit / y)
        throw std::overflow_error{"clock product"};
    const auto product = x * y;
    if (negative && product == (std::uint64_t{1} << 63))
        return INT64_MIN;
    return negative ? -static_cast<std::int64_t>(product) : static_cast<std::int64_t>(product);
}

auto normalize(Rational value) -> Rational {
    if (value.denominator <= 0)
        throw std::invalid_argument{"clock denominator"};
    const auto divisor =
        std::gcd(magnitude(value.numerator), static_cast<std::uint64_t>(value.denominator));
    return {value.numerator / static_cast<std::int64_t>(divisor),
            value.denominator / static_cast<std::int64_t>(divisor)};
}

auto add(Rational a, Rational b) -> Rational {
    a = normalize(a);
    b = normalize(b);
    const auto divisor = std::gcd(a.denominator, b.denominator);
    return normalize({checkedAdd(checkedMultiply(a.numerator, b.denominator / divisor),
                                 checkedMultiply(b.numerator, a.denominator / divisor)),
                      checkedMultiply(a.denominator, b.denominator / divisor)});
}

auto negate(Rational value) -> Rational {
    value = normalize(value);
    if (value.numerator == INT64_MIN)
        throw std::overflow_error{"clock negate"};
    return {-value.numerator, value.denominator};
}

auto multiply(Rational a, Rational b) -> Rational {
    a = normalize(a);
    b = normalize(b);
    const auto g = std::gcd(magnitude(a.numerator), static_cast<std::uint64_t>(b.denominator));
    const auto h = std::gcd(magnitude(b.numerator), static_cast<std::uint64_t>(a.denominator));
    return normalize({checkedMultiply(a.numerator / static_cast<std::int64_t>(g),
                                      b.numerator / static_cast<std::int64_t>(h)),
                      checkedMultiply(a.denominator / static_cast<std::int64_t>(h),
                                      b.denominator / static_cast<std::int64_t>(g))});
}

// Nearest integer with ties to even, independent of the current floating-point rounding mode.
auto rounded(Rational value) -> std::int64_t {
    value = normalize(value);
    const auto quotient = value.numerator / value.denominator;
    const auto remainder = magnitude(value.numerator % value.denominator);
    const auto denominator = static_cast<std::uint64_t>(value.denominator);
    const bool increment = remainder > denominator - remainder ||
                           (remainder == denominator - remainder && quotient % 2 != 0);
    return increment ? checkedAdd(quotient, value.numerator < 0 ? -1 : 1) : quotient;
}

auto elapsed(std::int64_t query, std::int64_t sample) -> std::int64_t {
    if (query < sample)
        throw std::invalid_argument{"clock elapsed"};
    if (sample < 0 && query > INT64_MAX + sample)
        throw std::overflow_error{"clock elapsed"};
    return query - sample;
}

// Source-equivalent frame position converted to rational microseconds at its own rate.
auto position(const ClockFramePosition& framePosition) -> Rational {
    if (framePosition.frame < 0 || framePosition.rate <= 0)
        throw std::invalid_argument{"clock frame domain"};
    return multiply({framePosition.frame, framePosition.rate}, {1000000, 1});
}

auto nonNegative(Rational value) -> Rational {
    return value.numerator < 0 ? Rational{0, 1} : value;
}

} // namespace

auto sampleCompiledClock(const PreparedClockMapping& mapping, RunKey run,
                         const ClockObservation& observation, std::int64_t queryMonotonicUs)
    -> core::Result<ClockTicks> try {
    if (!(run == mapping.run))
        return core::unexpected(invalid("run mismatch"));
    if (mapping.preparedIdentity.empty() || mapping.timebaseIdentity.empty() ||
        mapping.calibrationIdentity.empty())
        return core::unexpected(invalid("mapping identity incomplete"));
    if (!observation.presented)
        return core::unexpected(invalid("observation position missing"));
    if (observation.quality == ClockQuality::Unknown)
        return core::unexpected(invalid("observation quality unknown"));
    if (observation.errorBoundUs < 0)
        return core::unexpected(invalid("observation error bound invalid"));
    if (observation.underrun || observation.deviceChanged || observation.rateChanged)
        return core::unexpected(invalid("observation not usable"));
    if (observation.playback == ClockPlaybackState::Failed)
        return core::unexpected(invalid("observation playback failed"));
    if (observation.validUntilMonotonicUs < observation.sampleMonotonicUs)
        return core::unexpected(invalid("observation validity window invalid"));
    if (queryMonotonicUs < observation.sampleMonotonicUs ||
        queryMonotonicUs > observation.validUntilMonotonicUs)
        return core::unexpected(invalid("query outside observation window"));

    auto p = position(*observation.presented);
    if (observation.playback == ClockPlaybackState::Playing) {
        // Playing extrapolates the source-equivalent position by the query elapsed time 1:1.
        p = add(p, {elapsed(queryMonotonicUs, observation.sampleMonotonicUs), 1});
    }
    // Paused and EndOfStream keep the frozen position; no elapsed time is accumulated.

    const auto correction = Rational{mapping.deviceCorrectionUs, 1};
    auto c = mapping.basis == PositionBasis::raw ? nonNegative(add(p, negate(correction))) : p;
    const auto logical = add(c, negate(Rational{mapping.chartOffsetUs, 1}));

    ClockTicks ticks{};
    ticks.observationTick = rounded(add(logical, negate(Rational{mapping.inputCompensationUs, 1})));
    ticks.horizon = rounded(logical);
    ticks.presentationTick = rounded(add(logical, Rational{mapping.displayLeadUs, 1}));
    ticks.segment = observation.segment;
    ticks.publicationSequence = observation.publicationSequence;
    ticks.errorBoundUs = observation.errorBoundUs;
    return ticks;
} catch (const std::exception&) {
    return core::unexpected(invalid("clock arithmetic rejected"));
} catch (...) {
    return core::unexpected(invalid("clock arithmetic rejected"));
}

} // namespace cuexis::playback::detail
