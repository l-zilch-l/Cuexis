#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#endif
#include "../rpa/execution_fixture.hpp"
#include <algorithm>
#include <cuexis/playback/frame_digest.hpp>
#include <limits>

using namespace cuexis;
namespace {
void bindings(test_support::SessionTestContent& f) {
    auto& doc = f.request.assembly.sources[0].document;
    doc.factBindings.push_back({"binding.two"});
    doc.requirements[0].factBindingRefs.push_back("binding.two");
    const auto& e = doc.requirements[0].identity;
    playback::GameplayRequirementRef ref{e.chartEntryId, e.invocationId,       e.moduleId,
                                         e.exportId,     e.requirementLocalId, {}};
    for (const auto& step : e.emissionPath)
        ref.emissionPath.push_back({step.nodeId, step.repeatIndex});
    playback::GameplayFactBinding one{"binding.one",
                                      ref,
                                      playback::GameplayPhase::Tap,
                                      playback::GameplayOutcome::Hit,
                                      playback::GameplayTimingClass::Any,
                                      "019b0000-0000-7abc-8def-000000000002",
                                      false,
                                      {0},
                                      playback::GameplayPresentationTick{10},
                                      playback::GameplayAggregation::GroupCommit,
                                      {"binding.one", "binding.two"}};
    auto missing = one;
    missing.bindingId = "binding.two";
    missing.target = "absent";
    auto future = one;
    future.start = {20};
    future.end.reset();
    f.config.bindings = {future, one, missing, one};
}
auto digest(playback::PlaybackSession& s, const playback::RuntimeFrame& frame) -> std::uint64_t {
    auto snapshot = s.extractFrame({640, 480});
    REQUIRE(snapshot);
    auto value = playback::computeFrameDigest(frame, *snapshot);
    REQUIRE(value);
    return value->value;
}
} // namespace

TEST_CASE("PD projection Runtime failure retains candidate state for presentation retry",
          "[pd][projection][transaction][retry]") {
    test_support::SessionTestContent f;
    bindings(f);
    playback::PlaybackSession retry, control;
    f.load(retry);
    f.load(control);
    auto initial = cuexis::playback::experimental::snapshotGameplay(retry);
    REQUIRE(initial);
    REQUIRE(retry.update({0, 0, 0}));
    const auto before = digest(retry, {0, 0, 0});
    const auto event = test_support::input();
    for (auto* s : {&retry, &control})
        REQUIRE(cuexis::playback::experimental::submitGameplay(*s, std::span{&event, 1}));
    // Existing Runtime representability rejection, after seal/Fold and projection preparation.
    REQUIRE_FALSE(cuexis::playback::experimental::advanceGameplay(
        retry, {20}, {0}, {std::numeric_limits<double>::max(), 0, 0}));
    auto receipt = cuexis::playback::experimental::gameplayAdvanceReceipt(retry);
    REQUIRE(receipt);
    CHECK(receipt->admitted);
    CHECK_FALSE(receipt->runtimeUpdated);
    CHECK(receipt->publicationFailureStage == playback::GameplayPublicationFailureStage::Runtime);
    CHECK(receipt->publishableFacts == 1);
    auto failed = cuexis::playback::experimental::queryGameplayPresentation(retry);
    REQUIRE(failed);
    CHECK(failed->sources.empty());
    CHECK(failed->projectionScope == 0);
    CHECK(digest(retry, {0, 0, 0}) == before);
    CHECK(retry.lastOperationDiagnostics()->items().empty());
    // No second submit or kernel advance: use the same already successful Fact prefix.
    REQUIRE(cuexis::playback::experimental::sampleGameplayPresentation(retry, {0}, {0, 0, 0}));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(control, {20}, {0}, {0, 0, 0}));
    REQUIRE(cuexis::playback::experimental::queryGameplayPresentation(retry)->sources.size() == 1);
    CHECK(digest(retry, {0, 0, 0}) == digest(control, {0, 0, 0}));
    auto diagnostics = retry.lastOperationDiagnostics();
    REQUIRE(diagnostics);
    CHECK(std::ranges::count_if(diagnostics->items(),
                                [](const auto& d) { return d.code() == "partial-group"; }) == 1);
    auto scope = cuexis::playback::experimental::queryGameplayPresentation(retry)->projectionScope;
    REQUIRE(scope != 0);
    // Empty publication interval still expires the first window and rejects the future alias.
    REQUIRE(cuexis::playback::experimental::sampleGameplayPresentation(retry, {20}, {20, 20, 0}));
    CHECK(cuexis::playback::experimental::queryGameplayPresentation(retry)->sources.empty());
    CHECK(retry.extractFrame({640, 480})->objects[0].visible);
    auto archive = cuexis::playback::experimental::archiveGameplay(retry);
    REQUIRE(archive);
    auto evaluated = cuexis::playback::experimental::evaluateGameplayReplay(retry, *archive);
    REQUIRE(evaluated);
    CHECK(*cuexis::playback::experimental::queryGameplay(retry)->sameResult(evaluated->result));
    REQUIRE(cuexis::playback::experimental::restoreGameplay(retry, *initial, {0}, {0, 0, 1}));
    REQUIRE(cuexis::playback::experimental::submitGameplay(retry, std::span{&event, 1}));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(retry, {20}, {20}, {20, 20, 1}));
    CHECK(cuexis::playback::experimental::queryGameplayPresentation(retry)->projectionScope !=
          scope);
    REQUIRE(cuexis::playback::experimental::queryGameplayPresentation(retry)->sources.size() == 1);
    CHECK_FALSE(retry.extractFrame({640, 480})->objects[0].visible);
    CHECK(*cuexis::playback::experimental::queryGameplay(retry)->sameResult(evaluated->result));
}

