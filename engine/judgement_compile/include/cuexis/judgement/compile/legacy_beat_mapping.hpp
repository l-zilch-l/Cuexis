#pragma once

// Compile-side only. Not an installed SDK header.
#include <cuexis/judgement/timebase.hpp>

namespace cuexis::judgement {

//  ---------------------------------------------------------------------------------------------
//  RationalBeat -> judgementTick (Spec 3.7.2)
//  ---------------------------------------------------------------------------------------------

//  Maps an author beat to a judgement tick with exact rational arithmetic, rounding to the nearest
//  integer with ties going to the even side. The rounding rule is symmetric for negative values;
//  the mapping as a whole is not necessarily odd-symmetric about the origin once stops exist (see
//  below). Beats before the profile origin produce negative ticks. Tempo, stop and negative beats
//  all travel through this one function, so there is no exception path to keep in sync.
//
//  The mapped value is the exact signed accumulated tick time from `originBeat` to `beat`. Outside
//  a stop interval the rate is the tempo in effect at that beat; inside a stop interval the rate is
//  zero and the stop's whole declared duration is added once, at the stop's endBeat. The value is
//  therefore an exact rational, and the round-half-to-even step is applied once, at the end. In
//  other words F(originBeat) = 0 and F(endBeat) = F(startBeat) + duration in the exact domain, and
//  tick(beat) = roundHalfToEven(F(beat)); this is deliberately not the integer recurrence
//  tick(endBeat) = tick(startBeat) + duration, which would round twice.
//  Negative beats accumulate in the opposite direction over (beat, origin], so every stop whose
//  endBeat falls inside that interval contributes before the sign is applied. A mirrored stop
//  configuration can therefore lose odd symmetry, because the half-open jump direction cannot be
//  mirrored. Monotonicity and the directed endpoint relation hold on both sides.
//
//  A stop makes the mapping non-injective: several beats inside [startBeat, endBeat) carry the same
//  tick. This is a property of the frozen model, not an accident, and callers that need one beat
//  per tick have to resolve the tie outside this function.
//
//  The profile is re-validated here, so a call on a profile that validatePrepare would reject (or
//  on one that was never validated) is a stable rejection rather than undefined behaviour. Every
//  value that does not fit in the intermediate signed 64-bit rational representation is a stable
//  rejection too: this mapping never approximates and never saturates.
[[nodiscard]] auto mapBeatToTick(const TimebaseProfile& profile, RationalBeat beat)
    -> core::Result<JudgementTick>;

} // namespace cuexis::judgement
