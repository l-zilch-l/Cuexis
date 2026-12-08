// rr_session_control: Player-side session-control vectors that do not depend on the T-10 settlement
// reply alternative. The production host and its real session worker are driven through the same
// public entry points as the application; no window, GL context, or audio device is created.

#include "rpa_b5_host_fixture.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <future>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <vector>

using namespace cuexis;
using namespace cuexis::playback;
using namespace cuexis::playback::detail;

namespace {

struct ReplyLedger final {
    std::mutex mutex;
    std::vector<std::uint64_t> posted;
    std::vector<std::uint64_t> acknowledged;
};

auto ledgerIds(ReplyLedger& ledger, std::vector<std::uint64_t>& out, bool acknowledged) -> void {
    const std::lock_guard lock{ledger.mutex};
    out = acknowledged ? ledger.acknowledged : ledger.posted;
}

} // namespace

TEST_CASE("rr_session_control gives every owner request exactly one terminal and one ACK",
          "[rpa][rr-session-control][terminal][ack]") {
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    ReplyLedger ledger;
    auto settings = options();
    settings.session.beforeDispatch = [&](std::uint64_t id, const SessionCommand&) {
        const std::lock_guard lock{ledger.mutex};
        ledger.posted.push_back(id);
    };
    settings.session.replyAcknowledged = [&](std::uint64_t id) {
        const std::lock_guard lock{ledger.mutex};
        ledger.acknowledged.push_back(id);
    };
    auto wired = ports(pumps);
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(test_support::presentation()));
    std::vector<std::uint64_t> loadedPosts;
    std::vector<std::uint64_t> loadedAcks;
    ledgerIds(ledger, loadedPosts, false);
    ledgerIds(ledger, loadedAcks, true);
    CHECK_FALSE(loadedPosts.empty());
    CHECK(loadedAcks.size() == loadedPosts.size());
    CHECK(std::multiset<std::uint64_t>{loadedPosts.begin(), loadedPosts.end()} ==
          std::multiset<std::uint64_t>{loadedAcks.begin(), loadedAcks.end()});

    REQUIRE(host->close());
    CHECK(host->state() == HostState::closed);
    std::vector<std::uint64_t> closedPosts;
    std::vector<std::uint64_t> closedAcks;
    ledgerIds(ledger, closedPosts, false);
    ledgerIds(ledger, closedAcks, true);
    CHECK(closedAcks.size() == closedPosts.size());
    CHECK(closedPosts.size() > loadedPosts.size());
    CHECK(std::multiset<std::uint64_t>{closedPosts.begin(), closedPosts.end()} ==
          std::multiset<std::uint64_t>{closedAcks.begin(), closedAcks.end()});

    // A second Close is the same terminal: it must not post a new request or acknowledge one.
    REQUIRE(host->close());
    std::vector<std::uint64_t> afterPosts;
    std::vector<std::uint64_t> afterAcks;
    ledgerIds(ledger, afterPosts, false);
    ledgerIds(ledger, afterAcks, true);
    CHECK(afterPosts.size() == closedPosts.size());
    CHECK(afterAcks.size() == closedAcks.size());
}

TEST_CASE("rr_session_control waits past the observation window when the Player sets no deadline",
          "[rpa][rr-session-control][f525][clock]") {
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> dispatchEntered{};
    std::atomic<bool> releaseIssued{};
    std::atomic<std::int64_t> logicalUs{};
    std::promise<void> release;
    const auto ready = release.get_future().share();

    auto settings = options();
    // The platform Player owns the wait policy: this host chose to wait without a deadline.
    settings.deviceWaitUnbounded = true;
    settings.session.beforeDispatch = [&](std::uint64_t, const SessionCommand& command) {
        if (std::holds_alternative<SessionPrepareSource>(command)) {
            dispatchEntered = true;
            ready.wait();
        }
    };

    auto wired = ports(pumps);
    // Every ordinary wait/deadline decision sees this injected monotonic clock instead of the
    // wall clock, so the observation window can be crossed deterministically.
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{std::chrono::microseconds{logicalUs.load()}};
    };
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        logicalUs.fetch_add(100'000);
        return {};
    };

    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);

    std::thread releaser{[&] {
        const auto guard = std::chrono::steady_clock::now() + std::chrono::seconds{5};
        while (!dispatchEntered.load() && std::chrono::steady_clock::now() < guard)
            std::this_thread::yield();
        if (dispatchEntered.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
        }
        try {
            releaseIssued = true;
            release.set_value();
        } catch (...) {
        }
    }};

    auto loaded = host->load(test_support::presentation());
    if (!releaseIssued.load()) {
        releaseIssued = true;
        try {
            release.set_value();
        } catch (...) {
        }
    }
    releaser.join();

    INFO("logical_us=" << logicalUs.load() << " pumps=" << pumps.load()
                       << " dispatch_entered=" << dispatchEntered.load());
    REQUIRE(dispatchEntered.load());
    REQUIRE(loaded);
    // The wait crossed the 500 ms observation window before the reply arrived; an unbounded
    // Player wait must not turn elapsed time into a failure by itself.
    CHECK(logicalUs.load() >= 500'000);
    CHECK(pumps.load() > 0);
    REQUIRE(host->close());
}

TEST_CASE("rr_session_control Stop without a completed-run port is refused before ACK",
          "[rpa][rr-session-control][completed-run][stop][port]") {
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    auto wired = ports(pumps);
    wired.onRunFinished = {};
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(test_support::presentation()));
    auto stopped = host->stop(playback::GameplayTick{0});
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error().code() == "host.rpa.result_port_missing");
    REQUIRE(host->close());
}

