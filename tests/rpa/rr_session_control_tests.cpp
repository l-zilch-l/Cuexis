// rr_session_control: Player-side session-control vectors that do not depend on the T-10 settlement
// reply alternative. The production host and its real session worker are driven through the same
// public entry points as the application; no window, GL context, or audio device is created.

#include "rpa_b5_host_fixture.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace cuexis;
using namespace cuexis::playback;
using namespace cuexis::playback::detail;
namespace pb = cuexis::playback;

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

TEST_CASE("rr_session_control F420 reports exact coverage through SessionObservationQuery",
          "[rpa][rr-session-control][f420][observation]") {
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    auto settings = options();
    test_support::SessionTestContent fixture;
    settings.realtime = detail::SessionRealtimeStart{
        {1000000, 10, 128, "", true}, {{0, 1}, {0, 1}, {0, 1}, {1, 1}}, {}, "pd3c"};
    test_support::rpa(fixture, settings.realtime->mapping);
    auto created = player::ExecutionHost::create(renderer, settings, ports(pumps));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(test_support::presentation(), fixture.content()));

    // Before the first actual sample there is no frame observation ledger. The query keeps the
    // historical conservative default (exact false) instead of claiming an exact empty history.
    auto before = host->observationInfo();
    REQUIRE(before);
    CHECK(before->lossEvents == 0);
    CHECK_FALSE(before->exactLossCount);

    // Complete coverage from the actual sample/submit/present path: no loss source runs, so the
    // known missing count is an exact zero.
    auto frame = host->sample(0, {0, 0, host->context().clockSegment}, false);
    REQUIRE(frame);
    auto receipt = host->present(*frame);
    REQUIRE(receipt);
    CHECK(receipt->status == playback::detail::PresentStatus::succeeded);

    auto info = host->observationInfo();
    REQUIRE(info);
    CHECK(info->lossEvents == 0);
    CHECK(info->incomplete.empty());
    CHECK_FALSE(info->attemptsEvicted);
    CHECK_FALSE(info->feedbackEvicted);
    CHECK_FALSE(info->receiptLoss);
    CHECK_FALSE(info->historyMisses);
    CHECK(info->exactLossCount);
    REQUIRE(host->close());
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
namespace cuexis::player {
struct HostSettlementTestAccess final {
    static auto owns(ExecutionHost& host) -> bool {
        return host.settlementBuffer_.has_value();
    }
    static auto flushCapture(ExecutionHost& host, const playback::ClockObservation& clock)
        -> std::optional<playback::GameplayAdvanceDecision> {
        host.flush(clock, true);
        return host.capturedSealedAdvance_;
    }
};
} // namespace cuexis::player

namespace {
using Renderer = presentation_renderer::TestPresentationRenderer;
class SessionControlRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    SessionControlRenderer() {
        capabilities_ = inner_.capabilities();
        capabilities_.hostExtensionIds = {"cuexis.chart.v5",
                                          "cuexis.animation.clip.v2",
                                          "cuexis.animation.layers.v1",
                                          "cuexis.behavior.event.v2",
                                          "cuexis.material.snapshot.v1",
                                          "cuexis.render.visibility.v1",
                                          "cuexis.source.cxt.v2",
                                          "cuexis.source.cxc.v1",
                                          "cuexis.presentation.frame-layout.v1",
                                          "cuexis.gameplay.rpa.v1"};
    }
    auto capabilities() const noexcept -> const PresentationCapabilities& override {
        return capabilities_;
    }
    auto identity() const noexcept -> presentation_renderer::RendererIdentity override {
        return inner_.identity();
    }
    auto prepare(PreparedPlayback& prepared, const PresentationRequest& request)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        return inner_.prepare(prepared, request);
    }
    auto prepareOwned(const PresentationCandidateInput& candidate)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        auto compatible = candidate;
        compatible.capabilities = inner_.capabilities();
        return inner_.prepareOwned(compatible);
    }
    auto accepts(const presentation_renderer::PreparedPresentation& candidate) const
        -> core::Result<void> override {
        return inner_.accepts(candidate);
    }
    void activate(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.activate(std::move(candidate));
    }
    void discard(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.discard(std::move(candidate));
    }
    bool hasActivePresentation() const noexcept override {
        return inner_.hasActivePresentation();
    }
    auto submit(const FrameSnapshot& snapshot, const render::RenderScene* debugScene = nullptr)
        -> core::Result<presentation_renderer::DrawSummary> override {
        return inner_.submit(snapshot, debugScene);
    }
    auto present() -> core::Result<void> override {
        return inner_.present();
    }
    auto resize(std::uint32_t width, std::uint32_t height) -> core::Result<void> override {
        return inner_.resize(width, height);
    }
    auto rebuild() -> core::Result<void> override {
        return inner_.rebuild();
    }
    auto close() -> core::Result<void> override {
        return inner_.close();
    }

  private:
    void detachCandidate(std::uint64_t, std::uint64_t,
                         const PresentationCandidateToken&) noexcept override {}
    Renderer inner_;
    PresentationCapabilities capabilities_;
};
} // namespace
namespace {
auto readCarrierFile(const std::filesystem::path& path) -> std::vector<std::byte> {
    std::ifstream in{path, std::ios::binary};
    if (!in)
        throw std::runtime_error(path.string());
    std::vector<char> text{std::istreambuf_iterator<char>{in}, {}};
    std::vector<std::byte> bytes(text.size());
    std::memcpy(bytes.data(), text.data(), text.size());
    return bytes;
}

template <class T> T ok(core::Result<T> result) {
    if (!result)
        FAIL(std::string(result.error().code()) + " " + std::string(result.error().message()));
    return std::move(*result);
}

auto input() -> pb::GameplayInput {
    return {{5},        1, pb::GameplayInputAction::Press, "lane.one", "domain.binding.one",
            "keyboard", {}};
}

struct CarrierFixture final {
    std::vector<std::byte> realtimeBytes;
    pb::GameplayConfiguration configuration;
    std::vector<pb::PlaybackAssetDescriptor> descriptors;
    std::filesystem::path cxcPath;

