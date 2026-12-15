#include <cuexis/chart/canonical_chart_loader.hpp>
#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_runtime.hpp>
#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/core/math.hpp>

#include "chart_limits_internal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

bool hasCode(const cuexis::core::Diagnostics& diagnostics, std::string_view code) {
    return std::any_of(
        diagnostics.items().begin(), diagnostics.items().end(),
        [code](const cuexis::core::Diagnostic& diagnostic) { return diagnostic.code() == code; });
}

} // namespace

TEST_CASE("Chart default budgets match the accepted stage 1A limits", "[chart][limits]") {
    const cuexis::chart::ChartLimits limits;
    CHECK(limits.maxObjects == 100000);
    CHECK(limits.maxTemplates == 10000);
    CHECK(limits.maxBehaviors == 10000);
    CHECK(limits.maxPatchesPerTemplate == 256);
    CHECK(limits.maxDiagnostics == 1024);
    CHECK(limits.maxStringBytes == 1024U * 1024U);
}

TEST_CASE("Canonical loader applies the configured JSON string byte budget",
          "[chart][limits][json]") {
    cuexis::chart::ChartLimits limits;
    limits.maxStringBytes = 11;
    const auto loaded =
        cuexis::chart::CanonicalChartLoader::load(R"({"format":"cuexis.chart"})", limits);

    REQUIRE_FALSE(loaded.hasValue());
    CHECK(hasCode(loaded.diagnostics, "json.parse.string_limit"));
}

TEST_CASE("Canonical loader rejects an object count over the configured budget",
          "[chart][limits]") {
    constexpr std::string_view chart = R"json(
{"format":"cuexis.chart","version":1,
 "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
 "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
 "templates":[],"behaviors":[],
 "objects":[
   {"id":"019b0000-0000-7abc-8def-000000000010","parent":null,"components":{"cuexis.element":{"version":1}},"extensions":{}},
   {"id":"019b0000-0000-7abc-8def-000000000011","parent":null,"components":{"cuexis.element":{"version":1}},"extensions":{}}
 ],"requiredExtensions":[],"extensions":{}}
)json";
    cuexis::chart::ChartLimits limits;
    limits.maxObjects = 1;
    const auto loaded = cuexis::chart::CanonicalChartLoader::load(chart, limits);
    REQUIRE_FALSE(loaded.hasValue());
    CHECK(hasCode(loaded.diagnostics, "chart.limit.objects"));
}

TEST_CASE("Chart diagnostics stop at the configured budget and append one stable sentinel",
          "[chart][limits][diagnostics]") {
    constexpr std::string_view invalid = R"json(
{"format":"cuexis.chart","version":1,
 "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
 "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
 "templates":[],"behaviors":[],"objects":[],"requiredExtensions":[],"extensions":{},
 "unknown1":1,"unknown2":2,"unknown3":3,"unknown4":4,"unknown5":5}
)json";
    cuexis::chart::ChartLimits limits;
    limits.maxDiagnostics = 2;
    const auto loaded = cuexis::chart::CanonicalChartLoader::load(invalid, limits);
    REQUIRE_FALSE(loaded.hasValue());
    CHECK(loaded.diagnostics.limitReached());
    CHECK(loaded.diagnostics.size() == 2);
    CHECK(hasCode(loaded.diagnostics, "chart.diagnostics.limit_exceeded"));
}

TEST_CASE("A zero chart diagnostic budget is rejected before parsing", "[chart][limits]") {
    cuexis::chart::ChartLimits limits;
    limits.maxDiagnostics = 0;
    const auto loaded = cuexis::chart::CanonicalChartLoader::load("{}", limits);
    REQUIRE_FALSE(loaded.hasValue());
    REQUIRE(loaded.diagnostics.size() == 1);
    CHECK(hasCode(loaded.diagnostics, "chart.limits.invalid"));
}

