// T-13 S4: TIM1 presentation anchor key union (BHV1 events and ANI1 first-round keys).
//
// The contract's anchor set is collected by the same helper on the Writer and both Reader
// paths; these cases pin the first-round formula and the deterministic rejection of anchors
// that cannot be represented as canonical beats.

#include "compiled_anchor_beats.hpp"
#include "compiled_sections.hpp"
#include "compiled_static_identity.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cuexis/chart/compiled_chart_timing.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/timing/rational_beat.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
using gp::compiled_detail::appendPresentationAnchorBeats;

auto beat(std::int64_t numerator, std::int64_t denominator) -> timing::RationalBeat {
    auto value = timing::RationalBeat::create(numerator, denominator);
    REQUIRE(value);
    return *value;
}

auto containsReason(const core::Error& error, std::string_view reason) -> bool {
    return std::ranges::any_of(error.context(), [&](const auto& item) {
        return item.key == "reason" && item.value == reason;
    });
}

auto contextValue(const core::Error& error, std::string_view key) -> std::string_view {
    for (const auto& item : error.context())
        if (item.key == key)
            return item.value;
    return {};
}

auto makePresentation(bool withAnimation) -> gp::PresentationRows {
    gp::PresentationRows rows{};
    gp::SceneEntityFlags entity;
    entity.noteBeat = beat(1, 8);
    rows.scene.entities.push_back(entity);
    gp::BehaviorDefinitionRow definition;
    gp::BehaviorKeyTrackRow keys;
    keys.keys.push_back(gp::BehaviorKeyRow{beat(1, 4), gp::BehaviorValue{0.0}, 0});
    definition.keyTracks.push_back(std::move(keys));
    gp::BehaviorEventTrackRow events;
    events.events.push_back(gp::BehaviorEventRow{beat(1, 2), beat(3, 4), gp::BehaviorValue{0.0},
                                                 gp::BehaviorValue{0.0}, 0.0, 0.0});
    definition.eventTracks.push_back(std::move(events));
    gp::BehaviorStepTrackRow steps;
    steps.steps.push_back(gp::BehaviorStepRow{beat(1, 3), gp::BehaviorStepValue{false}});
    definition.stepTracks.push_back(std::move(steps));
    rows.behavior.definitions.push_back(std::move(definition));
    if (!withAnimation)
        return rows;
    gp::AnimationClipRow clip{
        gp::AnimationRowIdentity{std::string{"clip.test"}}, beat(1, 2), {}, {}};
    gp::AnimationCurveTrackRow curves;
    curves.segments.push_back(gp::AnimationCurveSegmentRow{
        beat(1, 4), beat(1, 4), gp::BehaviorValue{0.0}, gp::BehaviorValue{0.0}, 0.0, 0.0});
    clip.tracks.push_back(std::move(curves));
    gp::AnimationStepTrackRow clipSteps;
    clipSteps.steps.push_back(gp::AnimationStepRow{beat(1, 4), gp::BehaviorStepValue{false}});
    clip.stepTracks.push_back(std::move(clipSteps));
    rows.animation.clips.push_back(std::move(clip));
    gp::AnimationInstanceRow instance{gp::AnimationRowIdentity{std::string{"instance.test"}},
                                      0,
                                      beat(2, 1),
                                      beat(3, 1),
                                      2,
                                      0,
                                      1.0,
                                      0};
    gp::AnimationBlendGroupRow group;
    group.instances.push_back(std::move(instance));
    gp::AnimationLayerRow layer;
    layer.groups.push_back(std::move(group));
    gp::AnimationObjectProgramRow object;
    object.layers.push_back(std::move(layer));
    rows.animation.objects.push_back(std::move(object));
    return rows;
}

void expectBeats(const std::vector<timing::RationalBeat>& actual,
                 std::initializer_list<std::pair<std::int64_t, std::int64_t>> expected) {
    REQUIRE(actual.size() == expected.size());
    std::size_t i = 0;
    for (const auto& [numerator, denominator] : expected) {
        INFO("anchor index " << i);
        CHECK(actual[i] == beat(numerator, denominator));
        ++i;
    }
}

namespace reader = gameplay_packed_read;
using Path = std::filesystem::path;

auto readFile(const Path& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    if (!input)
        throw std::runtime_error(path.string());
    return {std::istreambuf_iterator<char>{input}, {}};
}

struct TwinBytes final {
    std::vector<std::byte> capsule;
    std::string graph;
    std::string expectedPath;
};