    explicit CarrierFixture() {
        const auto root =
            std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests/player/fixtures/realtime-carrier";
        realtimeBytes = readCarrierFile(root / "gameplay.capsule.5");
        cxcPath = root / "candidate.cxc";
        std::ifstream configIn{root / "gameplay-configuration.json", std::ios::binary};
        if (!configIn)
            throw std::runtime_error("missing carrier configuration");
        const std::string configText{std::istreambuf_iterator<char>{configIn}, {}};
        configuration = ok(pb::decodeGameplayConfiguration(
            configText,
            pb::GameplayConfigurationDecodeBudget{1U << 20, 64, 1U << 16, 10000, 1000, true}));
        configuration.sourceClass = "keyboard";
        configuration.mappingId = "mapping";
        configuration.mappingVersion = "v1";
        configuration.domains = {{"domain.binding.one", {1, 1}, -100, 100, true}};
    }
    auto source() const -> core::Result<pb::PlaybackSource> {
        return cuexis::playback::experimental::fromCxcFileGameplayEntry(
            cxcPath, "assets/charts/aa-main.cuexis.chart.json.capsule.5", configuration,
            pb::GameplayConfigurationDecodeBudget{1U << 20, 64, 1U << 16, 10000, 1000, true},
            pb::GameplayGraphDecodeBudget{1U << 20, 64, 1U << 16, 10000, 1000, 1000, 1U << 16},
            pb::GameplayPrepareIntent::Presentation);
    }
    auto load(pb::PlaybackSession& session) const -> void {
        auto entry = ok(source());
        auto pending = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
        REQUIRE(pending);
        REQUIRE(session.commit(std::move(*pending)));
    }
    auto caps() const -> pb::PlaybackCapabilitySet {
        pb::PlaybackCapabilitySet value{
            1,
            {"cuexis.chart.v5", "cuexis.animation.clip.v2", "cuexis.animation.layers.v1",
             "cuexis.behavior.event.v2", "cuexis.material.snapshot.v1",
             "cuexis.render.visibility.v1", "cuexis.source.cxt.v2", "cuexis.source.cxc.v1"}};
        value.ids.push_back("cuexis.gameplay.rpa.v1");
        return value;
    }
    static auto clock() -> pb::ClockObservation {
        return {"test.clock",
                1,
                1,
                0,
                1000,
                0,
                pb::ClockFramePosition{3000000, 1000000},
                pb::ClockFramePosition{3000000, 1000000},
                {},
                pb::ClockPlaybackState::Playing,
                pb::ClockQuality::Exact,
                false,
                false,
                false};
    }
    static auto mapping() -> pb::ClockMappingConfiguration {
        return {{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    }
};
} // namespace
TEST_CASE("rr_session_control P4-11 real host waiting advance seals from capture once",
          "[rpa][rr-session-control][p4-11][realtime][settlement]") {
    CarrierFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    // The carrier fixture's windowCloseThreshold is 3 ticks. A fixed 1000us lead on the
    // injectable worker clock keeps the waiting horizon past the capture frontier even when
    // host and worker sample the same real instant; no timing depends on thread scheduling.
    constexpr std::int64_t workerClockLeadUs = 1000;
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    std::atomic<unsigned> stopDispatches{};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (std::holds_alternative<detail::SessionStop>(command))
            ++stopDispatches;
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::optional<playback::detail::CompletedRun> completed;
    std::vector<pb::GameplaySettlementEvent> events;
    std::vector<pb::GameplayRunKey> eventRuns;
    events.reserve(8);
    eventRuns.reserve(8);
    unsigned finished{};
    std::size_t eventsAtFinish{};
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](pb::GameplayRunKey run, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary&) {
        events.push_back(std::move(event));
        eventRuns.push_back(run);
    };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        REQUIRE_FALSE(completed.has_value());
        eventsAtFinish = events.size();
        ++finished;
        completed = std::move(run);
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(fixture.source());
    if (const auto loaded = (*host)->load(std::move(source)); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        for (const auto& entry : loaded.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
        REQUIRE(loaded);
    }
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = (*host)->advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == pb::GameplayAdvanceDisposition::Waiting);
    REQUIRE(waiting->verifiedExclusive);
    const auto inputTick = waiting->verifiedExclusive->value;
    REQUIRE(waiting->request.horizon.value >= inputTick);
    CHECK(waiting->request.horizon.value - inputTick >= workerClockLeadUs);
    // Derive the capture ticks from the verified frontier instead of a fixed offset near the
    // initial clock: even with zero host/worker sampling gap both remain inside the horizon.
    auto event = input();
    event.observationTick = {inputTick};
    event.sequence = 1;
    REQUIRE((*host)->capture(event));
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {inputTick + 1};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));
    auto sealedClock = clock;
    sealedClock.publicationSequence = clock.publicationSequence + 1;
    sealedClock.sampleMonotonicUs = nowUs();
    sealedClock.validUntilMonotonicUs = sealedClock.sampleMonotonicUs + 1000000;
    sealedClock.source = pb::ClockFramePosition{5000000, 1000000};
    sealedClock.presented = sealedClock.source;
    auto executed = (*host)->advance(sealedClock);
    REQUIRE(executed);
    CHECK(executed->disposition == pb::GameplayAdvanceDisposition::Executed);
    // Capture settlement publishes the sealed event prefix immediately, while the natural score
    // is retained for the outer owner to confirm.
    REQUIRE_FALSE(events.empty());
    REQUIRE(eventRuns.size() == events.size());
    for (const auto& run : eventRuns) {
        CHECK(run.sessionScope == (*host)->context().sessionScope);
        CHECK(run.runEpoch == (*host)->context().runEpoch);
    }
    REQUIRE((*host)->naturalSettled());
    CHECK(finished == 0);
    CHECK_FALSE(completed.has_value());
    CHECK_FALSE((*host)->completedRun());
    CHECK(stopDispatches.load() == 0);

    // The outer confirmation hands the retained score over exactly once and does not post a
    // duplicate StopCut for the already naturally settled run.
    REQUIRE((*host)->stop(pb::GameplayTick{5000000}));
    REQUIRE(completed.has_value());
    CHECK(finished == 1);
    CHECK(eventsAtFinish == events.size());
    CHECK(eventsAtFinish > 0);
    CHECK(completed->run.sessionScope == (*host)->context().sessionScope);
    CHECK(completed->run.runEpoch == (*host)->context().runEpoch);
    CHECK(std::holds_alternative<pb::GameplayNormalizedScoreResult>(completed->result));
    REQUIRE((*host)->completedRun().has_value());
    CHECK((*host)->completedRun()->run == completed->run);
    CHECK(stopDispatches.load() == 0);
    REQUIRE(player::HostSettlementTestAccess::owns(**host));
    auto later = sealedClock;
    later.publicationSequence = sealedClock.publicationSequence + 1;
    later.source = pb::ClockFramePosition{6000000, 1000000};
    later.presented = later.source;
    static_cast<void>((*host)->advance(later));
    CHECK(player::HostSettlementTestAccess::owns(**host));
    CHECK(finished == 1);
    CHECK(stopDispatches.load() == 0);
    REQUIRE((*host)->close());
    CHECK(finished == 1);
    CHECK(stopDispatches.load() == 0);
}