namespace {

[[nodiscard]] bool hasContextValue(const cuexis::core::Error& error, std::string_view key,
                                   std::string_view value) {
    return std::any_of(error.context().begin(), error.context().end(),
                       [=](const auto& item) { return item.key == key && item.value == value; });
}

[[nodiscard]] std::string nestedArrays(std::size_t depth) {
    return std::string(depth, '[') + "0" + std::string(depth, ']');
}

[[nodiscard]] std::string nestedExtension(std::size_t arrayDepth) {
    return std::string{"{\"nested\":"} + nestedArrays(arrayDepth) + "}";
}

[[nodiscard]] std::string chartWithNoteBeat(int version, std::string_view numerator,
                                            std::string_view denominator) {
    const auto timing =
        version == 3 ? R"("timing":{"offsetMs":0,"defaultBpm":120,"tempoEvents":[],"stops":[]})"
                     : R"("timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]})";
    return std::string{"{\"format\":\"cuexis.chart\",\"version\":"} + std::to_string(version) +
           R"(,"chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},)" + timing +
           R"(,"templates":[],"behaviors":[],"objects":[)"
           R"({"id":"019b0000-0000-7abc-8def-000000000010","parent":null,)"
           R"("components":{"cuexis.note":{"version":1,"beat":{"numerator":)" +
           std::string{numerator} + R"(,"denominator":)" + std::string{denominator} +
           R"(}}},"extensions":{}}],"requiredExtensions":[],"extensions":{}})";
}

constexpr std::string_view minimalV3Chart = R"json(
{"format":"cuexis.chart","version":3,
 "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
 "timing":{"offsetMs":0,"defaultBpm":120,"tempoEvents":[],"stops":[]},
 "templates":[],"behaviors":[],
 "objects":[{"id":"019b0000-0000-7abc-8def-000000000010","parent":null,
             "components":{"cuexis.element":{"version":1}},"extensions":{}}],
 "requiredExtensions":[],"extensions":{}}
)json";

[[nodiscard]] cuexis::chart::ChartObject makeElement(std::string id) {
    cuexis::chart::ObjectComponents components;
    components.element = true;
    return cuexis::chart::ChartObject{cuexis::chart::ChartObjectId{std::move(id)},
                                      std::nullopt,
                                      std::nullopt,
                                      std::nullopt,
                                      std::move(components),
                                      {}};
}

[[nodiscard]] cuexis::chart::ChartDocument
makeDocument(std::vector<cuexis::chart::ChartObject> objects) {
    return cuexis::chart::ChartDocument{
        cuexis::chart::ChartId{"019b0000-0000-7abc-8def-000000000001"},
        {},
        cuexis::chart::ChartTiming{0.0, 120.0},
        {},
        {},
        {},
        std::move(objects),
        {},
    };
}

[[nodiscard]] cuexis::chart::BehaviorTrack makeTrack(cuexis::chart::BehaviorProperty property,
                                                     cuexis::chart::BehaviorValue value) {
    return cuexis::chart::BehaviorTrack{
        property,
        {cuexis::chart::BehaviorKey{cuexis::chart::RationalBeat::zero(), std::move(value),
                                    std::nullopt}}};
}

} // namespace