auto currentLimits() -> gp::CompiledArtifactLimits {
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    return limits;
}

auto currentContext() -> gp::CompiledDecodeContext {
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    return ctx;
}

auto currentGraphText() -> std::string {
    const auto tests = Path{__FILE__}.parent_path().parent_path();
    return readFile(tests / "consumers/gameplay-compiled-reader/source.graph");
}

auto decodeCurrentGraph() -> gp::CompiledCapsule {
    const auto limits = currentLimits();
    auto decoded = reader::decodeCompiledGraph(
        currentGraphText(), currentContext(),
        {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true}, limits);
    if (!decoded)
        throw std::runtime_error(std::string{decoded.error().code()});
    return std::move(*decoded);
}

auto encodeDecoded(gp::CompiledCapsule decoded) -> TwinBytes {
    const auto limits = currentLimits();
    const gp::GraphWriterLimits writerLimits{1 << 22, 1 << 20, 1 << 18, true};
    const auto score = decoded.gameplay.records().normalizedScore;
    if (score == nullptr)
        throw std::runtime_error("missing normalized score");
    auto sections = gp::detail::encodeArtifactPayloads(
        decoded.presentation, decoded.resources, decoded.timing, decoded.gameplay.requirements(),
        decoded.beatKeys, *score, limits, {});
    if (!sections)
        throw std::runtime_error(std::string{sections.error().code()});
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& owner : decoded.owners)
        owners.push_back(owner.entity);
    auto digest = gp::compiled_detail::compiledArtifactDigest(decoded.chart, decoded.rows, owners,
                                                              *sections, limits.packed);
    if (!digest)
        throw std::runtime_error(std::string{digest.error().code()});
    decoded.compiledDigest = *digest;
    auto capsule = gp::encodeCompiledCapsule(decoded, limits);
    if (!capsule)
        throw std::runtime_error(std::string{capsule.error().code()});
    auto graph = gp::encodeCompiledGraph(decoded, writerLimits, limits);
    if (!graph)
        throw std::runtime_error(std::string{graph.error().code()});
    return {std::move(*capsule), std::move(*graph), {}};
}

void collectPresentationAnchors(const gp::CompiledCapsule& decoded,
                                std::vector<timing::RationalBeat>& anchors) {
    if (auto added = appendPresentationAnchorBeats(decoded.presentation, anchors); !added)
        throw std::runtime_error(std::string{added.error().code()});
    for (const auto& keys : decoded.beatKeys) {
        anchors.push_back(keys.end);
        if (keys.body) {
            anchors.push_back(keys.body->first);
            anchors.push_back(keys.body->second);
        }
        for (const auto& target : keys.phaseTargets)
            anchors.push_back(target.second);
    }
}

// Rebuild the current settlement twins with the pre-S4 anchor set: scene note beats, BHV1 step
// beats and JPR1 requirement boundaries only. The new Reader must reject this artifact with
// anchor_missing; the Writer does not re-run anchor derivation, so this is a stable in-repo
// replacement for keeping the old fixture bytes.
auto oldAnchorTwins() -> TwinBytes {
    const auto tests = Path{__FILE__}.parent_path().parent_path();
    const auto graphText = readFile(tests / "consumers/gameplay-compiled-reader/source.graph");
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    gp::GraphReaderLimits readerLimits{1 << 22, 128,     1 << 20, 1 << 20,
                                       1 << 18, 1 << 17, 1 << 20, true};
    gp::GraphWriterLimits writerLimits{1 << 22, 1 << 20, 1 << 18, true};
    auto decodedResult = reader::decodeCompiledGraph(graphText, ctx, readerLimits, limits);
    if (!decodedResult)
        throw std::runtime_error(std::string{decodedResult.error().code()});
    auto decoded = std::move(*decodedResult);
    std::vector<timing::RationalBeat> anchors;
    for (const auto& entity : decoded.presentation.scene.entities)
        if (entity.noteBeat)
            anchors.push_back(*entity.noteBeat);
    for (const auto& definition : decoded.presentation.behavior.definitions)
        for (const auto& track : definition.stepTracks)
            for (const auto& step : track.steps)
                anchors.push_back(step.beat);
    for (const auto& keys : decoded.beatKeys) {
        anchors.push_back(keys.end);
        if (keys.body) {
            anchors.push_back(keys.body->first);
            anchors.push_back(keys.body->second);
        }
        for (const auto& target : keys.phaseTargets)
            anchors.push_back(target.second);
    }
    auto timing = chart::compileChartTiming(decoded.chart.timing, anchors);
    if (!timing)
        throw std::runtime_error(std::string{timing.error().code()});
    decoded.timing = std::move(*timing);
    const auto score = decoded.gameplay.records().normalizedScore;
    if (score == nullptr)
        throw std::runtime_error("missing normalized score");
    auto sections = gp::detail::encodeArtifactPayloads(
        decoded.presentation, decoded.resources, decoded.timing, decoded.gameplay.requirements(),
        decoded.beatKeys, *score, limits, {});
    if (!sections)
        throw std::runtime_error(std::string{sections.error().code()});
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& owner : decoded.owners)
        owners.push_back(owner.entity);
    auto digest = gp::compiled_detail::compiledArtifactDigest(decoded.chart, decoded.rows, owners,
                                                              *sections, limits.packed);
    if (!digest)
        throw std::runtime_error(std::string{digest.error().code()});
    decoded.compiledDigest = *digest;
    auto capsule = gp::encodeCompiledCapsule(decoded, limits);
    if (!capsule)
        throw std::runtime_error(std::string{capsule.error().code()});
    auto graph = gp::encodeCompiledGraph(decoded, writerLimits, limits);
    if (!graph)
        throw std::runtime_error(std::string{graph.error().code()});
    return {std::move(*capsule), std::move(*graph), {}};
}

