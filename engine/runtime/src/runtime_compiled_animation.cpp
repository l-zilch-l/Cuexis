#include "runtime_session_units_internal.hpp"

#include <cuexis/core/error.hpp>
#include <cuexis/timing/timing_map.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>

namespace cuexis::runtime {
namespace {

using Beat = timing::RationalBeat;

auto timeRange() -> core::Error {
    return core::Error{"runtime.animation.time_range",
                       "Compiled animation boundary is outside the representable time range"}
        .withContext("reason", "time_range");
}

auto exactBeat(chart::RationalBeat beat) -> core::Result<Beat> {
    return Beat::create(beat.numerator(), beat.denominator());
}

// One instance's checked global boundary formula. No per-cycle state or alternate integrator.
struct Boundaries final {
    const timing::TimingMap& map;
    Beat start;
    Beat scale;
    Beat duration;

    auto beat(std::int64_t cycle, Beat local) const -> core::Result<Beat> {
        auto count = Beat::create(cycle, 1);
        if (!count)
            return core::unexpected(timeRange());
        auto repeated = timing::multiplyRationalBeats(*count, duration);
        if (!repeated)
            return core::unexpected(timeRange());
        auto offset = timing::addRationalBeats(*repeated, local);
        if (!offset)
            return core::unexpected(timeRange());
        auto scaled = timing::multiplyRationalBeats(scale, *offset);
        if (!scaled)
            return core::unexpected(timeRange());
        auto global = timing::addRationalBeats(start, *scaled);
        if (!global)
            return core::unexpected(timeRange());
        return *global;
    }