TEST_CASE("F403 Frozen ChartLimits clamp every requested field and preserve literal ceilings",
          "[chart][limits][rr-f403]") {
    const auto frozen = cuexis::chart::limits_detail::frozenLimits();
    const auto sizeFields = std::array{
        &cuexis::chart::ChartLimits::maxInputBytes,
        &cuexis::chart::ChartLimits::maxNestingDepth,
        &cuexis::chart::ChartLimits::maxStringBytes,
        &cuexis::chart::ChartLimits::maxMetadataMembers,
        &cuexis::chart::ChartLimits::maxTemplates,
        &cuexis::chart::ChartLimits::maxBehaviors,
        &cuexis::chart::ChartLimits::maxObjects,
        &cuexis::chart::ChartLimits::maxPatchesPerTemplate,
        &cuexis::chart::ChartLimits::maxTracksPerBehavior,
        &cuexis::chart::ChartLimits::maxKeysPerTrack,
        &cuexis::chart::ChartLimits::maxTotalBehaviorKeys,
        &cuexis::chart::ChartLimits::maxTempoEvents,
        &cuexis::chart::ChartLimits::maxStops,
        &cuexis::chart::ChartLimits::maxEventsPerBehavior,
        &cuexis::chart::ChartLimits::maxTotalBehaviorEvents,
        &cuexis::chart::ChartLimits::maxExtensions,
        &cuexis::chart::ChartLimits::maxDiagnostics,
        &cuexis::chart::ChartLimits::maxIdentifierBytes,
        &cuexis::chart::ChartLimits::maxChartParameters,
        &cuexis::chart::ChartLimits::maxAnimationImports,
        &cuexis::chart::ChartLimits::maxAnimationClips,
        &cuexis::chart::ChartLimits::maxAnimationTracksPerClip,
        &cuexis::chart::ChartLimits::maxAnimationSegmentsOrStepsPerTrack,
        &cuexis::chart::ChartLimits::maxTemplateBindingsPerAnimator,
        &cuexis::chart::ChartLimits::maxAnimationLayersPerAnimator,
        &cuexis::chart::ChartLimits::maxBlendGroupsPerLayer,
        &cuexis::chart::ChartLimits::maxClipInstancesPerBlendGroup,
        &cuexis::chart::ChartLimits::maxAnimationMaskEntries,
        &cuexis::chart::ChartLimits::maxAnimationTemplateNameBytes,
        &cuexis::chart::ChartLimits::maxAnimationTracks,
        &cuexis::chart::ChartLimits::maxAnimationSegmentsAndSteps,
        &cuexis::chart::ChartLimits::maxGeneratedAnimationRecords,
        &cuexis::chart::ChartLimits::maxAnimationTemplateBytes,
        &cuexis::chart::ChartLimits::maxCxtV2Modules,
        &cuexis::chart::ChartLimits::maxCxtV2Parameters,
        &cuexis::chart::ChartLimits::maxCxtV2SlotsPerPrototype,
        &cuexis::chart::ChartLimits::maxCxtV2Prototypes,
        &cuexis::chart::ChartLimits::maxCxtV2Patterns,
        &cuexis::chart::ChartLimits::maxCxtV2RepeatDepth,
        &cuexis::chart::ChartLimits::maxCxtV2Nodes,
        &cuexis::chart::ChartLimits::maxCxtV2ExpansionEntities,
        &cuexis::chart::ChartLimits::maxCxtV2ExpansionRequirements,
    };

    for (const auto field : sizeFields) {
        auto relaxed = cuexis::chart::ChartLimits{};
        relaxed.*field = std::numeric_limits<std::size_t>::max();
        const auto capped = cuexis::chart::limits_detail::effectiveLimits(relaxed);
        CHECK((capped.*field) == (frozen.*field));

        relaxed.*field = frozen.*field - 1U;
        const auto tightened = cuexis::chart::limits_detail::effectiveLimits(relaxed);
        CHECK((tightened.*field) == (frozen.*field - 1U));

        relaxed.*field = 0;
        const auto zero = cuexis::chart::limits_detail::effectiveLimits(relaxed);
        CHECK((zero.*field) == 0);
    }

    auto relaxedBeat = cuexis::chart::ChartLimits{};
    relaxedBeat.maxBeatNumeratorMagnitude = std::numeric_limits<std::int64_t>::max();
    relaxedBeat.maxBeatDenominator = std::numeric_limits<std::int64_t>::max();
    const auto cappedBeat = cuexis::chart::limits_detail::effectiveLimits(relaxedBeat);
    CHECK(cappedBeat.maxBeatNumeratorMagnitude == frozen.maxBeatNumeratorMagnitude);
    CHECK(cappedBeat.maxBeatDenominator == frozen.maxBeatDenominator);

    relaxedBeat.maxBeatNumeratorMagnitude = frozen.maxBeatNumeratorMagnitude - 1;
    relaxedBeat.maxBeatDenominator = frozen.maxBeatDenominator - 1;
    const auto tightenedBeat = cuexis::chart::limits_detail::effectiveLimits(relaxedBeat);
    CHECK(tightenedBeat.maxBeatNumeratorMagnitude == frozen.maxBeatNumeratorMagnitude - 1);
    CHECK(tightenedBeat.maxBeatDenominator == frozen.maxBeatDenominator - 1);

    auto specialBeat = cuexis::chart::ChartLimits{};
    specialBeat.maxBeatNumeratorMagnitude = -1;
    specialBeat.maxBeatDenominator = 0;
    const auto preservedBeat = cuexis::chart::limits_detail::effectiveLimits(specialBeat);
    CHECK(preservedBeat.maxBeatNumeratorMagnitude == -1);
    CHECK(preservedBeat.maxBeatDenominator == 0);
}