// Re-encode the current twin with one ANI1 instance scale at INT64_MAX so the Reader's first-round
// multiplication overflows. The Writer does not derive anchors, so the Reader must report
// time_range from the same helper path used by the Writer.
auto overflowTwins() -> TwinBytes {
    const auto tests = Path{__FILE__}.parent_path().parent_path();
    const auto graphText = readFile(tests / "consumers/gameplay-compiled-reader/source.graph");
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    gp::GraphReaderLimits readerLimits{1 << 22, 128,     1 << 20, 1 << 20,
                                       1 << 18, 1 << 17, 1 << 20, true};
    gp::GraphWriterLimits writerLimits{1 << 22, 1 << 20, 1 << 18, true};
    auto decodedResult = reader::decodeCompiledGraph(graphText, ctx, readerLimits, limits);
    if (!decodedResult)
        throw std::runtime_error(std::string{decodedResult.error().code()});
    auto decoded = std::move(*decodedResult);
    std::string path;
    bool mutated = false;
    for (std::size_t o = 0; o < decoded.presentation.animation.objects.size() && !mutated; ++o) {
        auto& object = decoded.presentation.animation.objects[o];
        for (std::size_t l = 0; l < object.layers.size() && !mutated; ++l) {
            auto& layer = object.layers[l];
            for (std::size_t g = 0; g < layer.groups.size() && !mutated; ++g) {
                auto& group = layer.groups[g];
                for (std::size_t i = 0; i < group.instances.size() && !mutated; ++i) {
                    auto& instance = group.instances[i];
                    if (instance.clip >= decoded.presentation.animation.clips.size())
                        continue;
                    const auto& clip = decoded.presentation.animation.clips[instance.clip];
                    if (clip.tracks.empty() || clip.tracks[0].segments.empty())
                        continue;
                    instance.scale = beat(INT64_MAX, 1);
                    path = "/ANI1/objects/" + std::to_string(o) + "/layers/" + std::to_string(l) +
                           "/groups/" + std::to_string(g) + "/instances/" + std::to_string(i) +
                           "/tracks/0/segments/0/end";
                    mutated = true;
                }
            }
        }
    }
    if (!mutated)
        throw std::runtime_error("no segment-bearing animation instance");
    const auto score = decoded.gameplay.records().normalizedScore;
    if (score == nullptr)
        throw std::runtime_error("missing normalized score");
    auto sections = gp::detail::encodeArtifactPayloads(
        decoded.presentation, decoded.resources, decoded.timing, decoded.gameplay.requirements(),
        decoded.beatKeys, *score, limits, {});
    if (!sections)
        throw std::runtime_error(std::string{sections.error().code()});
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& owner : decoded.owners)
        owners.push_back(owner.entity);
    auto digest = gp::compiled_detail::compiledArtifactDigest(decoded.chart, decoded.rows, owners,
                                                              *sections, limits.packed);
    if (!digest)
        throw std::runtime_error(std::string{digest.error().code()});
    decoded.compiledDigest = *digest;
    auto capsule = gp::encodeCompiledCapsule(decoded, limits);
    if (!capsule)
        throw std::runtime_error(std::string{capsule.error().code()});
    auto graph = gp::encodeCompiledGraph(decoded, writerLimits, limits);
    if (!graph)
        throw std::runtime_error(std::string{graph.error().code()});
    return {std::move(*capsule), std::move(*graph), std::move(path)};
}
} // namespace