TEST_CASE("PD indexed aliases preserve the declared representative source lifetime",
          "[pd][projection][aliases]") {
    test_support::SessionTestContent f;
    bindings(f);
    auto first = f.config.bindings[1];
    first.aggregation = playback::GameplayAggregation::Any;
    first.groupMembers.clear();
    first.end = playback::GameplayPresentationTick{20};
    auto second = first;
    second.end = playback::GameplayPresentationTick{10};
    f.config.bindings = {first, second};
    for (int order = 0; order < 2; ++order) {
        playback::PlaybackSession s;
        f.load(s);
        const auto event = test_support::input();
        REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
        REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {5}, {5, 0, 0}));
        auto sources = cuexis::playback::experimental::queryGameplayPresentation(s);
        REQUIRE(sources);
        REQUIRE(sources->sources.size() == 1);
        REQUIRE(sources->sources.front().end);
        CHECK(sources->sources.front().end->value == (order == 0 ? 20 : 10));
        REQUIRE(cuexis::playback::experimental::sampleGameplayPresentation(s, {10}, {10, 5, 0}));
        sources = cuexis::playback::experimental::queryGameplayPresentation(s);
        REQUIRE(sources);
        REQUIRE(sources->sources.size() == 1);
        CHECK(sources->sources.front().end->value == 20);
        std::reverse(f.config.bindings.begin(), f.config.bindings.end());
    }
}

TEST_CASE("PD prepare keeps authoritative conflict and alias rejection in both declaration orders",
          "[pd][projection][prepare]") {
    test_support::SessionTestContent f;
    bindings(f);
    auto conflict = f.config.bindings[1];
    conflict.visible = true;
    f.config.bindings.push_back(conflict);
    for (int order = 0; order < 2; ++order) {
        auto content = playback::GameplayContent::fromPacked(f.packed(), f.config);
        REQUIRE_FALSE(content);
        CHECK(content.error().code() == "playback.gameplay.invalid");
        std::reverse(f.config.bindings.begin(), f.config.bindings.end());
    }
    f.config.bindings.pop_back();
    auto alias = f.config.bindings.back();
    alias.groupMembers.clear();
    alias.aggregation = playback::GameplayAggregation::Any;
    f.config.bindings.push_back(alias);
    for (int order = 0; order < 2; ++order) {
        CHECK_FALSE(playback::GameplayContent::fromPacked(f.packed(), f.config));
        std::reverse(f.config.bindings.begin(), f.config.bindings.end());
    }
}
