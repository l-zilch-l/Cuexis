#pragma once

// Private checked arithmetic shared by runtime profile validation and the legacy author mapper.
#include <cuexis/judgement/timebase.hpp>

#include <cassert>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace cuexis::judgement::timebase_detail {

constexpr std::int64_t kInt64Min = std::numeric_limits<std::int64_t>::min();
constexpr std::int64_t kInt64Max = std::numeric_limits<std::int64_t>::max();

//  |value| as an unsigned magnitude. Safe for INT64_MIN, whose magnitude needs the unsigned range.
[[nodiscard]] constexpr auto magnitude(std::int64_t value) noexcept -> std::uint64_t {
    return value < 0 ? (~static_cast<std::uint64_t>(value) + 1U)
                     : static_cast<std::uint64_t>(value);
}

[[nodiscard]] constexpr auto gcd(std::uint64_t left, std::uint64_t right) noexcept
    -> std::uint64_t {
    while (right != 0U) {
        const std::uint64_t remainder = left % right;
        left = right;
        right = remainder;
    }
    return left;
}

//  ---------------------------------------------------------------------------------------------
//  Checked signed 64-bit integer arithmetic
//  ---------------------------------------------------------------------------------------------

//  left * right, or nullopt when the exact product is not representable.
[[nodiscard]] constexpr auto checkedMultiply(std::int64_t left, std::int64_t right) noexcept
    -> std::optional<std::int64_t> {
    if (left == 0 || right == 0) {
        return std::int64_t{0};
    }
    const bool negative = (left < 0) != (right < 0);
    const std::uint64_t limit = negative ? static_cast<std::uint64_t>(kInt64Max) + 1U
                                         : static_cast<std::uint64_t>(kInt64Max);
    const std::uint64_t leftMagnitude = magnitude(left);
    const std::uint64_t rightMagnitude = magnitude(right);
    if (leftMagnitude > limit / rightMagnitude) {
        return std::nullopt;
    }
    const std::uint64_t product = leftMagnitude * rightMagnitude;
    if (!negative) {
        return static_cast<std::int64_t>(product);
    }
    if (product == static_cast<std::uint64_t>(kInt64Max) + 1U) {
        return kInt64Min;
    }
    return -static_cast<std::int64_t>(product);
}

//  left + right, or nullopt when the exact sum is not representable.
[[nodiscard]] constexpr auto checkedAdd(std::int64_t left, std::int64_t right) noexcept
    -> std::optional<std::int64_t> {
    if (right > 0 && left > kInt64Max - right) {
        return std::nullopt;
    }
    if (right < 0 && left < kInt64Min - right) {
        return std::nullopt;
    }
    return left + right;
}

//  ---------------------------------------------------------------------------------------------
//  Internal exact rational
//  ---------------------------------------------------------------------------------------------
//
//  Always reduced (gcd == 1) with a strictly positive denominator. Reduction is what keeps the
//  intermediate operands small and what makes value equality a memberwise comparison, so the
//  mapper never depends on a cross product that could itself overflow.

struct Rational final {
    std::int64_t numerator{0};
    std::int64_t denominator{1};
};

//  Reduces and canonicalises. nullopt when the pair is not a representable exact rational: a zero
//  or INT64_MIN denominator, or an INT64_MIN numerator whose magnitude has no signed 64-bit form.
[[nodiscard]] inline auto normalize(std::int64_t numerator, std::int64_t denominator)
    -> std::optional<Rational> {
    if (denominator == 0 || denominator == kInt64Min || numerator == kInt64Min) {
        return std::nullopt;
    }
    if (denominator < 0) {
        numerator = -numerator;
        denominator = -denominator;
    }
    if (numerator == 0) {
        return Rational{0, 1};
    }
    const auto divisor = static_cast<std::int64_t>(
        gcd(magnitude(numerator), static_cast<std::uint64_t>(denominator)));
    return Rational{numerator / divisor, denominator / divisor};
}

//  Three-way comparison without a cross product that could overflow: both sides are scaled to the
//  least common denominator first. nullopt when even that product is not representable, which is
//  the same stable rejection as any other range failure.
[[nodiscard]] inline auto compare(Rational left, Rational right) -> std::optional<int> {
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
    if (*leftTerm < *rightTerm) {
        return -1;
    }
    if (*leftTerm > *rightTerm) {
        return 1;
    }
    return 0;
}

[[nodiscard]] constexpr auto rationalOf(RationalBeat value) noexcept -> Rational {
    return Rational{value.numerator(), value.denominator()};
}

[[nodiscard]] constexpr auto rationalOf(RationalDuration value) noexcept -> Rational {
    return Rational{value.numerator(), value.denominator()};
}

[[nodiscard]] auto tickOverflowError(std::string_view path) -> core::Error;
[[nodiscard]] auto validateProfile(const TimebaseProfile& profile) -> core::Result<void>;

} // namespace cuexis::judgement::timebase_detail