TEST_CASE("TIM1 anchors include BHV1 events and ANI1 first-round keys") {
    auto rows = makePresentation(true);
    std::vector<timing::RationalBeat> anchors;
    REQUIRE(appendPresentationAnchorBeats(rows, anchors));
    //  B(0,l) = start + scale*l with start=2, scale=3: segment/step 1/4 -> 11/4, first-round end
    //  (duration 1/2) -> 7/2; iterations=2 adds B(2,0)=2+3*(2*1/2)=5.
    expectBeats(anchors, {{1, 8},
                          {1, 4},
                          {1, 2},
                          {3, 4},
                          {1, 3},
                          {2, 1},
                          {11, 4},
                          {11, 4},
                          {11, 4},
                          {7, 2},
                          {5, 1}});
}

TEST_CASE("TIM1 anchor collection keeps infinite instances and empty declarations finite") {
    auto rows = makePresentation(true);
    rows.animation.objects[0].layers[0].groups[0].instances[0].iterations = 0;
    std::vector<timing::RationalBeat> anchors;
    REQUIRE(appendPresentationAnchorBeats(rows, anchors));
    //  Infinite instances do not add the finite total end; the first-round end stays.
    CHECK(std::ranges::none_of(anchors, [](const auto& anchor) {
        return anchor.numerator() == 5 && anchor.denominator() == 1;
    }));
    CHECK(std::ranges::any_of(anchors, [](const auto& anchor) {
        return anchor.numerator() == 7 && anchor.denominator() == 2;
    }));
    auto empty = makePresentation(false);
    empty.animation.objects.clear();
    std::vector<timing::RationalBeat> noAnimation;
    REQUIRE(appendPresentationAnchorBeats(empty, noAnimation));
    CHECK(noAnimation.size() == 5);
    gp::PresentationRows blank{};
    std::vector<timing::RationalBeat> none;
    REQUIRE(appendPresentationAnchorBeats(blank, none));
    CHECK(none.empty());
}

TEST_CASE("TIM1 anchor collection rejects dangling clips and unrepresentable beats") {
    SECTION("dangling animation clip ordinal") {
        auto rows = makePresentation(true);
        rows.animation.objects[0].layers[0].groups[0].instances[0].clip = 1;
        std::vector<timing::RationalBeat> anchors;
        const auto result = appendPresentationAnchorBeats(rows, anchors);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "judgement.execution.relation_invalid");
        CHECK(containsReason(result.error(), "dangling_reference"));
        CHECK(contextValue(result.error(), "fieldPath") ==
              "/ANI1/objects/0/layers/0/groups/0/instances/0/clip");
    }
    SECTION("overflowing first-round segment arithmetic names the segment leaf") {
        auto rows = makePresentation(true);
        auto& instance = rows.animation.objects[0].layers[0].groups[0].instances[0];
        instance.scale = beat(INT64_MAX, 1);
        std::vector<timing::RationalBeat> anchors;
        const auto result = appendPresentationAnchorBeats(rows, anchors);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "judgement.execution.relation_invalid");
        CHECK(containsReason(result.error(), "time_range"));
        CHECK(contextValue(result.error(), "fieldPath") ==
              "/ANI1/objects/0/layers/0/groups/0/instances/0/tracks/0/segments/0/start");
    }
    SECTION("overflowing first-round duration names the duration leaf") {
        auto rows = makePresentation(true);
        auto& instance = rows.animation.objects[0].layers[0].groups[0].instances[0];
        instance.scale = beat(3, 1);
        rows.animation.clips[0].duration = beat(INT64_MAX, 1);
        std::vector<timing::RationalBeat> anchors;
        const auto result = appendPresentationAnchorBeats(rows, anchors);
        REQUIRE_FALSE(result);
        CHECK(containsReason(result.error(), "time_range"));
        CHECK(contextValue(result.error(), "fieldPath") ==
              "/ANI1/objects/0/layers/0/groups/0/instances/0/duration");
    }
    SECTION("overflowing total duration names the iterations leaf") {
        auto rows = makePresentation(true);
        auto& instance = rows.animation.objects[0].layers[0].groups[0].instances[0];
        instance.start = beat(0, 1);
        instance.scale = beat(1, 1);
        instance.iterations = 2;
        rows.animation.clips[0].duration = beat(INT64_MAX, 1);
        std::vector<timing::RationalBeat> anchors;
        const auto result = appendPresentationAnchorBeats(rows, anchors);
        REQUIRE_FALSE(result);
        CHECK(containsReason(result.error(), "time_range"));
        CHECK(contextValue(result.error(), "fieldPath") ==
              "/ANI1/objects/0/layers/0/groups/0/instances/0/iterations");
    }
}

