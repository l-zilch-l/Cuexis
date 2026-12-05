#pragma once

#include <cuexis/behavior/behavior_program.hpp>
#include <cuexis/core/result.hpp>

namespace cuexis::behavior {

class BehaviorSystem final {
  public:
    //  Legacy millisecond-only overload.
    //
    //  It forwards a sample whose Beat is exactly 0: keyframe tracks keep reading `chartTimeMs`,
    //  while Event and Step tracks are evaluated at Beat 0. The event/Step result therefore depends
    //  on whether Beat 0 hits a declaration: a `startBeat <= 0` Event returns its value at Beat 0
    //  (interpolated for a non-zero duration), while a `startBeat > 0` Event keeps the baseline and
    //  a Step keeps its initial state. This preserves historical behaviour for content anchored at
    //  Beat 0 or carrying neither track kind. Any content with an Event or Step position after
    //  Beat 0 must be evaluated with the full `BehaviorSample` built from that content's own
    //  TimingMap (chartTimeMs, Beat, Stop state and Stop progress), which the Playback path does.
    [[nodiscard]] static auto evaluate(const BehaviorProgram& program, double chartTimeMs,
                                       world::PropertyWriteBuffer& writes) -> core::Result<void>;

    //  Full sample overload. Legacy Event and Step tracks use sample.beat. Compiled Step tracks
    //  select the last saved boundary at or before sample.chartTick. Keyframes use chartTimeMs.
    [[nodiscard]] static auto evaluate(const BehaviorProgram& program, const BehaviorSample& sample,
                                       world::PropertyWriteBuffer& writes) -> core::Result<void>;
};

} // namespace cuexis::behavior