    auto tick(std::int64_t cycle, Beat local = Beat::zero()) const -> core::Result<std::int64_t> {
        auto global = beat(cycle, local);
        if (!global)
            return core::unexpected(std::move(global.error()));
        auto converted = map.beatToTime(*global);
        if (!converted)
            return core::unexpected(timeRange());
        const auto tables = map.boundaries();
        const auto right =
            std::lower_bound(tables.anchors.begin(), tables.anchors.end(), *global,
                             [](const auto& anchor, Beat value) { return anchor.beat < value; });
        if (right != tables.anchors.end() && right->beat == *global)
            return right->at.value;
        auto value = converted->value;
        const auto anchorTick = [&](const timing::AnchoredBeat& anchor, bool left) {
            const auto stop = std::lower_bound(
                tables.stops.begin(), tables.stops.end(), anchor.beat,
                [](const auto& row, Beat position) { return row.beat < position; });
            if (stop != tables.stops.end() && stop->beat == anchor.beat)
                return left ? stop->end.value : stop->start.value;
            return anchor.at.value;
        };
        if (right != tables.anchors.end())
            value = std::min(value, anchorTick(*right, false));
        if (right != tables.anchors.begin())
            value = std::max(value, anchorTick(*(right - 1), true));
        return value;
    }
};

// Inverse Beat chooses only the first probe. Every admission and the final adjacent check use
// ticks.
auto activeCycle(const Boundaries& boundaries, const chart::ResolvedClipInstance& instance,
                 double beat, std::int64_t tick) -> core::Result<std::int64_t> {
    constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
    const auto upper = instance.iterations.infinite
                           ? maximum
                           : static_cast<std::int64_t>(instance.iterations.count);
    const auto estimate = std::floor((beat - boundaries.start.toDouble()) /
                                     boundaries.scale.toDouble() / boundaries.duration.toDouble());
    std::int64_t probe = 0;
    if (estimate > 0.0) {
        // double(maximum) rounds upwards; check before casting.
        probe = estimate >= static_cast<double>(upper) ? upper - 1
                                                       : static_cast<std::int64_t>(estimate);
    }
    auto at = boundaries.tick(probe);
    if (!at)
        return core::unexpected(std::move(at.error()));
    std::int64_t low = probe, high = probe, distance = 1;
    bool bracketed = false;
    for (int attempt = 0; attempt < 63; ++attempt) {
        if (*at <= tick) {
            high = distance > upper - low ? upper : low + distance;
            if (high == low)
                return core::unexpected(timeRange());
            at = boundaries.tick(high);
            if (!at)
                return core::unexpected(std::move(at.error()));
            if (*at > tick) {
                bracketed = true;
                break;
            }
            low = high;
        } else {
            low = distance > high ? 0 : high - distance;
            if (low == high)
                return core::unexpected(timeRange());
            at = boundaries.tick(low);
            if (!at)
                return core::unexpected(std::move(at.error()));
            if (*at <= tick) {
                bracketed = true;
                break;
            }
            high = low;
        }
        distance = distance > maximum / 2 ? maximum : distance * 2;
    }
    if (!bracketed)
        return core::unexpected(timeRange());
    for (int attempt = 0; high - low > 1 && attempt < 63; ++attempt) {
        const auto middle = low + (high - low) / 2;
        at = boundaries.tick(middle);
        if (!at)
            return core::unexpected(std::move(at.error()));
        if (*at <= tick)
            low = middle;
        else
            high = middle;
    }
    const auto left = boundaries.tick(low);
    const auto right = boundaries.tick(high);
    if (!left || !right || high - low != 1 || *left > tick || *right <= tick)
        return core::unexpected(timeRange());
    return low;
}

template <class Rows, class LocalBeat>
auto selectedRow(const Rows& rows, const Boundaries& boundaries, std::int64_t cycle,
                 std::int64_t tick, LocalBeat localBeat) -> core::Result<std::size_t> {
    std::size_t low = 0, high = rows.size();
    while (low < high) {
        const auto middle = low + (high - low) / 2;
        auto local = exactBeat(localBeat(rows[middle]));
        if (!local)
            return core::unexpected(timeRange());
        auto at = boundaries.tick(cycle, *local);
        if (!at)
            return core::unexpected(std::move(at.error()));
        if (*at <= tick)
            low = middle + 1;
        else
            high = middle;
    }
    return low; // zero means no write; otherwise the last crossed row is low - 1.
}

struct SampleContext final {
    RuntimeEvaluationState& state;
    double beat;
    std::int64_t tick;
};

auto sampleInstance(void* opaque, const chart::ResolvedClipInstance& instance)
    -> core::Result<std::optional<animation::detail::InstanceSampleView>> {
    auto& context = *static_cast<SampleContext*>(opaque);
    auto& state = context.state;
    const auto* programClip = state.animation->findClip(instance.clipIdentity);
    if (programClip == nullptr)
        return core::unexpected(core::Error{"animation.sample.clip_missing",
                                            "Compiled animation clip identity is missing"});
    const auto& clip = programClip->clip;
    auto start = exactBeat(instance.startBeat);
    auto scale = exactBeat(instance.durationScale);
    auto duration = exactBeat(clip.durationBeats);
    if (!start || !scale || !duration || scale->numerator() <= 0 || duration->numerator() <= 0)
        return core::unexpected(timeRange());
    const Boundaries boundaries{*state.compiledMap, *start, *scale, *duration};
    auto first = boundaries.tick(0);
    if (!first)
        return core::unexpected(std::move(first.error()));
    if (context.tick < *first)
        return std::optional<animation::detail::InstanceSampleView>{};
    bool hold = false;
    if (!instance.iterations.infinite) {
        auto end = boundaries.tick(static_cast<std::int64_t>(instance.iterations.count));
        if (!end)
            return core::unexpected(std::move(end.error()));
        if (context.tick >= *end) {
            if (instance.fillMode != chart::AnimationFillMode::Hold)
                return std::optional<animation::detail::InstanceSampleView>{};
            hold = true;
        }
    }
    std::int64_t cycle = 0;
    double localBeat = duration->toDouble();
    if (!hold) {
        auto active = activeCycle(boundaries, instance, context.beat, context.tick);
        if (!active)
            return core::unexpected(std::move(active.error()));
        cycle = *active;
        auto cycleStart = boundaries.beat(cycle, Beat::zero());
        if (!cycleStart)
            return core::unexpected(std::move(cycleStart.error()));
        localBeat = (context.beat - cycleStart->toDouble()) / scale->toDouble();
        if (!std::isfinite(localBeat))
            return core::unexpected(timeRange());
    }
    // Keep scratch sizes fixed so Runtime's transactional state copies retain every slot.
    std::size_t trackCount = 0, stepCount = 0;
    for (const auto& track : clip.tracks) {
        auto next = hold ? core::Result<std::size_t>{track.segments.size()}
                         : selectedRow(track.segments, boundaries, cycle, context.tick,
                                       [](const auto& row) { return row.startBeat; });
        if (!next)
            return core::unexpected(std::move(next.error()));
        if (*next == 0)
            continue;
        const auto& segment = track.segments[*next - 1];
        auto value = [&]() -> core::Result<chart::AnimationValue> {
            if (hold || segment.durationBeats.numerator() == 0)
                return segment.endValue;
            auto localStart = exactBeat(segment.startBeat);
            auto length = exactBeat(segment.durationBeats);
            if (!localStart || !length)
                return core::unexpected(timeRange());
            auto localEnd = timing::addRationalBeats(*localStart, *length);
            if (!localEnd)
                return core::unexpected(timeRange());
            auto end = boundaries.tick(cycle, *localEnd);
            if (!end)
                return core::unexpected(std::move(end.error()));
            if (context.tick >= *end)
                return segment.endValue;
            const auto progress = (localBeat - localStart->toDouble()) / length->toDouble();
            return animation::detail::InstanceSamplingAccess::sampleSegment(segment, progress);
        }();
        if (!value)
            return core::unexpected(std::move(value.error()));
        state.compiledAnimationTracks[trackCount++] = {track.property, *value};
    }
    for (const auto& track : clip.stepTracks) {
        auto next = hold ? core::Result<std::size_t>{track.steps.size()}
                         : selectedRow(track.steps, boundaries, cycle, context.tick,
                                       [](const auto& row) { return row.beat; });
        if (!next)
            return core::unexpected(std::move(next.error()));
        if (*next != 0)
            state.compiledAnimationSteps[stepCount++] = {track.property,
                                                         &track.steps[*next - 1].value};
    }
    return animation::detail::InstanceSampleView{
        std::span{state.compiledAnimationTracks}.first(trackCount),
        std::span{state.compiledAnimationSteps}.first(stepCount)};
}

} // namespace

auto sampleCompiledAnimation(RuntimeEvaluationState& state, chart::RationalBeat rationalBeat,
                             double beat, std::int64_t tick, bool capture)
    -> core::Result<animation::AnimationEvaluateResult> {
    SampleContext context{state, beat, tick};
    return animation::detail::InstanceSamplingAccess::evaluate(
        *state.animation, rationalBeat, state.animationBindings, state.animationBaselines,
        state.animationWrites, capture, sampleInstance, &context);
}

} // namespace cuexis::runtime