TEST_CASE("F403 ChartLoader applies frozen depth when a caller requests more",
          "[chart][limits][rr-f403]") {
    auto requested = cuexis::chart::ChartLimits{};
    requested.maxNestingDepth = cuexis::chart::limits_detail::frozenLimits().maxNestingDepth + 1U;

    const auto relaxed = cuexis::chart::ChartLoader::load(nestedArrays(65), requested);
    REQUIRE_FALSE(relaxed.hasValue());
    CHECK(hasCode(relaxed.diagnostics, "json.parse.depth_limit"));

    const auto boundary = cuexis::chart::ChartLoader::load(nestedArrays(64), {});
    REQUIRE_FALSE(boundary.hasValue());
    CHECK_FALSE(hasCode(boundary.diagnostics, "json.parse.depth_limit"));

    auto tightened = cuexis::chart::ChartLimits{};
    tightened.maxNestingDepth = 63;
    const auto tight = cuexis::chart::ChartLoader::load(nestedArrays(64), tightened);
    REQUIRE_FALSE(tight.hasValue());
    CHECK(hasCode(tight.diagnostics, "json.parse.depth_limit"));
}

TEST_CASE("F403 ChartLoader preserves zero and rejected Beat ceilings",
          "[chart][limits][rr-f403]") {
    auto zeroObjects = cuexis::chart::ChartLimits{};
    zeroObjects.maxObjects = 0;
    const auto objectOver =
        cuexis::chart::ChartLoader::load(chartWithNoteBeat(1, "0", "1"), zeroObjects);
    REQUIRE_FALSE(objectOver.hasValue());
    CHECK(hasCode(objectOver.diagnostics, "chart.limit.objects"));

    auto zeroNumerator = cuexis::chart::ChartLimits{};
    zeroNumerator.maxBeatNumeratorMagnitude = 0;
    const auto numeratorOver =
        cuexis::chart::ChartLoader::load(chartWithNoteBeat(1, "1", "1"), zeroNumerator);
    REQUIRE_FALSE(numeratorOver.hasValue());
    CHECK(hasCode(numeratorOver.diagnostics, "chart.beat.limit_exceeded"));

    auto negativeNumerator = cuexis::chart::ChartLimits{};
    negativeNumerator.maxBeatNumeratorMagnitude = -1;
    const auto negativeOver =
        cuexis::chart::ChartLoader::load(chartWithNoteBeat(1, "0", "1"), negativeNumerator);
    REQUIRE_FALSE(negativeOver.hasValue());
    CHECK(hasCode(negativeOver.diagnostics, "chart.beat.limit_exceeded"));

    auto zeroDenominator = cuexis::chart::ChartLimits{};
    zeroDenominator.maxBeatDenominator = 0;
    const auto denominatorOver =
        cuexis::chart::ChartLoader::load(chartWithNoteBeat(1, "0", "1"), zeroDenominator);
    REQUIRE_FALSE(denominatorOver.hasValue());
    CHECK(hasCode(denominatorOver.diagnostics, "chart.beat.limit_exceeded"));
}