TEST_CASE("Reader rejects a TIM1 missing the BHV event and ANI first-round anchors") {
    const auto twins = oldAnchorTwins();
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    gp::GraphReaderLimits readerLimits{1 << 22, 128,     1 << 20, 1 << 20,
                                       1 << 18, 1 << 17, 1 << 20, true};
    const auto check = [](auto rejected) {
        REQUIRE_FALSE(rejected);
        const auto& error = rejected.error();
        CHECK(error.code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(error, "reason") == "anchor_missing");
        CHECK(contextValue(error, "fieldPath") == "/TIM1/anchors");
        // The first missing key in sorted order is the BHV1 event end beat 1/1.
        CHECK(contextValue(error, "beat") == "1/1");
    };
    check(reader::decodeCompiledCapsule(twins.capsule, ctx, limits));
    check(reader::decodeCompiledGraph(twins.graph, ctx, readerLimits, limits));
}

TEST_CASE("Reader rejects unrepresentable ANI first-round arithmetic") {
    const auto twins = overflowTwins();
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    gp::GraphReaderLimits readerLimits{1 << 22, 128,     1 << 20, 1 << 20,
                                       1 << 18, 1 << 17, 1 << 20, true};
    const auto check = [&](auto rejected) {
        REQUIRE_FALSE(rejected);
        const auto& error = rejected.error();
        CHECK(error.code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(error, "reason") == "time_range");
        CHECK(contextValue(error, "fieldPath") == twins.expectedPath);
    };
    check(reader::decodeCompiledCapsule(twins.capsule, ctx, limits));
    check(reader::decodeCompiledGraph(twins.graph, ctx, readerLimits, limits));
}

TEST_CASE("PA-02 compiled carriers expose BHV event and ANI first-round keys") {
    const auto twins = encodeDecoded(decodeCurrentGraph());
    const auto limits = currentLimits();
    const auto ctx = currentContext();
    auto capsule = reader::decodeCompiledCapsule(twins.capsule, ctx, limits);
    REQUIRE(capsule);
    auto graph = reader::decodeCompiledGraph(
        twins.graph, ctx, {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true},
        limits);
    REQUIRE(graph);
    const auto has = [](const auto& artifact, timing::RationalBeat key) {
        return std::ranges::any_of(artifact.timing.map.boundaries().anchors,
                                   [&](const auto& anchor) { return anchor.beat == key; });
    };
    for (const auto* artifact : {&*capsule, &*graph}) {
        CHECK(has(*artifact, beat(1, 1)));  // BHV event end
        CHECK(has(*artifact, beat(3, 2)));  // ANI instance/segment start
        CHECK(has(*artifact, beat(7, 2)));  // ANI segment/first-round end
        CHECK(has(*artifact, beat(11, 2))); // ANI finite total end
    }
}

