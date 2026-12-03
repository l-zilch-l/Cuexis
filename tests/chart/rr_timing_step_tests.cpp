#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cuexis/behavior/behavior_system.hpp>
#include <cuexis/chart/chart_v5_timing.hpp>
#include <cuexis/timing/timing_map.hpp>
#include <variant>
#include <vector>

namespace {
using namespace cuexis;
constexpr auto property = world::PropertyId::RenderVisible;

auto visibleSteps(const chart::RuntimeStepTrack& source, bool baseline)
    -> behavior::BehaviorProgram {
    REQUIRE(source.property == chart::BehaviorStepProperty::RenderVisible);
    behavior::BehaviorProgram program;
    auto& track = program.definitions.emplace_back().stepTracks.emplace_back();
    track.property = property;
    track.savedTicks = source.savedTicks;
    for (const auto& event : source.events) {
        REQUIRE(std::holds_alternative<bool>(event.value));
        track.events.push_back({event.beat, std::get<bool>(event.value)});
    }
    program.bindings.push_back(
        {entt::entity{1}, behavior::RuntimeBehaviorIndex{0}, {{property, baseline}}});
    return program;
}

void checkVisible(const behavior::BehaviorProgram& program, const timing::TimingMap& map,
                  std::int64_t tick, bool expected) {
    CAPTURE(tick);
    const auto sample = map.timeToBeat(timing::TimeUs{tick});
    REQUIRE(sample);
    world::PropertyWriteBuffer writes;
    REQUIRE(behavior::BehaviorSystem::evaluate(
        program, {tick / 1000.0, sample->beat, sample->inStop, sample->stopProgress, tick},
        writes));
    REQUIRE(writes.size() == 1);
    const auto& write = writes.writes().front();
    REQUIRE(write.property == property);
    REQUIRE(std::holds_alternative<bool>(write.value));
    CHECK(std::get<bool>(write.value) == expected);
}
} // namespace

TEST_CASE("TT-05 presentation Step uses the saved beat-two boundary",
          "[chart][behavior][timebase]") {
    using namespace cuexis;
    const auto four = chart::RationalBeat::create(4, 1);
    const auto two = timing::RationalBeat::create(2, 1);
    REQUIRE(four);
    REQUIRE(two);
    chart::ChartTimingSource source;
    source.defaultBpm = 120;
    source.tempoEvents.push_back({chart::RationalBeat::zero(), *four, 120, 240, 1, 1});
    const auto compiled = chart::compileChartTiming(source, std::array{*two});
    REQUIRE(compiled);
    const auto anchors = compiled->map.boundaries().anchors;
    const auto anchor =
        std::find_if(anchors.begin(), anchors.end(), [&](const auto& a) { return a.beat == *two; });
    REQUIRE(anchor != anchors.end());
    REQUIRE(anchor->at.value == 810930);

    constexpr auto visible = chart::BehaviorStepProperty::RenderVisible;
    const auto eventBeat = chart::RationalBeat::create(2, 1);
    REQUIRE(eventBeat);
    const std::array events{chart::BehaviorStepEvent{visible, *eventBeat, true, {}}};
    const auto tracks = chart::compileChartStepTracks(events, *compiled);
    REQUIRE(tracks);
    REQUIRE(tracks->size() == 1);
    REQUIRE(tracks->front().savedTicks == std::vector<std::int64_t>{anchor->at.value});
    const auto program = visibleSteps(tracks->front(), false);
    const auto continuous = compiled->map.timeToBeat(timing::TimeUs{810930});
    REQUIRE(continuous);
    REQUIRE(continuous->beat < 2.0);
    checkVisible(program, compiled->map, 810929, false);
    checkVisible(program, compiled->map, 810930, true);
}

TEST_CASE("TT-05 coincident Steps use the last authored beat at the saved tick",
          "[chart][behavior][timebase]") {
    using namespace cuexis;
    const auto first = chart::RationalBeat::create(1, 1).value();
    const auto last = chart::RationalBeat::create(1000000001, 1000000000).value();
    const std::array anchors{timing::RationalBeat::create(1, 1).value(),
                             timing::RationalBeat::create(1000000001, 1000000000).value()};
    chart::ChartTimingSource source;
    source.defaultBpm = 120;
    const auto compiled = chart::compileChartTiming(source, anchors);
    REQUIRE(compiled);
    constexpr auto visible = chart::BehaviorStepProperty::RenderVisible;
    // The later beat comes first in the authored array. Both round to 500000 us.
    const std::array events{chart::BehaviorStepEvent{visible, last, true, {}},
                            chart::BehaviorStepEvent{visible, first, false, {}}};
    const auto tracks = chart::compileChartStepTracks(events, *compiled);
    REQUIRE(tracks);
    REQUIRE(tracks->size() == 1);
    const auto& track = tracks->front();
    REQUIRE(track.savedTicks == std::vector<std::int64_t>{500000, 500000});
    const auto program = visibleSteps(track, false);
    const auto continuous = compiled->map.timeToBeat(timing::TimeUs{500000});
    REQUIRE(continuous);
    CHECK(continuous->beat == 1.0);
    checkVisible(program, compiled->map, 499999, false);
    checkVisible(program, compiled->map, 500000, true);
}