TEST_CASE("rr_session_control keeps the NEXT run key and rejects stale resume contexts",
          "[rpa][rr-session-control][resume][b3]") {
    HostContext previous{4, 3, 7, 5, 1, 1, {}};
    const auto requestFor = [&](ResumeEpochPolicy policy, std::uint64_t segment,
                                std::uint64_t epoch, std::uint64_t scope = 4) {
        ControlRequest request;
        request.context = previous;
        request.context.controlSequence = previous.controlSequence + 1;
        request.context.clockSegment = 3;
        request.context.runEpoch = 7;
        request.operationId = 1;
        request.commandOrdinal = 0;
        request.kind = ControlKind::resume;
        request.target.context = request.context;
        auto next = request.context;
        next.sessionScope = scope;
        next.clockSegment = segment;
        next.runEpoch = epoch;
        request.target.nextContext = next;
        return request;
    };

    auto keep = HostCoordinator::create(previous, 8, 0, ResumeEpochPolicy::keepRun);
    REQUIRE(keep);
    auto accepted = keep->accept(requestFor(ResumeEpochPolicy::keepRun, 4, 7), 1);
    REQUIRE(accepted);
    CHECK(accepted->status == ControlStatus::preparing);
    CHECK(accepted->request.context.runEpoch == 7);
    CHECK(accepted->request.target.nextContext->runEpoch == 7);
    CHECK(accepted->request.target.nextContext->clockSegment == 4);

    auto badEpoch = HostCoordinator::create(previous, 8, 0, ResumeEpochPolicy::keepRun);
    REQUIRE(badEpoch);
    auto rejectedEpoch = badEpoch->accept(requestFor(ResumeEpochPolicy::keepRun, 4, 8), 1);
    REQUIRE_FALSE(rejectedEpoch);
    CHECK(rejectedEpoch.error().code() == "host.rpa.context_stale");

    auto badSegment = HostCoordinator::create(previous, 8, 0, ResumeEpochPolicy::keepRun);
    REQUIRE(badSegment);
    auto rejectedSegment = badSegment->accept(requestFor(ResumeEpochPolicy::keepRun, 3, 7), 1);
    REQUIRE_FALSE(rejectedSegment);
    CHECK(rejectedSegment.error().code() == "host.rpa.context_stale");

    auto badScope = HostCoordinator::create(previous, 8, 0, ResumeEpochPolicy::keepRun);
    REQUIRE(badScope);
    auto rejectedScope = badScope->accept(requestFor(ResumeEpochPolicy::keepRun, 4, 7, 5), 1);
    REQUIRE_FALSE(rejectedScope);
    CHECK(rejectedScope.error().code() == "host.rpa.context_stale");

    // Legacy mode still requires a new run epoch.
    auto legacy = HostCoordinator::create(previous, 8, 0, ResumeEpochPolicy::legacyNewRun);
    REQUIRE(legacy);
    auto legacyAccepted = legacy->accept(requestFor(ResumeEpochPolicy::legacyNewRun, 4, 8), 1);
    REQUIRE(legacyAccepted);
    CHECK(legacyAccepted->request.target.nextContext->runEpoch == 8);
    auto legacyRejected = legacy->accept(requestFor(ResumeEpochPolicy::legacyNewRun, 4, 7), 2);
    REQUIRE_FALSE(legacyRejected);

    // A repeated old operation after the first accepted Resume cannot be replayed.
    auto oldRequest = requestFor(ResumeEpochPolicy::keepRun, 4, 7);
    oldRequest.operationId = 0;
    auto oldOperation = keep->accept(oldRequest, 2);
    REQUIRE_FALSE(oldOperation);
    CHECK(oldOperation.error().code() == "host.rpa.context_stale");
}
TEST_CASE("rr_session_control capture route keeps the NEXT epoch and advances the segment",
          "[rpa][rr-session-control][resume][capture][b3]") {
    const GameplayExecutionContext execution{4, 3, 7};
    auto route = CaptureRouteOwner::create(execution, 16, 4, 0, ResumeEpochPolicy::keepRun);
    REQUIRE(route);
    REQUIRE(route->capture(test_support::input()));
    StepRequest cut;
    cut.key = {execution.sessionScope, 1, Participant::capture, StepPhase::cut, 0};
    cut.target.context = HostContext{4, 3, 7, 1, 0, 0, {}};
    cut.target.tick = 5;
    cut.target.pauseEpoch = 1;
    auto cutReceipt = route->cut(cut);
    if (!cutReceipt)
        UNSCOPED_INFO(cutReceipt.error().code() << ": " << cutReceipt.error().message());
    REQUIRE(cutReceipt);
    CHECK(cutReceipt->status == StepStatus::applied);
    auto pending = route->pending();
    REQUIRE(pending);
    REQUIRE_FALSE(pending->empty());
    REQUIRE(route->acknowledge(execution, pending->back().deliverySequence));

    auto resume = [&](std::uint64_t segment, std::uint64_t epoch) {
        StepRequest request;
        request.key = {execution.sessionScope, 2, Participant::capture, StepPhase::resumeRoute, 0};
        request.target.context = cut.target.context;
        request.target.nextContext = cut.target.context;
        request.target.nextContext->clockSegment = segment;
        request.target.nextContext->runEpoch = epoch;
        return request;
    };
    auto rejected = route->resumeRoute(resume(3, 7), {4, 3, 7});
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "host.rpa.capture_gap");

    auto accepted = route->resumeRoute(resume(4, 7), {4, 4, 7});
    if (!accepted) {
        UNSCOPED_INFO(accepted.error().code() << ": " << accepted.error().message());
    }
    REQUIRE(accepted);
    CHECK(accepted->status == StepStatus::applied);
}