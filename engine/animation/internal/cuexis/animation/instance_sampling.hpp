#pragma once

// Build-only sampler injection. Views borrow the owning program and caller-owned scratch.
#include <cuexis/animation/animation_mixer.hpp>
#include <cuexis/animation/animation_sample.hpp>

namespace cuexis::animation::detail {

struct StepSampleView final {
    chart::AnimationStepProperty property{};
    const chart::AnimationStepValue* value{};
};

struct InstanceSampleView final {
    std::span<const AnimationTrackSample> tracks;
    std::span<const StepSampleView> steps;
};

using InstanceSampler = auto (*)(void*, const chart::ResolvedClipInstance&)
    -> core::Result<std::optional<InstanceSampleView>>;

struct InstanceSamplingAccess final {
    [[nodiscard]] static auto
    evaluate(const AnimationProgram&, chart::RationalBeat, std::span<const AnimationObjectBinding>,
             std::span<const AnimationObjectBaseline>, world::PropertyWriteBuffer&,
             bool captureLayerContributions, InstanceSampler, void*)
        -> core::Result<AnimationEvaluateResult>;

    [[nodiscard]] static auto sampleSegment(const chart::AnimationSegment&, double progress)
        -> core::Result<chart::AnimationValue>;
};

} // namespace cuexis::animation::detail
