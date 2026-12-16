// Legacy interval Stops differ from point Stops in the shared Chart timing map.
// Keep the exact profile integral here, outside the running Judgement archive.
//
//    1. Nothing approximates. A beat, a tempo and a stop duration are exact rationals, and the
//       mapping is the exact accumulated tick time from the origin beat to the mapped beat: the
//       integral of the tempo rate outside the stop intervals, plus each stop's declared duration
//       added once at that stop's end beat. No float, no double and no host math library take part.
//
//    2. Everything that does not fit is a stable rejection. Exact rationals are carried as a
//       reduced pair of signed 64-bit integers, and every add, subtract, multiply, divide and
//       compare is checked. A value that would leave that representation is reported as a
//       budget_exceeded failure instead of being saturated, truncated or allowed to reach undefined
//       behaviour. There is deliberately no wider-integer shim: a portable 128-bit helper would add
//       a temporary integer typedef to a batch whose frozen contract is "signed 64 bit, reject on
//       overflow".
//
//    3. No exception crosses this boundary. Every failure path returns core::Result with an owning
//       diagnostic, and no function that builds one is noexcept.

#include <cuexis/judgement/compile/legacy_beat_mapping.hpp>

#include "source_codes.hpp"
#include "timebase_detail.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace cuexis::judgement {
using namespace timebase_detail;
namespace {

[[nodiscard]] auto add(Rational left, Rational right) -> std::optional<Rational> {
    const auto common =
        static_cast<std::int64_t>(gcd(static_cast<std::uint64_t>(left.denominator),
                                      static_cast<std::uint64_t>(right.denominator)));
    const std::int64_t leftScale = right.denominator / common;
    const std::int64_t rightScale = left.denominator / common;
    const auto leftTerm = checkedMultiply(left.numerator, leftScale);
    const auto rightTerm = checkedMultiply(right.numerator, rightScale);
    if (!leftTerm.has_value() || !rightTerm.has_value()) {
        return std::nullopt;
    }
    const auto sum = checkedAdd(*leftTerm, *rightTerm);
    const auto denominator = checkedMultiply(left.denominator, leftScale);
    if (!sum.has_value() || !denominator.has_value()) {
        return std::nullopt;
    }
    return normalize(*sum, *denominator);
}

[[nodiscard]] auto subtract(Rational left, Rational right) -> std::optional<Rational> {
    if (right.numerator == kInt64Min) {
        return std::nullopt;
    }
    right.numerator = -right.numerator;
    return add(left, right);
}

//  Cross-cancels before multiplying so that a product of two reduced rationals stays as small as
//  the exact result allows.
[[nodiscard]] auto multiply(Rational left, Rational right) -> std::optional<Rational> {
    if (left.numerator == 0 || right.numerator == 0) {
        return Rational{0, 1};
    }
    const auto leftCancel = static_cast<std::int64_t>(
        gcd(magnitude(left.numerator), static_cast<std::uint64_t>(right.denominator)));
    left.numerator /= leftCancel;
    right.denominator /= leftCancel;
    const auto rightCancel = static_cast<std::int64_t>(
        gcd(magnitude(right.numerator), static_cast<std::uint64_t>(left.denominator)));
    right.numerator /= rightCancel;
    left.denominator /= rightCancel;
    const auto numerator = checkedMultiply(left.numerator, right.numerator);
    const auto denominator = checkedMultiply(left.denominator, right.denominator);
    if (!numerator.has_value() || !denominator.has_value()) {
        return std::nullopt;
    }
    return normalize(*numerator, *denominator);
}

//  Rounds an exact rational to the nearest integer, ties to the even side, symmetrically for
//  negative values (Spec 3.7.2 item 2). nullopt when the rounded value is not representable.
//
//  No intermediate can overflow: the remainder is in [0, denominator), the denominator is at most
//  INT64_MAX, and the tie test is therefore done in the unsigned 64-bit range where 2 * remainder
//  always fits.
//
//  The two range guards are defence rather than reachable code. A reduced rational never carries an
//  INT64_MIN numerator and always has a positive denominator, so |value| <= INT64_MAX, and rounding
//  a value in [-INT64_MAX, INT64_MAX] to the nearest integer stays inside that range. They are kept
//  because a future change to the representation must not silently become undefined behaviour here.
[[nodiscard]] auto roundHalfToEven(Rational value) -> std::optional<std::int64_t> {
    std::int64_t quotient = value.numerator / value.denominator;
    std::int64_t remainder = value.numerator % value.denominator;
    if (remainder < 0) {
        if (quotient == kInt64Min) {
            return std::nullopt;
        }
        --quotient;
        remainder += value.denominator;
    }
    const std::uint64_t twice = static_cast<std::uint64_t>(remainder) * 2U;
    const auto denominator = static_cast<std::uint64_t>(value.denominator);
    if (twice < denominator) {
        return quotient;
    }
    if (twice > denominator) {
        if (quotient == kInt64Max) {
            return std::nullopt;
        }
        return quotient + 1;
    }
    if (quotient % 2 == 0) {
        return quotient;
    }
    if (quotient == kInt64Max) {
        return std::nullopt;
    }
    return quotient + 1;
}

//  ---------------------------------------------------------------------------------------------
//  The exact mapping
//  ---------------------------------------------------------------------------------------------

//  The tick rate in effect at `beat` outside every stop interval: initialTempo before the first
//  declared section, then the last section whose startBeat is not after `beat`.
[[nodiscard]] auto tempoRateAt(const TimebaseProfile& profile, Rational beat)
    -> std::optional<Rational> {
    Rational rate = rationalOf(*profile.initialTempo);
    for (const TempoSection& section : profile.tempoSections) {
        const auto effective = compare(rationalOf(section.startBeat), beat);
        if (!effective.has_value()) {
            return std::nullopt;
        }
        if (*effective <= 0) {
            rate = rationalOf(section.durationPerBeat);
        }
    }
    return rate;
}

//  The stop jump that is completed strictly after `low` and at or before `high`: the sum of the
//  declared durations of every stop whose endBeat lies in (low, high]. This is the "add the
//  declared duration once, at endBeat" half of the model, expressed in the direction the caller
//  integrates: for a beat after the origin the interval is (origin, beat], and for a beat before
//  the origin it is (origin, beat] mirrored, that is (beat, origin]. Both spellings share the same
//  half-open convention, so an interval that merely starts inside a stop does not add anything yet
//  and an interval that reaches the stop's endBeat does.
//
//  A zero total means "no stop ends inside this interval", which is the common case.
[[nodiscard]] auto stopJumps(const TimebaseProfile& profile, Rational low, Rational high)
    -> std::optional<Rational> {
    Rational total{0, 1};
    for (const StopSection& section : profile.stopSections) {
        const Rational endBeat = rationalOf(section.endBeat);
        const auto afterLow = compare(endBeat, low);
        const auto atOrBeforeHigh = compare(endBeat, high);
        if (!afterLow.has_value() || !atOrBeforeHigh.has_value()) {
            return std::nullopt;
        }
        if (*afterLow > 0 && *atOrBeforeHigh <= 0) {
            const auto sum = add(total, rationalOf(section.duration));
            if (!sum.has_value()) {
                return std::nullopt;
            }
            total = *sum;
        }
    }
    return total;
}

//  The exact integral of the profile's tick rate from `low` to `high`, where low < high. Zero on an
//  empty interval. The rate function is piecewise constant with breakpoints at the tempo section
//  starts and the stop boundaries, and it is identically zero inside a stop interval: a stop
//  freezes the mapping instead of replacing the tempo with a slower internal rate. Its declared
//  duration is not part of this integral and is added by stopJumps at the stop's endBeat.
[[nodiscard]] auto integrateRate(const TimebaseProfile& profile, Rational low, Rational high)
    -> std::optional<Rational> {
    std::vector<Rational> cuts;
    cuts.push_back(low);
    cuts.push_back(high);
    for (const TempoSection& section : profile.tempoSections) {
        const Rational start = rationalOf(section.startBeat);
        const auto afterLow = compare(start, low);
        const auto beforeHigh = compare(start, high);
        if (!afterLow.has_value() || !beforeHigh.has_value()) {
            return std::nullopt;
        }
        if (*afterLow > 0 && *beforeHigh < 0) {
            cuts.push_back(start);
        }
    }
    for (const StopSection& section : profile.stopSections) {
        for (const Rational& boundary :
             {rationalOf(section.startBeat), rationalOf(section.endBeat)}) {
            const auto afterLow = compare(boundary, low);
            const auto beforeHigh = compare(boundary, high);
            if (!afterLow.has_value() || !beforeHigh.has_value()) {
                return std::nullopt;
            }
            if (*afterLow > 0 && *beforeHigh < 0) {
                cuts.push_back(boundary);
            }
        }
    }

    //  Insertion sort with explicit failure propagation: the cut count is chart-scale, and a
    //  comparator that cannot report a range failure would hide one.
    for (std::size_t index = 1; index < cuts.size(); ++index) {
        const Rational value = cuts[index];
        std::size_t position = index;
        while (position > 0) {
            const auto previous = compare(cuts[position - 1], value);
            if (!previous.has_value()) {
                return std::nullopt;
            }
            if (*previous <= 0) {
                break;
            }
            cuts[position] = cuts[position - 1];
            --position;
        }
        cuts[position] = value;
    }

    Rational total{0, 1};
    for (std::size_t index = 0; index + 1 < cuts.size(); ++index) {
        const Rational& from = cuts[index];
        const Rational& to = cuts[index + 1];
        const auto same = compare(from, to);
        if (!same.has_value()) {
            return std::nullopt;
        }
        if (*same == 0) {
            continue;
        }

        //  The cut set contains every stop boundary, so a segment is either wholly inside one stop
        //  or wholly outside every stop. Inside a stop the rate is exactly zero: the interval
        //  freezes the mapping, and its declared duration is the jump that stopJumps adds at the
        //  stop's endBeat rather than an internal rate.
        std::optional<Rational> rate;
        for (const StopSection& section : profile.stopSections) {
            const auto afterStart = compare(from, rationalOf(section.startBeat));
            const auto beforeEnd = compare(from, rationalOf(section.endBeat));
            if (!afterStart.has_value() || !beforeEnd.has_value()) {
                return std::nullopt;
            }
            if (*afterStart >= 0 && *beforeEnd < 0) {
                rate = Rational{0, 1};
                break;
            }
        }
        if (!rate.has_value()) {
            rate = tempoRateAt(profile, from);
        }
        if (!rate.has_value()) {
            return std::nullopt;
        }

        const auto length = subtract(to, from);
        if (!length.has_value()) {
            return std::nullopt;
        }
        const auto contribution = multiply(*length, *rate);
        if (!contribution.has_value()) {
            return std::nullopt;
        }
        const auto sum = add(total, *contribution);
        if (!sum.has_value()) {
            return std::nullopt;
        }
        total = *sum;
    }
    return total;
}

} // namespace

