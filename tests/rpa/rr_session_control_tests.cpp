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
