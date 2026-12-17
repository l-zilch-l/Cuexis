// Runtime ticks, legacy profile validation, same-tick ordering and commit windows.

#include <cuexis/judgement/timebase.hpp>

#include "source_codes.hpp"
#include "timebase_detail.hpp"

#include <cuexis/judgement/diagnostic.hpp>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string_view>
#include <vector>

namespace cuexis::judgement {
using namespace timebase_detail;
namespace {

//  left - right, or nullopt when the exact difference is not representable. INT64_MIN - INT64_MIN
//  is 0 and INT64_MIN - 0 is INT64_MIN: both are representable and neither is rejected. Rejecting
//  them would report a range failure for a value that is inside the frozen range.
[[nodiscard]] constexpr auto checkedSubtract(std::int64_t left, std::int64_t right) noexcept
    -> std::optional<std::int64_t> {
    if (right == kInt64Min) {
        if (left >= 0) {
            return std::nullopt;
        }
        //  left + 2^63, representable because left <= -1.
        return static_cast<std::int64_t>(left + kInt64Max) + 1;
    }
    return checkedAdd(left, -right);
}

//  ---------------------------------------------------------------------------------------------
//  Diagnostics
//  ---------------------------------------------------------------------------------------------

[[nodiscard]] auto rejection(std::string_view code, std::string_view category,
                             std::string_view summary, std::string_view path) -> core::Error {
    const Diagnostic diagnostic{
        .code = code,
        .category = category,
        .severity = codes::kErrorSeverity,
        //  None of these rejections mutates session state, so none of them faults the session.
        .faulted = false,
        .summary = summary,
        .context =
            DiagnosticContext{
                .fieldPath = DiagnosticFieldPath{.section = codes::kTimebaseSection, .path = path},
                .requirement =
                    DiagnosticRequirementRef{.kind = codes::kAbsent, .identity = codes::kAbsent},
                .identity = DiagnosticIdentityComponent{.component = codes::kAbsent,
                                                        .token = codes::kAbsent},
                .budget = nullptr,
                .capabilityId = codes::kAbsent,
                .remediation = codes::kAbsent,
                .rawTime = codes::kAbsent,
            },
    };
    return toError(diagnostic);
}

} // namespace

//  A value left the signed 64-bit range of the frozen representation of Spec 3.7.1 item 4. Maps to
//  the Spec 9.2 budget_exceeded category and the Spec 9.3 "out of range is atomic failure" path.
[[nodiscard]] auto timebase_detail::tickOverflowError(std::string_view path) -> core::Error {
    return rejection(codes::kTickOverflowCode, codes::kBudgetExceededCategory,
                     "a timebase value left the signed 64-bit range of the frozen representation",
                     path);
}

namespace {

//  A declared profile value left the domain its own declaration requires (Spec 3.7.8: a declared
//  value that cannot be satisfied is a budget_exceeded failure, not a capability rejection).
[[nodiscard]] auto profileValueError(std::string_view path) -> core::Error {
    return rejection(codes::kProfileValueOutOfRangeCode, codes::kBudgetExceededCategory,
                     "a declared timebase value is outside the domain its declaration requires",
                     path);
}

//  A rational pair that is not a representable exact rational. The path names the rational itself
//  rather than a beat, because the same token is returned by the beat factory and by the duration
//  factory.
[[nodiscard]] auto rationalInvalidError() -> core::Error {
    return rejection(codes::kRationalInvalidCode, codes::kBudgetExceededCategory,
                     "the value is not a representable exact rational", codes::kRationalPath);
}

//  The declared profile structure is not a valid canonical declaration.
[[nodiscard]] auto profileInvalidError(std::string_view path) -> core::Error {
    return rejection(codes::kProfileInvalidCode, codes::kInvalidRelationCategory,
                     "the declared timebase profile is not a valid declaration", path);
}

[[nodiscard]] auto lateParameterPendingError(std::string_view path) -> core::Error {
    return rejection(codes::kLatePolicyPendingCode, codes::kLatePolicyIncompleteCategory,
                     "a late-policy parameter is still pending measurement", path);
}

[[nodiscard]] auto latePolicyUndeclaredError() -> core::Error {
    return rejection(codes::kLatePolicyUndeclaredCode, codes::kLatePolicyIncompleteCategory,
                     "the session declared no late event policy", codes::kLatePolicyPath);
}

[[nodiscard]] auto intervalReversedError() -> core::Error {
    return rejection(codes::kIntervalReversedCode, codes::kInvalidRelationCategory,
                     "the interval end precedes its start", codes::kIntervalPath);
}

[[nodiscard]] auto commitWindowInvalidError() -> core::Error {
    return rejection(codes::kCommitWindowInvalidCode, codes::kInvalidRelationCategory,
                     "the commit window boundaries contradict its commit tick",
                     codes::kCommitWindowPath);
}

[[nodiscard]] auto commitNotAtCommitTickError() -> core::Error {
    return rejection(codes::kCommitNotAtCommitTickCode, codes::kInvalidRelationCategory,
                     "a fact commit was attempted at a tick that is not the window's commit tick",
                     codes::kCommitWindowPath);
}

} // namespace

//  ---------------------------------------------------------------------------------------------
//  Profile validation
//  ---------------------------------------------------------------------------------------------
//
//  The mapper refuses to run on a profile it cannot honour, so this is the shared precondition of
//  validatePrepare and the compile-side legacy mapper. Rejection rule used throughout the batch:
//
//    * a numeric value outside the domain its own declaration requires  -> budget_exceeded
//      (Spec 3.7.6 item 3 / Spec 3.7.8 "a declared value that cannot be satisfied");
//    * a declaration whose canonical structure or ordering is not valid -> invalid_relation
//      (none of the nine Spec 9.2 categories is a "malformed declaration" category, and inventing
//      a tenth would preempt CM-D04);
//    * a value that does not fit the signed 64-bit representation      -> budget_exceeded
//      (Spec 3.7.1 item 4).

[[nodiscard]] auto timebase_detail::validateProfile(const TimebaseProfile& profile)
    -> core::Result<void> {
    if (profile.profileId.empty()) {
        return core::unexpected(profileInvalidError(codes::kProfileIdPath));
    }
    if (profile.unitToken.empty()) {
        return core::unexpected(profileInvalidError(codes::kUnitPath));
    }
    if (profile.tickScale.numerator() <= 0) {
        return core::unexpected(profileValueError(codes::kTickScalePath));
    }
    //  A profile that never declared a tempo is structurally incomplete, not out of range: there is
    //  no value to range-check. The declaration-side category is invalid_relation, the same one a
    //  missing profile identity or unit token gets, and it is reported on the initialTempo path so
    //  the two spellings stay distinguishable.
    if (!profile.initialTempo.has_value()) {
        return core::unexpected(profileInvalidError(codes::kInitialTempoPath));
    }
    if (profile.initialTempo->numerator() <= 0) {
        return core::unexpected(profileValueError(codes::kInitialTempoPath));
    }

    for (std::size_t index = 0; index < profile.tempoSections.size(); ++index) {
        const TempoSection& section = profile.tempoSections[index];
        if (section.durationPerBeat.numerator() <= 0) {
            return core::unexpected(profileValueError(codes::kTempoSectionsPath));
        }
        if (index == 0) {
            continue;
        }
        const auto order = compare(rationalOf(section.startBeat),
                                   rationalOf(profile.tempoSections[index - 1].startBeat));
        if (!order.has_value()) {
            return core::unexpected(tickOverflowError(codes::kTempoSectionsPath));
        }
        //  Strictly increasing: an unordered or duplicated section is rejected rather than
        //  resolved by container order.
        if (*order <= 0) {
            return core::unexpected(profileInvalidError(codes::kTempoSectionsPath));
        }
    }

    for (std::size_t index = 0; index < profile.stopSections.size(); ++index) {
        const StopSection& section = profile.stopSections[index];
        if (section.duration.numerator() <= 0) {
            return core::unexpected(profileValueError(codes::kStopSectionsPath));
        }
        const auto span = compare(rationalOf(section.startBeat), rationalOf(section.endBeat));
        if (!span.has_value()) {
            return core::unexpected(tickOverflowError(codes::kStopSectionsPath));
        }
        //  A degenerate stop interval is rejected instead of being given an invented
        //  instantaneous meaning.
        const auto startToOrigin =
            compare(rationalOf(section.startBeat), rationalOf(profile.originBeat));
        const auto endToOrigin =
            compare(rationalOf(section.endBeat), rationalOf(profile.originBeat));
        if (!startToOrigin.has_value() || !endToOrigin.has_value()) {
            return core::unexpected(tickOverflowError(codes::kStopSectionsPath));
        }
        // A stop may meet the profile origin at either endpoint, but may not straddle it.
        if (*span >= 0 || (*startToOrigin < 0 && *endToOrigin > 0)) {
            return core::unexpected(profileInvalidError(codes::kStopSectionsPath));
        }
        if (index == 0) {
            continue;
        }
        const auto gap = compare(rationalOf(profile.stopSections[index - 1].endBeat),
                                 rationalOf(section.startBeat));
        if (!gap.has_value()) {
            return core::unexpected(tickOverflowError(codes::kStopSectionsPath));
        }
        //  Non-overlapping: overlapping stops would need a resolution rule this batch does not own.
        if (*gap > 0) {
            return core::unexpected(profileInvalidError(codes::kStopSectionsPath));
        }
    }
    return {};
}

//  ---------------------------------------------------------------------------------------------
//  Exact rational values
//  ---------------------------------------------------------------------------------------------

auto RationalBeat::create(std::int64_t numerator, std::int64_t denominator)
    -> core::Result<RationalBeat> {
    const auto value = normalize(numerator, denominator);
    if (!value.has_value()) {
        return core::unexpected(rationalInvalidError());
    }
    return RationalBeat{value->numerator, value->denominator};
}

auto RationalDuration::create(std::int64_t numerator, std::int64_t denominator)
    -> core::Result<RationalDuration> {
    const auto value = normalize(numerator, denominator);
    if (!value.has_value()) {
        return core::unexpected(rationalInvalidError());
    }
    return RationalDuration{value->numerator, value->denominator};
}

//  ---------------------------------------------------------------------------------------------
//  Tick arithmetic
//  ---------------------------------------------------------------------------------------------

auto offsetTicks(Tick origin, TickSpan span) -> core::Result<Tick> {
    const auto sum = checkedAdd(origin.value(), span.value());
    if (!sum.has_value()) {
        return core::unexpected(tickOverflowError(codes::kTickPath));
    }
    return Tick{*sum};
}

auto differenceTicks(Tick left, Tick right) -> core::Result<TickDelta> {
    const auto difference = checkedSubtract(left.value(), right.value());
    if (!difference.has_value()) {
        return core::unexpected(tickOverflowError(codes::kTickPath));
    }
    return TickDelta{*difference};
}

auto makeInterval(Tick start, Tick end) -> core::Result<TimeInterval> {
    if (end < start) {
        return core::unexpected(intervalReversedError());
    }
    return TimeInterval{.start = start, .end = end};
}

//  ---------------------------------------------------------------------------------------------
//  TimebaseProfile
//  ---------------------------------------------------------------------------------------------

auto makeMicrosecondTimebase() -> TimebaseProfile {
    //  tickScale = 1/1: one tick is exactly one microsecond. A unit declaration, not a limit.
    const auto tickScale = RationalDuration::create(1, 1);
    assert(tickScale.has_value() && "1/1 is always a representable exact rational");
    const auto originBeat = RationalBeat::create(0, 1);
    assert(originBeat.has_value() && "0/1 is always a representable exact rational");
    //  Every declared field is named here, including the origin beat, so the declaration does not
    //  depend on a member default. A rational has no default constructor, which is what makes this
    //  spelling the only one that compiles.
    //
    //  initialTempo is explicitly set to the absent state: a tempo is chart content expressed in
    //  microseconds per beat, so baking one in here would be an invented default and
    //  validatePrepare rejects the profile until the chart declares one.
    return TimebaseProfile{
        .profileId = "engine.tick.us.v1",
        .unitToken = "us",
        .tickScale = *tickScale,
        .originBeat = *originBeat,
        .initialTempo = std::nullopt,
        .tempoSections = {},
        .stopSections = {},
    };
}

auto validatePrepare(const TimebaseProfile& profile, const LatePolicyParameters& latePolicy)
    -> core::Result<void> {
    const auto profileStatus = validateProfile(profile);
    if (!profileStatus.has_value()) {
        return core::unexpected(profileStatus.error());
    }

    if (!latePolicy.policy.has_value()) {
        return core::unexpected(latePolicyUndeclaredError());
    }
    if (latePolicy.finalizationWatermark.isPendingMeasurement()) {
        return core::unexpected(lateParameterPendingError(codes::kFinalizationWatermarkPath));
    }
    if (latePolicy.maxQueueHop.isPendingMeasurement()) {
        return core::unexpected(lateParameterPendingError(codes::kMaxQueueHopPath));
    }
    if (latePolicy.windowCloseThreshold.isPendingMeasurement()) {
        return core::unexpected(lateParameterPendingError(codes::kWindowClosePath));
    }
    if (latePolicy.windowOpenThreshold.isPendingMeasurement()) {
        return core::unexpected(lateParameterPendingError(codes::kWindowOpenPath));
    }
    return {};
}

//  ---------------------------------------------------------------------------------------------
//  Same-tick tie rule
//  ---------------------------------------------------------------------------------------------

auto canonicalOrder(const TickCollisionKey& left, const TickCollisionKey& right) noexcept -> bool {
    if (left.tick != right.tick) {
        return left.tick < right.tick;
    }
    const auto leftKind = static_cast<std::uint8_t>(left.originKind);
    const auto rightKind = static_cast<std::uint8_t>(right.originKind);
    if (leftKind != rightKind) {
        //  The comparison is on the declared enumerator order of OriginKind, never on a module
        //  registration order.
        return leftKind < rightKind;
    }
    return left.canonicalOrdinal < right.canonicalOrdinal;
}

//  ---------------------------------------------------------------------------------------------
//  commitTick and the commit window
//  ---------------------------------------------------------------------------------------------

auto commitAt(Tick tick, const CommitWindow& window) -> core::Result<void> {
    const Tick commitTick = window.commitTick.tick();
    if (commitTick < window.openTick || window.closeTick < commitTick) {
        return core::unexpected(commitWindowInvalidError());
    }
    if (tick != commitTick) {
        return core::unexpected(commitNotAtCommitTickError());
    }
    return {};
}

} // namespace cuexis::judgement
