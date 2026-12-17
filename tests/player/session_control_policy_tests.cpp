#include "session_control_policy.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cuexis/player_support/player_command.hpp>

#include <chrono>

namespace {

using cuexis::playback::GameplayAdvanceDecision;
using cuexis::playback::GameplayAdvanceDisposition;
using cuexis::playback::GameplayAdvanceRequest;
using cuexis::playback::GameplayExecutionContext;
using cuexis::playback::GameplayTick;
using cuexis::playback::HostContext;

[[nodiscard]] auto context() -> HostContext {
    HostContext value{};
    value.sessionScope = 4;
    value.clockSegment = 3;
    value.runEpoch = 7;
    value.controlSequence = 11;
    return value;
}

[[nodiscard]] auto request(std::uint64_t requestId = 20, std::uint64_t commandOrdinal = 9,
                           GameplayTick horizon = GameplayTick{100}) -> GameplayAdvanceRequest {
    GameplayAdvanceRequest value{};
    value.context = GameplayExecutionContext{4, 3, 7};
    value.requestId = requestId;
    value.commandOrdinal = commandOrdinal;
    value.horizon = horizon;
    return value;
}

[[nodiscard]] auto
decision(GameplayAdvanceRequest value,
         GameplayAdvanceDisposition disposition = GameplayAdvanceDisposition::Executed)
    -> GameplayAdvanceDecision {
    GameplayAdvanceDecision result{};
    result.request = value;
    result.disposition = disposition;
    result.decisionOrdinal = 1;
    return result;
}

} // namespace

TEST_CASE("A completed advance reply must match the waiting advance of the same execution",
          "[player][session-control]") {
    const auto current = context();
    const auto waiting = request();
    using cuexis::player::session_control::matchesWaitingAdvance;

    CHECK(matchesWaitingAdvance(decision(waiting), current, waiting));

    SECTION("another request identity cannot settle the waiting advance") {
        CHECK_FALSE(matchesWaitingAdvance(decision(request(21)), current, waiting));
        CHECK_FALSE(matchesWaitingAdvance(decision(request(20, 10)), current, waiting));
        CHECK_FALSE(
            matchesWaitingAdvance(decision(request(20, 9, GameplayTick{101})), current, waiting));
    }
    SECTION("a stale run, segment, or scope is rejected") {
        auto otherRun = request();
        otherRun.context.runEpoch = 6;
        CHECK_FALSE(matchesWaitingAdvance(decision(otherRun), current, waiting));

        auto otherSegment = request();
        otherSegment.context.clockSegment = 2;
        CHECK_FALSE(matchesWaitingAdvance(decision(otherSegment), current, waiting));

        auto otherScope = request();
        otherScope.context.sessionScope = 5;
        CHECK_FALSE(matchesWaitingAdvance(decision(otherScope), current, waiting));
    }
    SECTION("the current context must still be the reply execution") {
        auto moved = current;
        moved.runEpoch = 8;
        CHECK_FALSE(matchesWaitingAdvance(decision(waiting), moved, waiting));
    }
}

TEST_CASE("Only a terminal disposition resolves a waiting advance", "[player][session-control]") {
    using cuexis::player::session_control::isCompletedDecision;
    CHECK_FALSE(isCompletedDecision(GameplayAdvanceDisposition::Waiting));
    CHECK_FALSE(isCompletedDecision(GameplayAdvanceDisposition::BusyNotAccepted));
    CHECK(isCompletedDecision(GameplayAdvanceDisposition::Executed));
    CHECK(isCompletedDecision(GameplayAdvanceDisposition::Failed));
    CHECK(isCompletedDecision(GameplayAdvanceDisposition::CanceledNotExecuted));
    CHECK(isCompletedDecision(GameplayAdvanceDisposition::ClockInvalidNotExecuted));
    CHECK(isCompletedDecision(GameplayAdvanceDisposition::Retired));
}

TEST_CASE("A Pause pending on a new-run transaction must match its accepted context",
          "[player][session-control][pause][transaction]") {
    using cuexis::player::session_control::pendingPauseMatchesTransactionContext;
    using cuexis::player_support::PlayerAppState;
    using cuexis::player_support::PlayerCommandContext;
    using cuexis::player_support::PlayerPauseAdmission;

    auto accepted = PlayerCommandContext{};
    accepted.state = PlayerAppState::Playing;
    accepted.hasActiveContent = true;
    accepted.hasConfiguredSource = true;
    accepted.initialLoad = false;
    accepted.realtimeGameplay = false;

    auto current = accepted;
    current.transactionInProgress = true;
    current.pauseAdmission = PlayerPauseAdmission::PendingNewRun;
    CHECK(pendingPauseMatchesTransactionContext(accepted, current));

    SECTION("the transaction's own flags do not name the accepted context") {
        // Only the owner facts the transaction was accepted in are compared; the admission values
        // describe the Pause itself and are expected to differ.
        current.pauseAdmission = PlayerPauseAdmission::CurrentRun;
        CHECK(pendingPauseMatchesTransactionContext(accepted, current));
    }
    SECTION("a changed owner fact is not the accepted context") {
        auto stale = current;
        stale.state = PlayerAppState::Paused;
        CHECK_FALSE(pendingPauseMatchesTransactionContext(accepted, stale));

        stale = current;
        stale.hasActiveContent = false;
        CHECK_FALSE(pendingPauseMatchesTransactionContext(accepted, stale));

        stale = current;
        stale.hasConfiguredSource = false;
        CHECK_FALSE(pendingPauseMatchesTransactionContext(accepted, stale));

        stale = current;
        stale.initialLoad = true;
        CHECK_FALSE(pendingPauseMatchesTransactionContext(accepted, stale));

        stale = current;
        stale.realtimeGameplay = true;
        CHECK_FALSE(pendingPauseMatchesTransactionContext(accepted, stale));
    }
}

TEST_CASE("The Player chooses a bounded or unbounded device-wait window",
          "[player][session-control]") {
    using cuexis::player::session_control::makeDeviceWaitWindow;
    const auto started = std::chrono::steady_clock::time_point{std::chrono::seconds{10}};
    const auto within = started + std::chrono::milliseconds{499};
    const auto atLimit = started + std::chrono::milliseconds{500};

    SECTION("a bounded window expires at the Player limit, not before it") {
        const auto window = makeDeviceWaitWindow(started, std::chrono::milliseconds{500}, false);
        CHECK(window.armed());
        CHECK_FALSE(window.expired(within));
        CHECK_FALSE(window.expired(started));
        CHECK(window.expired(atLimit));
        CHECK(window.expired(atLimit + std::chrono::milliseconds{1}));
    }
    SECTION("no limit and a non-positive limit both mean the Player waits without a deadline") {
        for (const auto limit : {std::chrono::milliseconds{0}, std::chrono::milliseconds{-5}}) {
            const auto window = makeDeviceWaitWindow(started, limit, false);
            CHECK_FALSE(window.armed());
            CHECK(window.unbounded);
            CHECK_FALSE(window.expired(started + std::chrono::hours{24}));
        }
        const auto unbounded = makeDeviceWaitWindow(started, std::chrono::milliseconds{500}, true);
        CHECK_FALSE(unbounded.armed());
        CHECK(unbounded.unbounded);
        CHECK_FALSE(unbounded.expired(started + std::chrono::hours{24}));
    }
}