//  ---------------------------------------------------------------------------------------------
//  RationalBeat -> judgementTick
//  ---------------------------------------------------------------------------------------------

auto mapBeatToTick(const TimebaseProfile& profile, RationalBeat beat)
    -> core::Result<JudgementTick> {
    //  The mapper re-validates: a caller may reach it without validatePrepare, and a
    //  division by a zero scale or a zero tempo must be a stable rejection, not undefined
    //  behaviour.
    const auto profileStatus = validateProfile(profile);
    if (!profileStatus.has_value()) {
        return core::unexpected(profileStatus.error());
    }

    const Rational origin = rationalOf(profile.originBeat);
    const Rational target = rationalOf(beat);

    const auto order = compare(origin, target);
    if (!order.has_value()) {
        return core::unexpected(tickOverflowError(codes::kBeatPath));
    }
    if (*order == 0) {
        return JudgementTick{Tick{0}};
    }

    //  Beats before the origin accumulate in the opposite direction, so the whole accumulated value
    //  is negated once instead of taking a separate rounding path. The stop jumps use the same
    //  half-open direction: (origin, beat] forwards, (beat, origin] backwards. That direction
    //  cannot be mirrored, so a mirrored stop configuration is not necessarily odd-symmetric.
    const bool negated = *order > 0;
    const Rational low = negated ? target : origin;
    const Rational high = negated ? origin : target;

    const auto integral = integrateRate(profile, low, high);
    if (!integral.has_value()) {
        return core::unexpected(tickOverflowError(codes::kBeatPath));
    }
    //  The stop durations that end inside the interval are added once, in the exact domain, before
    //  the single rounding step below. Adding them after rounding would be a second rounding path
    //  and would not satisfy tick(endBeat) = tick(startBeat) + duration exactly.
    const auto jumps = stopJumps(profile, low, high);
    if (!jumps.has_value()) {
        return core::unexpected(tickOverflowError(codes::kBeatPath));
    }
    const auto accumulated = add(*integral, *jumps);
    if (!accumulated.has_value()) {
        return core::unexpected(tickOverflowError(codes::kBeatPath));
    }

    //  The accumulated time is non-negative, so negating its numerator cannot overflow, and the
    //  rounded value is negated in the exact domain before the range check: -2^63 is representable
    //  even though +2^63 is not, and rounding first would lose that.
    Rational signedValue = *accumulated;
    if (negated) {
        signedValue.numerator = -signedValue.numerator;
    }
    const auto rounded = roundHalfToEven(signedValue);
    if (!rounded.has_value()) {
        return core::unexpected(tickOverflowError(codes::kBeatPath));
    }
    return JudgementTick{Tick{*rounded}};
}

} // namespace cuexis::judgement