TEST_CASE("F403 ChartCompiler cannot relax the track ceiling", "[chart][limits][rr-f403]") {
    auto document = makeDocument({makeElement("019b0000-0000-7abc-8def-000000000010")});
    auto tracks = std::vector<cuexis::chart::BehaviorTrack>{
        makeTrack(cuexis::chart::BehaviorProperty::TransformPositionX, 0.0),
        makeTrack(cuexis::chart::BehaviorProperty::TransformPositionY, 0.0),
        makeTrack(cuexis::chart::BehaviorProperty::TransformPositionZ, 0.0),
        makeTrack(cuexis::chart::BehaviorProperty::TransformRotation,
                  cuexis::core::Quat{0.0F, 0.0F, 0.0F, 1.0F}),
        makeTrack(cuexis::chart::BehaviorProperty::TransformScale,
                  cuexis::core::Vec3{1.0F, 1.0F, 1.0F}),
        makeTrack(cuexis::chart::BehaviorProperty::CameraFovY, 60.0),
        makeTrack(cuexis::chart::BehaviorProperty::MaterialOpacity, 1.0),
    };
    document.behaviors.push_back(
        cuexis::chart::ChartBehavior{cuexis::chart::BehaviorId{"behavior.tracks"},
                                     "behavior.transform.keyframe",
                                     1,
                                     cuexis::chart::BehaviorTracks{std::move(tracks)},
                                     {},
                                     {}});
    document.objects[0].components.behavior =
        cuexis::chart::BehaviorReferenceData{cuexis::chart::BehaviorId{"behavior.tracks"}};

    auto relaxed = cuexis::chart::ChartLimits{};
    relaxed.maxTracksPerBehavior = 7;
    const auto over = cuexis::chart::ChartCompiler::compile(document, relaxed);
    REQUIRE_FALSE(over.hasValue());
    CHECK(hasCode(over.diagnostics, "chart.limit.behavior_tracks"));

    auto six = document;
    six.behaviors[0].tracks.items.pop_back();
    auto exactLimits = cuexis::chart::ChartLimits{};
    exactLimits.maxTracksPerBehavior = 6;
    const auto exact = cuexis::chart::ChartCompiler::compile(six, exactLimits);
    REQUIRE(exact.hasValue());

    exactLimits.maxTracksPerBehavior = 5;
    const auto tightened = cuexis::chart::ChartCompiler::compile(six, exactLimits);
    REQUIRE_FALSE(tightened.hasValue());
    CHECK(hasCode(tightened.diagnostics, "chart.limit.behavior_tracks"));
}

TEST_CASE("F403 Chart checked write cannot relax the output parse ceiling",
          "[chart][limits][rr-f403]") {
    const auto loaded = cuexis::chart::ChartLoader::load(minimalV3Chart);
    REQUIRE(loaded.hasValue());

    // The root object and its extensions object each consume one nesting level.
    constexpr std::size_t enclosingObjects = 2;
    const auto frozenDepth = cuexis::chart::ChartLimits{}.maxNestingDepth;
    REQUIRE(frozenDepth == 64);
    auto overDocument = *loaded.document;
    overDocument.extensions.canonicalText = nestedExtension(frozenDepth + 1 - enclosingObjects);
    auto requested = cuexis::chart::ChartLimits{};
    requested.maxNestingDepth = 65;
    const auto rejected = cuexis::chart::ChartWriter::write(overDocument, 3, requested);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "chart.writer.output_invalid");
    CHECK(hasContextValue(rejected.error(), "reader_code", "json.parse.depth_limit"));

    auto exactDocument = *loaded.document;
    exactDocument.extensions.canonicalText = nestedExtension(frozenDepth - enclosingObjects);
    const auto exact = cuexis::chart::ChartWriter::write(exactDocument, 3, {});
    REQUIRE(exact.has_value());
    CHECK(exact->losses.empty());

    auto tightenedLimits = cuexis::chart::ChartLimits{};
    tightenedLimits.maxNestingDepth = 63;
    const auto tightened = cuexis::chart::ChartWriter::write(exactDocument, 3, tightenedLimits);
    REQUIRE_FALSE(tightened.has_value());
    CHECK(tightened.error().code() == "chart.writer.output_invalid");
    CHECK(hasContextValue(tightened.error(), "reader_code", "json.parse.depth_limit"));
}
