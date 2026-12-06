#include <catch2/catch_test_macros.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>

#include "../../app/execution_host/completed_run.hpp"

using namespace cuexis::playback;
using namespace cuexis::playback::detail;

TEST_CASE("rr_completed_run rail delivers a stopped run once and keeps the latch",
          "[rpa][rr-session-control][completed-run][stop]") {
    GameplayAdvanceOutcome outcome;
    outcome.run = GameplayRunKey{4, 7};
    outcome.written = 3;
    outcome.processedThrough = GameplayTick{900};
    outcome.status = GameplayAdvanceStatus::Completed;
    outcome.score = GameplayNormalizedScoreResult{1, 2, 3, 4, 5, 6, 700, 8, 9};
    const HostStopProof proof{GameplayRunKey{4, 7}, std::uint64_t{2}, GameplayTick{900}};
    auto receipt = hostStopReceipt(proof, outcome);
    REQUIRE(receipt);
    std::uint64_t calls = 0;
    GameplayRunKey delivered{};
    bool reenteredCompleted = false;
    bool reenteredDeliver = false;
    HostStopReceipt* receiptPtr = nullptr;
    CompletedRunRail* railPtr = nullptr;
    CompletedRunRail rail([&](CompletedRun&& run) {
        ++calls;
        delivered = run.run;
        CHECK(std::holds_alternative<GameplayNormalizedScoreResult>(run.result));
        //  Both latches are closed before the callback: a reentrant Stop answer must see no value
        //  and must not deliver a second one.
        if (receiptPtr != nullptr && railPtr != nullptr) {
            reenteredCompleted = completedRunFromStop(*receiptPtr).has_value();
            reenteredDeliver = deliverCompletedRunFromStop(*railPtr, *receiptPtr);
        }
    });
    receiptPtr = &*receipt;
    railPtr = &rail;
    CHECK(deliverCompletedRunFromStop(rail, *receipt));
    CHECK(receipt->resultDelivered);
    CHECK(calls == 1);
    CHECK_FALSE(reenteredCompleted);
    CHECK_FALSE(reenteredDeliver);
    CHECK(delivered == (GameplayRunKey{4, 7}));
    //  A second Stop/response cannot produce a second value even though the rail still matches.
    CHECK_FALSE(deliverCompletedRunFromStop(rail, *receipt));
    CHECK(calls == 1);

    //  A faulted Stop keeps its prefix but never turns into a normal CompletedRun.
    auto faulted = outcome;
    faulted.status = GameplayAdvanceStatus::Faulted;
    faulted.score.reset();
    auto faultReceipt = hostStopReceipt(proof, faulted);
    REQUIRE(faultReceipt);
    CHECK_FALSE(completedRunFromStop(*faultReceipt));
    CHECK_FALSE(deliverCompletedRunFromStop(rail, *faultReceipt));

    //  A proof mismatch is a visible failure, not a silently empty result.
    const HostStopProof wrong{GameplayRunKey{4, 8}, std::uint64_t{2}, GameplayTick{900}};
    auto mismatch = hostStopReceipt(wrong, outcome);
    REQUIRE_FALSE(mismatch);
    CHECK(mismatch.error().code() == "player.session.result_unavailable");
}