TEST_CASE("PA-02 a BHV-only compiled artifact keeps the 1/8 anchor") {
    auto decoded = decodeCurrentGraph();
    decoded.presentation.animation.objects.clear();
    for (auto& entity : decoded.presentation.scene.entities)
        entity.noteBeat.reset();
    bool mutated = false;
    for (auto& definition : decoded.presentation.behavior.definitions) {
        for (auto& track : definition.stepTracks) {
            if (!track.steps.empty()) {
                track.steps.front().beat = beat(1, 8);
                mutated = true;
            }
        }
    }
    REQUIRE(mutated);
    std::vector<timing::RationalBeat> anchors;
    collectPresentationAnchors(decoded, anchors);
    auto timing = chart::compileChartTiming(decoded.chart.timing, anchors);
    REQUIRE(timing);
    decoded.timing = std::move(*timing);
    const auto saved =
        std::ranges::find_if(decoded.timing.map.boundaries().anchors,
                             [](const auto& anchor) { return anchor.beat == beat(1, 8); });
    REQUIRE(saved != decoded.timing.map.boundaries().anchors.end());
    CHECK(saved->at.value == decoded.timing.map.beatToTime(beat(1, 8))->value);
    auto twins = encodeDecoded(std::move(decoded));
    const auto limits = currentLimits();
    const auto ctx = currentContext();
    const auto has = [](const auto& artifact, timing::RationalBeat key) {
        return std::ranges::any_of(artifact.timing.map.boundaries().anchors,
                                   [&](const auto& anchor) { return anchor.beat == key; });
    };
    auto capsule = reader::decodeCompiledCapsule(twins.capsule, ctx, limits);
    if (!capsule)
        INFO("capsule decode " << capsule.error().code() << " " << capsule.error().message());
    REQUIRE(capsule);
    auto graph = reader::decodeCompiledGraph(
        twins.graph, ctx, {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true},
        limits);
    if (!graph)
        INFO("graph decode " << graph.error().code() << " " << graph.error().message());
    REQUIRE(graph);
    for (const auto* artifact : {&*capsule, &*graph}) {
        CHECK(has(*artifact, beat(1, 8)));
        CHECK(artifact->presentation.animation.objects.empty());
        CHECK_FALSE(has(*artifact, beat(3, 2)));
        CHECK_FALSE(has(*artifact, beat(7, 2)));
        CHECK_FALSE(has(*artifact, beat(11, 2)));
    }
}

TEST_CASE("PA-04 each missing anchor class and an unexpected key are rejected per carrier") {
    const auto limits = currentLimits();
    const auto ctx = currentContext();
    const auto graphReader =
        gp::GraphReaderLimits{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true};
    const auto build = [&](bool mutateEvents, std::optional<timing::RationalBeat> remove,
                           std::optional<timing::RationalBeat> add) {
        auto decoded = decodeCurrentGraph();
        if (mutateEvents) {
            for (auto& definition : decoded.presentation.behavior.definitions) {
                for (auto& track : definition.eventTracks) {
                    if (!track.events.empty()) {
                        track.events.front().start = beat(1, 4);
                        track.events.front().end = beat(5, 4);
                    }
                }
            }
        }
        std::vector<timing::RationalBeat> anchors;
        collectPresentationAnchors(decoded, anchors);
        if (remove) {
            std::erase(anchors, *remove);
        }
        if (add) {
            anchors.push_back(*add);
        }
        auto timing = chart::compileChartTiming(decoded.chart.timing, anchors);
        if (!timing)
            throw std::runtime_error(std::string{timing.error().code()});
        decoded.timing = std::move(*timing);
        return encodeDecoded(std::move(decoded));
    };
    const auto expectRejected = [&](const TwinBytes& twins, std::string_view reason) {
        auto capsule = reader::decodeCompiledCapsule(twins.capsule, ctx, limits);
        REQUIRE_FALSE(capsule);
        CHECK(capsule.error().code() == "judgement.execution.relation_invalid");
        INFO("capsule beat=" << contextValue(capsule.error(), "beat"));
        CHECK(contextValue(capsule.error(), "reason") == reason);
        CHECK(contextValue(capsule.error(), "fieldPath") == "/TIM1/anchors");
        auto graph = reader::decodeCompiledGraph(twins.graph, ctx, graphReader, limits);
        REQUIRE_FALSE(graph);
        CHECK(graph.error().code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(graph.error(), "reason") == reason);
        CHECK(contextValue(graph.error(), "fieldPath") == "/TIM1/anchors");
    };
    // Five missing classes: BHV event start/end, ANI segment start, first-round end, finite end.
    for (const auto key : {beat(1, 4), beat(5, 4), beat(3, 2), beat(7, 2), beat(11, 2)}) {
        CAPTURE(key.numerator(), key.denominator());
        expectRejected(build(true, key, std::nullopt), "anchor_missing");
    }
    // Deleting a BHV-only step key is still a missing anchor.
    const auto step = [] {
        auto decoded = decodeCurrentGraph();
        for (const auto& definition : decoded.presentation.behavior.definitions)
            for (const auto& track : definition.stepTracks)
                if (!track.steps.empty())
                    return track.steps.front().beat;
        throw std::runtime_error("no BHV step");
    }();
    expectRejected(build(true, step, std::nullopt), "anchor_missing");
}