TEST_CASE("rr_session_control P4-13 keepRun pause resume keeps the run and owner P slot",
          "[rpa][rr-session-control][p4-13][realtime][pause]") {
    CarrierFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options();
    settings.session.monotonicNow = [nowUs] { return nowUs(); };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    std::atomic<bool> resumeSettlementSeen{};
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (std::holds_alternative<detail::SessionResumeSettlement>(command))
            resumeSettlementSeen = true;
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    std::optional<playback::detail::CompletedRun> completed;
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onRunFinished = [&](playback::detail::CompletedRun&& run) {
        REQUIRE_FALSE(completed.has_value());
        completed = std::move(run);
    };
    auto host = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(host);
    auto source = ok(fixture.source());
    if (const auto loaded = (*host)->load(std::move(source)); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        for (const auto& entry : loaded.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
        REQUIRE(loaded);
    }
    auto clock = fixture.clock();
    clock.segment = (*host)->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto first = (*host)->advance(clock);
    REQUIRE(first);
    CHECK(first->disposition == pb::GameplayAdvanceDisposition::Waiting);
    auto press = input();
    press.observationTick = {4000000};
    press.sequence = 1;
    REQUIRE((*host)->capture(press));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = pb::ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    if (const auto pausedResult = (*host)->pause(pauseClock); !pausedResult) {
        UNSCOPED_INFO(pausedResult.error().code() << ": " << pausedResult.error().message());
        for (const auto& entry : pausedResult.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
        REQUIRE(pausedResult);
    }
    CHECK((*host)->state() == playback::detail::HostState::paused);
    CHECK(player::HostSettlementTestAccess::owns(**host));
    const auto paused = (*host)->context();

    auto resumeClock = pauseClock;
    resumeClock.segment = pauseClock.segment + 1;
    resumeClock.publicationSequence = pauseClock.publicationSequence + 1;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = pb::ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    REQUIRE((*host)->resume(player::ExecutionHost::ClockSource{
        [&](const playback::HostContext&) -> core::Result<playback::ClockObservation> {
            return resumeClock;
        }}));
    CHECK(resumeSettlementSeen.load());
    const auto resumed = (*host)->context();
    CHECK(resumed.sessionScope == paused.sessionScope);
    CHECK(resumed.runEpoch == paused.runEpoch);
    CHECK(resumed.clockSegment == paused.clockSegment + 1);
    CHECK(player::HostSettlementTestAccess::owns(**host));

    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {6500000};
    release.sequence = 2;
    REQUIRE((*host)->capture(release));
    auto releaseClock = resumeClock;
    releaseClock.publicationSequence = resumeClock.publicationSequence + 1;
    releaseClock.sampleMonotonicUs = nowUs();
    releaseClock.validUntilMonotonicUs = releaseClock.sampleMonotonicUs + 1000000;
    releaseClock.source = pb::ClockFramePosition{6500000, 1000000};
    releaseClock.presented = releaseClock.source;
    static_cast<void>((*host)->advance(releaseClock));
    // This fixture does not expose the card's (4,7)->(4,8) Retry path or a StopCut that seals
    // exactly through the captured release tick. Context continuity and the owner P slot are
    // asserted here; the CompletedRun run-key assertion is recorded as unverified for P4-13.
    REQUIRE((*host)->close());
}
TEST_CASE("rr_session_control P4-05 real owner StopCut uses the reported ingress upper bound",
          "[rpa][rr-session-control][p4-05][stop][ingress]") {
    CarrierFixture fixture;
    pb::PlaybackSession session{fixture.caps()};
    fixture.load(session);
    const pb::GameplayExecutionContext execution{1, 1, 1};
    REQUIRE(cuexis::playback::experimental::beginRealtimeGameplay(
        session, {1000, 100, 64, "", true}, fixture.mapping(), execution, "test.clock"));
    auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
    const auto clock = fixture.clock();
    const auto empty = ok(pb::experimental::queryGameplayStopCut(session));
    REQUIRE(empty.run.sessionScope != 0);
    CHECK_FALSE(empty.acceptedThrough.has_value());
    const auto closedBatch = [](std::uint64_t sequence) {
        auto occurrence = input();
        // CLK-02 layering: six unmatched releases at 10..60, then release@89 and the
        // matching press@90. Their observed ticks are +1 and all remain <= Stop C=100.
        occurrence.observationTick = {static_cast<std::int64_t>(sequence < 6    ? 10 + sequence * 10
                                                                : sequence == 6 ? 89
                                                                                : 90)};
        occurrence.sequence = sequence + 1;
        occurrence.action =
            sequence == 7 ? pb::GameplayInputAction::Press : pb::GameplayInputAction::Release;
        const auto originalTick = pb::GameplayTick{occurrence.observationTick.value};
        return pb::GameplayClosedBatch{originalTick,
                                       pb::GameplayTick{originalTick.value + 1},
                                       sequence,
                                       0,
                                       1,
                                       1,
                                       {{occurrence, 0}},
                                       false,
                                       0};
    };
    REQUIRE(pb::experimental::deliverGameplayCapture(session, {execution, 0, closedBatch(0)}, clock,
                                                     0));
    const auto first = ok(pb::experimental::queryGameplayStopCut(session));
    REQUIRE(first.acceptedThrough.has_value());
    CHECK(*first.acceptedThrough == 0);
    for (std::uint64_t sequence = 1; sequence != 8; ++sequence) {
        REQUIRE(pb::experimental::deliverGameplayCapture(
            session, {execution, sequence, closedBatch(sequence)}, clock, 0));
    }
    const pb::GameplayCaptureDelivery prefix{execution, 8, pb::GameplayCapturePrefix{{3000000}}};
    REQUIRE(pb::experimental::captureGameplayDelivery(session, prefix, clock, 0, buffer));
    auto settled = pb::experimental::requestGameplayAdvanceSettlement(
        session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
    if (!settled)
        UNSCOPED_INFO(settled.error().code() << ": " << settled.error().message());
    REQUIRE(settled);
    const auto query = ok(pb::experimental::queryGameplayStopCut(session));
    REQUIRE(query.run.sessionScope != 0);
    // Eight accepted records use inclusive ingress sequences 0..7; delivery sequence 8 is a
    // prefix and must not move the input cursor.
    REQUIRE(query.acceptedThrough.has_value());
    CHECK(*query.acceptedThrough == 7);
    auto stopped = pb::experimental::advanceGameplayStopCut(
        session, {query.run, query.acceptedThrough, pb::GameplayTick{3000050}}, buffer);
    REQUIRE(stopped);
    CHECK(stopped->status == pb::GameplayAdvanceStatus::Completed);
    CHECK(stopped->run == query.run);
}

namespace {

// Deterministic audio-owner dispatch gate used by the RR-F525 audio-pending cases. The hook runs on
// the audio owner thread; the host pump callback and the test observe and release it.
struct AudioDispatchGate final {
    std::atomic<bool> armed{};
    std::atomic<bool> entered{};
    std::atomic<bool> release{};

    void block(AudioWorkerCommandKind kind) {
        if (!armed.load(std::memory_order_acquire) || kind != AudioWorkerCommandKind::fence)
            return;
        entered.store(true, std::memory_order_release);
        const auto guard = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (!release.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < guard)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
};

// A real audio-bearing project plus legacy gameplay content: the only in-repo fixture that both
// enters the realtime owner (so Pause issues an audio fence) and carries a main-music lease (so the
// audio worker exists). Compiled carriers keep the settlement P slot but have no audio lease.
auto fixtureBytes(const std::filesystem::path& path) -> std::vector<std::byte> {
    std::ifstream in{path, std::ios::binary};
    REQUIRE(in);
    std::string text{std::istreambuf_iterator<char>{in}, {}};
    std::vector<std::byte> bytes(text.size());
    std::memcpy(bytes.data(), text.data(), text.size());
    return bytes;
}

// Same chart identity as test_support::presentation(), with a main-music lease added so the real
// audio owner exists next to the legacy gameplay content.
auto audioPresentation() -> pb::PlaybackSource {
    const auto projectAssets =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project/assets";
    const auto music = fixtureBytes(std::filesystem::path{CUEXIS_SOURCE_DIR} /
                                    "assets/projects/stage1d_project/assets/audio/main.wav");
    auto provider = content::MemoryContentProvider::create(
        {{"main", "meshes/triangle.mesh.bin",
          fixtureBytes(projectAssets / "meshes/triangle.mesh.bin")},
         {"main", "materials/opaque.material.bin",
          fixtureBytes(projectAssets / "materials/opaque.material.bin")},
         {"main", "audio/main.wav", music}});
    if (!provider) {
        UNSCOPED_INFO(provider.error().code() << ": " << provider.error().message());
        REQUIRE(provider);
    }
    std::string chartJson = R"({"format":"cuexis.chart","version":2,
    "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
    "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
    "audio":{"version":1,"mainMusic":{"domain":"asset","id":"audio.main"}},
    "camera":{"type":"perspective","fovY":60,"near":0.1,"far":1000,
    "pitch":0,"yaw":0,"roll":0,"defaultTransform":{"position":[0,0,-10]}},
    "templates":[],"behaviors":[],"objects":[{"id":"019b0000-0000-7abc-8def-000000000002","parent":null,
    "components":{"cuexis.transform":{"version":1,"position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]},
    "cuexis.renderable":{"version":1,"mesh":{"domain":"asset","id":"mesh"},"material":{"domain":"asset","id":"material"}}},"extensions":{}}],
    "requiredExtensions":[],"extensions":{}})";
    auto source = pb::PlaybackSource::fromTypedProject(
        {.sourceId = "gameplay-presentation",
         .chartJson = std::move(chartJson),
         .assets = {{.id = "mesh",
                     .type = pb::PlaybackAssetType::Mesh,
                     .rootId = "main",
                     .logicalSource = "meshes/triangle.mesh.bin"},
                    {.id = "material",
                     .type = pb::PlaybackAssetType::Material,
                     .rootId = "main",
                     .logicalSource = "materials/opaque.material.bin"},
                    {.id = "audio.main",
                     .type = pb::PlaybackAssetType::Audio,
                     .rootId = "main",
                     .logicalSource = "audio/main.wav"}}},
        std::move(*provider));
    if (!source) {
        UNSCOPED_INFO(source.error().code() << ": " << source.error().message());
        REQUIRE(source);
    }
    return std::move(*source);
}

struct AudioProjectFixture final {
    test_support::SessionTestContent gameplay;
    AudioProjectFixture() {
        test_support::rpa(gameplay, mapping());
    }
    [[nodiscard]] static auto mapping() -> ClockMappingConfiguration {
        return {{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    }
    [[nodiscard]] auto source() -> pb::PlaybackSource {
        return audioPresentation();
    }
};

auto audioRealtimeSettings() -> player::ExecutionHostOptions {
    auto settings = options();
    settings.sourceMode = PlaybackMode::HostClock;
    settings.realtime = playback::detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                               AudioProjectFixture::mapping(),
                                                               GameplayExecutionContext{1, 1, 1},
                                                               "test.clock"};
    return settings;
}

const auto steadyNowUs = [] {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
};

auto pauseClockAfter(const ClockObservation& clock) -> ClockObservation {
    auto result = clock;
    result.publicationSequence = clock.publicationSequence + 1;
    result.sampleMonotonicUs = steadyNowUs();
    result.validUntilMonotonicUs = result.sampleMonotonicUs + 1000000;
    result.source = ClockFramePosition{5000000, 1000000};
    result.presented = result.source;
    return result;
}

auto runningClock(const player::ExecutionHost& host) -> ClockObservation {
    auto clock = CarrierFixture::clock();
    clock.segment = host.context().clockSegment;
    clock.sampleMonotonicUs = steadyNowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    return clock;
}

} // namespace

TEST_CASE("rr_session_control audio pending holds the Pause without failing the host",
          "[rpa][rr-session-control][f525][audio][control-pending]") {
    AudioProjectFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    AudioDispatchGate gate;
    auto settings = audioRealtimeSettings();
    settings.session.monotonicNow = [] { return steadyNowUs(); };
    settings.audio.beforeDispatchForTest = [&](std::uint64_t, const AudioWorkerCommand& command) {
        gate.block(command.kind);
    };
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    player::ExecutionHost* hostPointer = nullptr;
    bool runningWhileBlocked{}, audioWhileBlocked{}, publicationWhileBlocked{},
        failedWhileBlocked{};
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        if (gate.entered.load(std::memory_order_acquire) &&
            !gate.release.load(std::memory_order_acquire)) {
            // The audio fence is in flight and the Pause control is accepted and preparing, so the
            // owner must stay alive and publish instead of reporting a premature failure.
            const auto state = hostPointer->state();
            runningWhileBlocked = state == playback::detail::HostState::running ||
                                  state == playback::detail::HostState::controlPreparing;
            audioWhileBlocked = hostPointer->hasAudio();
            publicationWhileBlocked = bool(hostPointer->audioPublication());
            failedWhileBlocked = hostPointer->failedUnrecovered();
            gate.release.store(true, std::memory_order_release);
        }
        return {};
    };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    hostPointer = host.get();
    if (const auto loaded = host->load(fixture.source(), fixture.gameplay.content()); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        REQUIRE(loaded);
    }
    REQUIRE(host->hasAudio());
    const auto clock = runningClock(*host);

    gate.armed.store(true, std::memory_order_release);
    const auto paused = host->pause(pauseClockAfter(clock));
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        REQUIRE(paused);
    }
    gate.armed.store(false, std::memory_order_release);
    CHECK(gate.entered.load());
    CHECK(runningWhileBlocked);
    CHECK(audioWhileBlocked);
    CHECK(publicationWhileBlocked);
    CHECK_FALSE(failedWhileBlocked);
    CHECK(host->state() == playback::detail::HostState::paused);
    CHECK(host->hasAudio());
    CHECK(host->audioPublication());
    const auto closed = host->close();
    if (!closed) {
        UNSCOPED_INFO(closed.error().code() << ": " << closed.error().message());
        for (const auto& context : closed.error().context())
            UNSCOPED_INFO(context.key << "=" << context.value);
    }
    REQUIRE(closed);
}

TEST_CASE("rr_session_control audio pending drains through the budget after release",
          "[rpa][rr-session-control][f525][audio][control-pending][budget]") {
    AudioProjectFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    AudioDispatchGate gate;
    std::atomic<std::int64_t> logicalNs{};
    std::atomic<bool> advanceClock{};
    auto settings = audioRealtimeSettings();
    settings.replyDeadline = std::chrono::milliseconds{50};
    settings.session.monotonicNow = [] { return steadyNowUs(); };
    settings.audio.beforeDispatchForTest = [&](std::uint64_t, const AudioWorkerCommand& command) {
        gate.block(command.kind);
    };
    auto wired = ports(pumps);
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{std::chrono::nanoseconds{logicalNs.load()}};
    };
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        // Only the blocked audio fence moves the logical clock, so the ordinary Pause deadline
        // expires deterministically while every other owner reply stays responsive.
        if (advanceClock.load(std::memory_order_acquire) &&
            gate.entered.load(std::memory_order_acquire))
            logicalNs.fetch_add(10'000'000, std::memory_order_acq_rel);
        return {};
    };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    if (const auto loaded = host->load(fixture.source(), fixture.gameplay.content()); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        REQUIRE(loaded);
    }
    REQUIRE(host->hasAudio());
    const auto clock = runningClock(*host);

    advanceClock.store(true, std::memory_order_release);
    gate.armed.store(true, std::memory_order_release);
    const auto blocked = host->pause(pauseClockAfter(clock));
    advanceClock.store(false, std::memory_order_release);
    gate.armed.store(false, std::memory_order_release);
    REQUIRE_FALSE(blocked);
    CHECK(blocked.error().code() == "host.rpa.control_pending");
    REQUIRE(gate.entered.load());
    // The timed-out audio fence is a real in-flight audio job, not a session job.
    CHECK(host->testHasPendingAudioJob());
    CHECK_FALSE(host->testHasPendingSessionJob());
    CHECK(host->failedUnrecovered());
    CHECK(host->hasAudio());

    // While the owner is still blocked the budget drains without a premature terminal error.
    for (int attempt = 0; attempt != 3; ++attempt) {
        const auto observed = host->advance(clock);
        REQUIRE_FALSE(observed);
        CHECK(observed.error().code() == "host.rpa.control_pending");
    }
    CHECK(host->testHasPendingAudioJob());
    CHECK(host->hasAudio());

    gate.release.store(true, std::memory_order_release);
    host->waitFor(std::chrono::milliseconds{200});
    // The wait only observes the reply; the job must still be owned until the budget drains it.
    CHECK(host->testHasPendingAudioJob());
    const auto drained = host->advance(clock);
    REQUIRE_FALSE(drained);
    CHECK(drained.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(host->testHasPendingAudioJob());
    CHECK(host->audioPublication());
    // The audio wait returned normally and the owner is still alive. Close must retire the
    // abandoned Pause without publishing the cleanup-only renderer generation as a new identity.
    const auto closed = host->close();
    if (!closed) {
        UNSCOPED_INFO(closed.error().code() << ": " << closed.error().message());
        for (const auto& context : closed.error().context())
            UNSCOPED_INFO(context.key << "=" << context.value);
    }
    REQUIRE(closed);
}

TEST_CASE("rr_session_control audio pending reaches the 1,024 drain cap within the wall budget",
          "[rpa][rr-session-control][f525][audio][control-pending][budget][cap]") {
    AudioProjectFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    AudioDispatchGate gate;
    std::atomic<std::int64_t> logicalNs{};
    std::atomic<bool> advanceClock{};
    auto settings = audioRealtimeSettings();
    settings.replyDeadline = std::chrono::milliseconds{50};
    settings.session.monotonicNow = [] { return steadyNowUs(); };
    settings.audio.beforeDispatchForTest = [&](std::uint64_t, const AudioWorkerCommand& command) {
        gate.block(command.kind);
    };
    auto wired = ports(pumps);
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{std::chrono::nanoseconds{logicalNs.load()}};
    };
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        if (advanceClock.load(std::memory_order_acquire) &&
            gate.entered.load(std::memory_order_acquire))
            logicalNs.fetch_add(10'000'000, std::memory_order_acq_rel);
        return {};
    };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    if (const auto loaded = host->load(fixture.source(), fixture.gameplay.content()); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        REQUIRE(loaded);
    }
    REQUIRE(host->hasAudio());
    const auto clock = runningClock(*host);

    advanceClock.store(true, std::memory_order_release);
    gate.armed.store(true, std::memory_order_release);
    const auto blocked = host->pause(pauseClockAfter(clock));
    advanceClock.store(false, std::memory_order_release);
    gate.armed.store(false, std::memory_order_release);
    REQUIRE_FALSE(blocked);
    REQUIRE(gate.entered.load());
    CHECK(host->testHasPendingAudioJob());
    CHECK(host->hasAudio());

    // The injected clock is frozen after the Pause timeout, so the wall-clock budget stays at zero
    // and only the 1,024-attempt cap can end the loop.
    const auto started = std::chrono::steady_clock::now();
    std::uint32_t drainedAttempts = 0;
    std::optional<core::Error> terminal;
    for (int attempt = 0; attempt != 4096 && !terminal; ++attempt) {
        const auto observed = host->advance(clock);
        if (observed) {
            FAIL("advance returned a decision while the audio job stayed blocked");
        } else if (observed.error().code() == "host.rpa.control_pending") {
            ++drainedAttempts;
        } else {
            terminal = observed.error();
        }
    }
    const auto elapsed = std::chrono::steady_clock::now() - started;
    REQUIRE(terminal.has_value());
    CHECK(terminal->code() == "host.rpa.control_pending_exhausted");
    // One attempt does not exceed the cap, so the first 1,024 observations stay retryable.
    CHECK(drainedAttempts == 1024);
    CHECK(elapsed < std::chrono::seconds{1});
    CHECK(host->failedUnrecovered());
    CHECK(host->testHasPendingAudioJob());
    CHECK(host->hasAudio());

    gate.release.store(true, std::memory_order_release);
    host->waitFor(std::chrono::milliseconds{200});
    // The wait only observes the reply; the budget below is the component that owns the job.
    CHECK(host->testHasPendingAudioJob());
    const auto drained = host->advance(clock);
    REQUIRE_FALSE(drained);
    CHECK(drained.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(host->testHasPendingAudioJob());
    CHECK(host->audioPublication());
    // The drain completed and Close must retire the abandoned Pause with the same preserved
    // confirmed identity as the release case above.
    const auto closed = host->close();
    if (!closed) {
        UNSCOPED_INFO(closed.error().code() << ": " << closed.error().message());
        for (const auto& context : closed.error().context())
            UNSCOPED_INFO(context.key << "=" << context.value);
    }
    REQUIRE(closed);
}

