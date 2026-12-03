#include <cuexis/chart/chart_v5_timing.hpp>

#include <algorithm>
#include <map>
#include <utility>

namespace cuexis::chart {

auto makeChartTiming(const ChartTimingSource& timing) -> core::Result<ChartTiming> {
    ChartTiming document;
    document.offsetMs = timing.offsetMs;
    document.defaultBpm = timing.defaultBpm;
    document.tempoEvents.reserve(timing.tempoEvents.size());
    for (const auto& event : timing.tempoEvents) {
        document.tempoEvents.push_back(TempoEvent{event.startBeat, event.durationBeats,
                                                  event.startBpm, event.endBpm, event.startSlope,
                                                  event.endSlope});
    }
    document.stops.reserve(timing.stops.size());
    for (const auto& stop : timing.stops) {
        document.stops.push_back(TimingStop{stop.beat, stop.durationMs});
    }
    return document;
}

auto compileChartTiming(const ChartTimingSource& timing,
                        std::span<const timing::RationalBeat> requiredAnchors)
    -> core::Result<CompiledChartTiming> {
    auto document = makeChartTiming(timing);
    if (!document) {
        return core::unexpected(std::move(document.error()));
    }
    return chart::compileChartTiming(*document, requiredAnchors);
}

auto compileChartStepTracks(std::span<const BehaviorStepEvent> events,
                            const CompiledChartTiming& timing)
    -> core::Result<std::vector<RuntimeStepTrack>> {
    std::map<BehaviorStepProperty, std::map<timing::RationalBeat, const BehaviorStepEvent*>>
        ordered;
    for (const auto& event : events) {
        auto beat = timing::RationalBeat::create(event.beat.numerator(), event.beat.denominator());
        if (!beat)
            return core::unexpected(std::move(beat.error()));
        if (!ordered[event.property].emplace(*beat, &event).second) {
            return core::unexpected(core::Error{"chart.behavior.step_beat_duplicate",
                                                "Duplicate Step beat on one property"});
        }
    }
    const auto anchors = timing.map.boundaries().anchors;
    std::vector<RuntimeStepTrack> tracks;
    for (const auto& [property, steps] : ordered) {
        RuntimeStepTrack track{property, {}};
        for (const auto& [beat, event] : steps) {
            const auto anchor =
                std::ranges::lower_bound(anchors, beat, {}, &timing::AnchoredBeat::beat);
            if (anchor == anchors.end() || anchor->beat != beat) {
                return core::unexpected(
                    core::Error{"judgement.execution.relation_invalid", "Missing saved Step anchor"}
                        .withContext("category", "invalid_relation")
                        .withContext("reason", "timing_anchor_missing")
                        .withContext("fieldPath", "/behaviors/stepEvents"));
            }
            track.savedTicks.push_back(anchor->at.value);
            track.events.push_back({beat.toDouble(), event->value, event->groupId});
        }
        tracks.push_back(std::move(track));
    }
    return tracks;
}

} // namespace cuexis::chart
