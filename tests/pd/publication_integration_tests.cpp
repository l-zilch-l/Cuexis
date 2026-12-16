#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#endif
#include "../rpa/execution_fixture.hpp"

using namespace cuexis;
TEST_CASE("PD publication sampling cannot activate a faulted Fold prefix",
          "[pd][publication][fault]") {
    test_support::SessionTestContent f;
    f.config.maximumScore = 1;
    const auto& e = f.request.assembly.sources[0].document.requirements[0].identity;
    playback::GameplayRequirementRef ref{e.chartEntryId, e.invocationId,       e.moduleId,
                                         e.exportId,     e.requirementLocalId, {}};
    for (const auto& step : e.emissionPath)
        ref.emissionPath.push_back({step.nodeId, step.repeatIndex});
    f.config.bindings = {{"binding.one",
                          ref,
                          playback::GameplayPhase::Tap,
                          playback::GameplayOutcome::Hit,
                          playback::GameplayTimingClass::Any,
                          "019b0000-0000-7abc-8def-000000000002",
                          false,
                          {0},
                          {}}};
    playback::PlaybackSession session;
    f.load(session);
    const auto event = test_support::input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(session, std::span{&event, 1}));
    REQUIRE_FALSE(cuexis::playback::experimental::advanceGameplay(session, {20}, {20}, {20, 0, 0}));
    auto receipt = cuexis::playback::experimental::gameplayAdvanceReceipt(session);
    REQUIRE(receipt);
    CHECK(receipt->sealedFacts > receipt->publishableFacts);
    auto before = cuexis::playback::experimental::queryGameplayPresentation(session);
    REQUIRE(before);
    auto sampled =
        cuexis::playback::experimental::sampleGameplayPresentation(session, {20}, {20, 0, 0});
    CHECK_FALSE(sampled);
    auto after = cuexis::playback::experimental::queryGameplayPresentation(session);
    REQUIRE(after);
    CHECK(after->sources.empty());
    CHECK(after->projectionScope == before->projectionScope);
    auto result = cuexis::playback::experimental::queryGameplay(session);
    REQUIRE(result);
    auto archive = cuexis::playback::experimental::archiveGameplay(session);
    REQUIRE(archive);
    auto replay = cuexis::playback::experimental::evaluateGameplayReplay(session, *archive);
    REQUIRE(replay);
    REQUIRE(result->sameResult(replay->result));
    CHECK(*result->sameResult(replay->result));
}