TEST_CASE("rr_session_control pending session job drains without touching the audio owner",
          "[rpa][rr-session-control][f525][session][control-pending][budget]") {
    presentation_renderer::TestPresentationRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<bool> gateArmed{};
    std::atomic<bool> gateRelease{};
    std::atomic<std::int64_t> logicalNs{};
    auto settings = options();
    settings.replyDeadline = std::chrono::milliseconds{50};
    settings.session.beforeDispatch = [&](std::uint64_t, const SessionCommand&) {
        if (!gateArmed.load(std::memory_order_acquire))
            return;
        const auto guard = std::chrono::steady_clock::now() + std::chrono::seconds{10};
        while (!gateRelease.load(std::memory_order_acquire) &&
               std::chrono::steady_clock::now() < guard)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
    };
    auto wired = ports(pumps);
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{std::chrono::nanoseconds{logicalNs.load()}};
    };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(test_support::presentation()));
    CHECK_FALSE(host->hasAudio());
    auto frame = host->sample(0, {0, 0, host->context().clockSegment}, false);
    REQUIRE(frame);
    REQUIRE(host->present(*frame));
    frame->payload.reset();

    gateArmed.store(true, std::memory_order_release);
    REQUIRE(host->testPostPendingObservation());
    CHECK(host->testHasPendingSessionJob());
    CHECK_FALSE(host->testHasPendingAudioJob());
    // Move past the 50 ms owner reply deadline; each retry then drains the blocked session job.
    logicalNs.store(100'000'000, std::memory_order_release);
    for (int attempt = 0; attempt != 3; ++attempt) {
        const auto observed = host->trySample(attempt + 1, {}, false);
        REQUIRE_FALSE(observed);
        CHECK(observed.error().code() == "host.rpa.control_pending");
        CHECK_FALSE(host->failedUnrecovered());
        CHECK(host->state() == playback::detail::HostState::running);
    }
    CHECK(host->testHasPendingSessionJob());
    CHECK_FALSE(host->testHasPendingAudioJob());

    gateArmed.store(false, std::memory_order_release);
    gateRelease.store(true, std::memory_order_release);
    host->waitFor(std::chrono::milliseconds{200});
    const auto drained = host->trySample(4, {}, false);
    REQUIRE_FALSE(drained);
    CHECK(drained.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(host->testHasPendingSessionJob());
    CHECK_FALSE(host->testHasPendingAudioJob());
    CHECK_FALSE(host->failedUnrecovered());
    // The session path stays live: once the job is drained the next sample proceeds normally.
    const auto progressed = host->trySample(5, {}, false);
    REQUIRE(progressed);
    CHECK_FALSE(host->failedUnrecovered());
    static_cast<void>(host->close());
}

TEST_CASE("rr_session_control timed out Stop cleanup delivers the sealed prefix before ACK",
          "[rpa][rr-session-control][cleanup][stop][timeout][ack]") {
    CarrierFixture fixture;
    SessionControlRenderer renderer;
    std::atomic<unsigned> pumps{};
    const auto nowUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    std::mutex gateMutex;
    std::condition_variable gateSignal;
    bool gateEntered = false;
    bool gateOpen = false;
    std::atomic<unsigned> stopDispatches{};
    std::vector<pb::GameplaySettlementEvent> delivered;
    delivered.reserve(8);
    std::size_t eventsAtStopAck{};
    unsigned stopAcks{};
    std::atomic<std::uint64_t> dispatchedStopJob{};
    const auto logicalStartNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                    std::chrono::steady_clock::now().time_since_epoch())
                                    .count();
    std::atomic<std::int64_t> logicalNs{logicalStartNs};
    std::atomic<bool> timedOutOnce{};

    auto settings = options();
    settings.replyDeadline = std::chrono::milliseconds{50};
    constexpr std::int64_t workerClockLeadUs = 1000;
    settings.session.monotonicNow = [nowUs, workerClockLeadUs] {
        return nowUs() + workerClockLeadUs;
    };
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.session.beforeDispatch = [&](std::uint64_t id, const detail::SessionCommand& command) {
        if (!std::holds_alternative<detail::SessionStop>(command))
            return;
        dispatchedStopJob.store(id, std::memory_order_release);
        ++stopDispatches;
        std::unique_lock lock{gateMutex};
        gateEntered = true;
        gateSignal.notify_all();
        gateSignal.wait_for(lock, std::chrono::seconds{10}, [&] { return gateOpen; });
    };
    settings.session.replyAcknowledged = [&](std::uint64_t id) {
        if (id == dispatchedStopJob.load(std::memory_order_acquire)) {
            eventsAtStopAck = delivered.size();
            ++stopAcks;
        }
    };
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    auto wired = ports(pumps);
    wired.now = [&] {
        return std::chrono::steady_clock::time_point{
            std::chrono::nanoseconds{logicalNs.load(std::memory_order_acquire)}};
    };
    wired.pumpMain = [&]() -> core::Result<void> {
        ++pumps;
        bool entered = false;
        {
            std::lock_guard lock{gateMutex};
            entered = gateEntered;
        }
        // Once the real Stop command is blocked on the worker, one logical jump past the 50 ms
        // Player deadline makes awaitSession time out without racing worker dispatch.
        if (entered && !timedOutOnce.exchange(true, std::memory_order_acq_rel))
            logicalNs.fetch_add(100'000'000, std::memory_order_acq_rel);
        return {};
    };
    wired.onSettlement = [&](pb::GameplayRunKey, pb::GameplaySettlementEvent event,
                             const pb::GameplaySettlementDictionary&) {
        delivered.push_back(event);
    };

    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    auto source = ok(fixture.source());
    if (const auto loaded = host->load(std::move(source)); !loaded) {
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
        for (const auto& entry : loaded.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
        REQUIRE(loaded);
    }
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

    auto clock = fixture.clock();
    clock.segment = host->context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = host->advance(clock);
    REQUIRE(waiting);
    REQUIRE(waiting->disposition == pb::GameplayAdvanceDisposition::Waiting);
    REQUIRE(waiting->verifiedExclusive.has_value());
    const auto inputTick = waiting->verifiedExclusive->value;
    REQUIRE(waiting->request.horizon.value >= inputTick);
    CHECK(waiting->request.horizon.value - inputTick >= workerClockLeadUs);
    auto press = input();
    press.observationTick = {inputTick};
    press.sequence = 1;
    REQUIRE(host->capture(press));
    auto release = input();
    release.action = pb::GameplayInputAction::Release;
    release.observationTick = {inputTick + 1};
    release.sequence = 2;
    REQUIRE(host->capture(release));

    auto stopClock = clock;
    stopClock.publicationSequence = clock.publicationSequence + 1;
    stopClock.sampleMonotonicUs = nowUs();
    stopClock.validUntilMonotonicUs = stopClock.sampleMonotonicUs + 1000000;
    stopClock.source = pb::ClockFramePosition{5000000, 1000000};
    stopClock.presented = stopClock.source;

    // The real public Stop runs its capture cut/flush, transfers the owning P slot to the worker
    // and times out through awaitSession while the worker gate holds the reply.
    const auto cutoff = pb::GameplayTick{waiting->request.horizon.value + 1};
    const auto stopped =
        host->stop(cutoff, [&](const playback::HostContext&) -> core::Result<pb::ClockObservation> {
            return stopClock;
        });
    REQUIRE_FALSE(stopped);
    CHECK(stopped.error().code() == "host.rpa.control_pending");
    CHECK(stopDispatches.load() == 1);
    REQUIRE(host->testHasPendingSessionJob());
    CHECK_FALSE(host->testHasPendingAudioJob());
    CHECK(delivered.empty());
    REQUIRE(dispatchedStopJob.load() != 0);

    {
        std::unique_lock lock{gateMutex};
        CHECK(gateEntered);
        gateOpen = true;
    }
    gateSignal.notify_all();
    // The real worker still owns the timed-out Stop; let it reach its terminal reply, but do not
    // poll or acknowledge it here. cleanup() must perform both in delivery-before-ACK order.
    host->waitFor(std::chrono::milliseconds{5000});
    REQUIRE(host->testHasPendingSessionJob());
    CHECK(delivered.empty());

    const auto closed = host->close();
    if (!closed) {
        UNSCOPED_INFO(closed.error().code() << ": " << closed.error().message());
        for (const auto& entry : closed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(closed);
    CHECK(stopDispatches.load() == 1);
    CHECK(stopAcks == 1);
    REQUIRE_FALSE(delivered.empty());
    // replyAcknowledged runs inside cleanup's terminal ACK. It must observe the whole sealed prefix
    // already delivered, and a second close must neither resend the Stop nor duplicate the prefix.
    CHECK(eventsAtStopAck > 0);
    CHECK(eventsAtStopAck == delivered.size());
    const auto deliveredAfterFirstClose = delivered.size();

    REQUIRE(host->close());
    CHECK(stopDispatches.load() == 1);
    CHECK(stopAcks == 1);
    CHECK(delivered.size() == deliveredAfterFirstClose);
}
