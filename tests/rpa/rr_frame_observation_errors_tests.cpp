// RR-F135 observation bridge error classification and fault injection. The test exercises the
// exact production catch paths: allocation faults are injected at their real allocation points,
// capacity exhaustion is reached through the measured configure budget, and non-fatal observation
// loss must not stop the owner. The sustained-OOM case uses the F135 allocation probe so the
// delivery path itself must copy its Error with zero allocations.

#include "../support/f135_allocation_probe.hpp"
#include "rpa_b4_fixture.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <new>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {

using cuexis::playback::detail::FaultSlot;
using cuexis::playback::detail::FeedbackId;
using cuexis::playback::detail::FeedbackObservation;
using cuexis::playback::detail::FeedbackStatus;
using cuexis::playback::detail::FrameEnvelope;
using cuexis::playback::detail::frameObservationInjectedFaultAttempts;
using cuexis::playback::detail::FrameObservationLedger;
using cuexis::playback::detail::PresentReceipt;
using cuexis::playback::detail::PresentStatus;
using Interval = FrameObservationLedger::CoverageInterval;

class ThrowingRenderer final {
  public:
    enum class Mode {
        none,
        submitBadAlloc,
        submitRuntimeError,
        presentBadAlloc,
        presentRuntimeError
    };

    explicit ThrowingRenderer(Mode mode) noexcept : mode_(mode) {}

    [[nodiscard]] auto identity() const noexcept
        -> cuexis::presentation_renderer::RendererIdentity {
        return {7, 1};
    }
    [[nodiscard]] auto submit(const cuexis::playback::FrameSnapshot&)
        -> cuexis::core::Result<cuexis::presentation_renderer::DrawSummary> {
        ++submitCalls;
        if (mode_ == Mode::submitBadAlloc) {
            throw std::bad_alloc{};
        }
        if (mode_ == Mode::submitRuntimeError) {
            throw std::runtime_error{"renderer submit rejected"};
        }
        return cuexis::presentation_renderer::DrawSummary{};
    }
    [[nodiscard]] auto present() -> cuexis::core::Result<void> {
        ++presentCalls;
        if (mode_ == Mode::presentBadAlloc) {
            throw std::bad_alloc{};
        }
        if (mode_ == Mode::presentRuntimeError) {
            throw std::runtime_error{"renderer present rejected"};
        }
        return {};
    }

    int submitCalls{};
    int presentCalls{};

  private:
    Mode mode_{};
};

auto matchingFrame() -> FrameEnvelope {
    FrameEnvelope frame;
    frame.context = rpa_b4_fixture::context();
    frame.context.rendererGeneration = 1;
    frame.frameId = 1;
    frame.projectionScope = 1;
    return frame;
}

auto frameWithId(std::uint64_t frameId) -> FrameEnvelope {
    auto frame = matchingFrame();
    frame.frameId = frameId;
    return frame;
}

template <std::size_t N>
void checkIncomplete(const FrameObservationLedger& ledger,
                     const std::array<Interval, N>& expected) {
    const auto coverage = ledger.coverage();
    REQUIRE(coverage.incomplete.size() == expected.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(coverage.incomplete[i].first == expected[i].first);
        CHECK(coverage.incomplete[i].last == expected[i].last);
    }
}

} // namespace

TEST_CASE("rr_frame_observation_errors", "[rpa][observation][f135]") {
    SECTION("actual allocation failure reports allocation_failed and keeps the failing stage") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE(ledger);

        cuexis::playback::detail::armFrameObservationAllocationFault(FaultSlot::Stage::configure);
        auto configured = ledger->configure(FrameObservationLedger::Limits{});
        REQUIRE_FALSE(configured.has_value());
        CHECK(configured.error().code() == "host.rpa.allocation_failed");
        CHECK(configured.error().isInterned());
        CHECK(configured.error().stage() == FaultSlot::Stage::configure);
        CHECK(ledger->fault().reason == FaultSlot::Reason::allocation);
        CHECK(ledger->fault().stage == FaultSlot::Stage::configure);

        // The same class of failure on a real copy allocation reports the same stable code.
        FeedbackId id{1, 1, 0, 0, "target", "binding"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        cuexis::playback::detail::armFrameObservationAllocationFault(FaultSlot::Stage::query);
        auto queried = ledger->query(id);
        REQUIRE_FALSE(queried.has_value());
        CHECK(queried.error().code() == "host.rpa.allocation_failed");
        CHECK(queried.error().code() != "host.rpa.capacity_exceeded");
        CHECK(queried.error().isInterned());
        CHECK(queried.error().stage() == FaultSlot::Stage::query);
        CHECK(ledger->fault().reason == FaultSlot::Reason::allocation);
        CHECK(ledger->fault().stage == FaultSlot::Stage::query);

        cuexis::playback::detail::armFrameObservationAllocationFault(FaultSlot::Stage::create);
        auto created = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE_FALSE(created.has_value());
        CHECK(created.error().code() == "host.rpa.allocation_failed");
        CHECK(created.error().isInterned());
        CHECK(created.error().stage() == FaultSlot::Stage::create);
    }

    SECTION("measured configuration budget exhaustion keeps capacity_exceeded") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.bytes = 1;
        auto configured = ledger->configure(limits);
        REQUIRE_FALSE(configured.has_value());
        CHECK(configured.error().code() == "host.rpa.capacity_exceeded");
        CHECK(configured.error().code() != "host.rpa.allocation_failed");
        CHECK(configured.error().stage() == FaultSlot::Stage::configure);
        CHECK(ledger->fault().reason == FaultSlot::Reason::capacity);
        CHECK(ledger->fault().stage == FaultSlot::Stage::configure);
    }

    SECTION("non-fatal observation loss leaves Unknown evidence and does not stop the owner") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE(ledger);
        const auto before = ledger->unknownCount();
        cuexis::playback::detail::armFrameObservationAllocationFault(FaultSlot::Stage::feedback);
        FeedbackId lost{1, 1, 0, 0, "target", "lost"};
        auto recorded = ledger->feedback(lost, 0, 10);
        REQUIRE(recorded.has_value());
        CHECK(ledger->unknownCount() > before);
        CHECK(ledger->historyUnavailable());

        // The owner keeps accepting legitimate work; loss is recorded, not converted to success.
        FeedbackId next{1, 2, 0, 0, "target", "next"};
        REQUIRE(ledger->feedback(next, 1, 20).has_value());
        auto context = rpa_b4_fixture::context();
        context.controlSequence = 2;
        REQUIRE(ledger->activate(context, 2).has_value());
    }

    SECTION("submit and present failures are not reported as success") {
        auto frame = matchingFrame();
        ThrowingRenderer badSubmit(ThrowingRenderer::Mode::submitBadAlloc);
        auto failedSubmit = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, badSubmit, [] { return 1; }, std::nullopt);
        REQUIRE(failedSubmit.has_value());
        CHECK(failedSubmit->status == PresentStatus::failed);
        REQUIRE(failedSubmit->cause);
        CHECK(failedSubmit->cause->code() == "host.rpa.allocation_failed");
        CHECK(failedSubmit->cause->isInterned());
        CHECK(badSubmit.submitCalls == 1);
        CHECK(badSubmit.presentCalls == 0);

        ThrowingRenderer otherSubmit(ThrowingRenderer::Mode::submitRuntimeError);
        auto otherFailed = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, otherSubmit, [] { return 2; }, std::nullopt);
        REQUIRE(otherFailed.has_value());
        CHECK(otherFailed->status == PresentStatus::failed);
        REQUIRE(otherFailed->cause);
        CHECK(otherFailed->cause->code() == "host.rpa.device_failed");
        CHECK(otherFailed->cause->code() != "host.rpa.allocation_failed");
        CHECK(otherSubmit.presentCalls == 0);

        ThrowingRenderer badPresent(ThrowingRenderer::Mode::presentBadAlloc);
        auto failedPresent = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, badPresent, [] { return 3; }, std::nullopt);
        REQUIRE(failedPresent.has_value());
        CHECK(failedPresent->status == PresentStatus::failed);
        REQUIRE(failedPresent->cause);
        CHECK(failedPresent->cause->code() == "host.rpa.allocation_failed");
        CHECK(failedPresent->cause->isInterned());
        CHECK(badPresent.submitCalls == 1);
        CHECK(badPresent.presentCalls == 1);

        ThrowingRenderer otherPresent(ThrowingRenderer::Mode::presentRuntimeError);
        auto presentFailed = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, otherPresent, [] { return 4; }, std::nullopt);
        REQUIRE(presentFailed.has_value());
        CHECK(presentFailed->status == PresentStatus::failed);
        REQUIRE(presentFailed->cause);
        CHECK(presentFailed->cause->code() == "host.rpa.device_failed");
        CHECK(otherPresent.presentCalls == 1);
    }

    SECTION("sustained OOM: three deliveries keep code and stage with zero allocations") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "binding"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        const auto attemptsBefore = frameObservationInjectedFaultAttempts();
        const auto unknownBefore = ledger->unknownCount();
        const auto retainedBefore = ledger->retainedAttempts();

        struct Delivery final {
            std::string_view code;
            FaultSlot::Stage stage{};
            bool interned{};
            bool threw{};
            std::uint64_t allocations{};
        };
        std::array<Delivery, 3> deliveries{};

        for (std::size_t attempt = 0; attempt < deliveries.size(); ++attempt) {
            cuexis::playback::detail::armFrameObservationAllocationFault(FaultSlot::Stage::query);
            Delivery& observed = deliveries[attempt];
            {
                const f135_probe::FailScope scope;
                try {
                    auto queried = ledger->query(id);
                    std::optional<cuexis::core::Result<FeedbackObservation>> delivered;
                    delivered.emplace(std::move(queried));
                    auto copy = delivered;
                    observed.code = copy->error().code();
                    observed.stage = copy->error().stage();
                    observed.interned = copy->error().isInterned();
                } catch (...) {
                    observed.threw = true;
                }
                observed.allocations = f135_probe::attemptCount();
            }
            CHECK_FALSE(observed.threw);
            CHECK(observed.allocations == 0);
            // The preallocated slot names the same failure after every delivery attempt.
            CHECK(ledger->fault().reason == FaultSlot::Reason::allocation);
            CHECK(ledger->fault().stage == FaultSlot::Stage::query);
        }

        for (const auto& delivery : deliveries) {
            CHECK(delivery.code == "host.rpa.allocation_failed");
            CHECK(delivery.stage == FaultSlot::Stage::query);
            CHECK(delivery.interned);
        }
        CHECK(deliveries[0].code == deliveries[1].code);
        CHECK(deliveries[1].code == deliveries[2].code);
        CHECK(deliveries[0].stage == deliveries[2].stage);
        CHECK(frameObservationInjectedFaultAttempts() == attemptsBefore + deliveries.size());
        CHECK(ledger->unknownCount() == unknownBefore);
        CHECK(ledger->retainedAttempts() == retainedBefore);
    }

    // RR-F420: lossEvents reports the known missing-record count and exactLossCount states whether
    // every source could be counted individually. A feedback record moved into a queryable
    // tombstone is not missing yet; it counts once only when the tombstone is evicted or expires.
    // Losses are observation-only: they never replace the real submit/present result or turn into
    // a device/session fault.
    SECTION("F420 complete coverage reports an exact zero-loss count") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "binding"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());

        auto frame = matchingFrame();
        frame.presentationTick = 0;
        frame.membership = {id};
        REQUIRE(ledger->publish(frame).has_value());
        auto latest = ledger->takeLatest();
        REQUIRE(latest);
        REQUIRE(*latest);

        // Complete coverage starts from the actual submit/present bridge, then the matching receipt
        // is observed. No loss source ran, so the zero count is exact.
        ThrowingRenderer renderer(ThrowingRenderer::Mode::none);
        auto receipt = cuexis::playback::detail::presentOwnedFrame(
            **latest, (*latest)->context, 1, 7, renderer, [] { return 5; }, std::nullopt);
        REQUIRE(receipt);
        CHECK(receipt->status == PresentStatus::succeeded);
        CHECK(renderer.submitCalls == 1);
        CHECK(renderer.presentCalls == 1);
        REQUIRE(ledger->observe(*receipt).has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 0);
        CHECK(coverage.incomplete.empty());
        CHECK_FALSE(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        CHECK(coverage.exactLossCount);
        CHECK(ledger->fault().reason == FaultSlot::Reason::none);
        auto observed = ledger->query(id);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::confirmedPresent);
    }

    SECTION("F420 one identified attempt loss keeps the count exact") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 1, 4);
        REQUIRE(ledger);
        auto first = matchingFrame();
        first.presentationTick = 0;
        REQUIRE(ledger->publish(first).has_value());
        auto taken = ledger->takeLatest();
        REQUIRE(taken);
        REQUIRE(*taken);

        // The isolated fixture only evicts this already-taken attempt: no feedback, tombstone,
        // receipt or history record is touched in the same step.
        auto second = matchingFrame();
        second.frameId = 2;
        second.presentationTick = 1;
        REQUIRE(ledger->publish(second).has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        REQUIRE(coverage.incomplete.size() == 1);
        CHECK(coverage.incomplete[0].first == 1);
        CHECK(coverage.incomplete[0].last == 1);
        CHECK(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        CHECK(coverage.exactLossCount);

        // The missing observation record does not change the actual submit/present result.
        ThrowingRenderer renderer(ThrowingRenderer::Mode::none);
        auto receipt = cuexis::playback::detail::presentOwnedFrame(
            **taken, (*taken)->context, 1, 7, renderer, [] { return 6; }, std::nullopt);
        REQUIRE(receipt);
        CHECK(receipt->status == PresentStatus::succeeded);
        CHECK(renderer.submitCalls == 1);
        CHECK(renderer.presentCalls == 1);
        CHECK(ledger->fault().reason == FaultSlot::Reason::none);
    }

    SECTION("F420 an unknown-cardinality source reports only a known lower bound") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "unknown"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        REQUIRE(ledger->coverage().lossEvents == 0);

        // Unknown-cardinality coverageLost contributes only one known lower bound and an unknown
        // marker, keeping exactLossCount false. With no frame identity it must not fabricate a
        // coverage interval or any of the four source flags.
        ledger->coverageLost();

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        CHECK_FALSE(coverage.exactLossCount);
        CHECK(coverage.incomplete.empty());
        CHECK_FALSE(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        auto observed = ledger->query(id);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);

        ThrowingRenderer renderer(ThrowingRenderer::Mode::none);
        auto frame = matchingFrame();
        auto receipt = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, renderer, [] { return 7; }, std::nullopt);
        REQUIRE(receipt);
        CHECK(receipt->status == PresentStatus::succeeded);
        CHECK(renderer.presentCalls == 1);
        CHECK(ledger->fault().reason == FaultSlot::Reason::none);
    }

    SECTION("F420 a saturated loss count does not wrap and is not exact") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 1, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.tombstones = 1;
        REQUIRE(ledger->configure(limits).has_value());
        // Test seam: only the saturated counter boundary is seeded; no interval, flag or evidence
        // status is fabricated.
        ledger->seedKnownLossesForTest(UINT64_MAX - 1);

        auto first = matchingFrame();
        REQUIRE(ledger->publish(first).has_value());
        REQUIRE(ledger->takeLatest());
        auto second = matchingFrame();
        second.frameId = 2;
        REQUIRE(ledger->publish(second).has_value());
        // First known loss (the evicted attempt) reaches saturation; this step only constrains the
        // count.
        CHECK(ledger->coverage().lossEvents == UINT64_MAX);

        // A second, genuinely missing record comes from overwriting the one-entry tombstone ring.
        REQUIRE(ledger->feedback(FeedbackId{1, 1, 0, 0, "target", "one"}, 0, 10).has_value());
        REQUIRE(ledger->feedback(FeedbackId{1, 2, 0, 0, "target", "two"}, 1, 20).has_value());
        REQUIRE(ledger->feedback(FeedbackId{1, 3, 0, 0, "target", "three"}, 2, 30).has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == UINT64_MAX);
        CHECK_FALSE(coverage.exactLossCount);
        CHECK(coverage.attemptsEvicted);
        CHECK(coverage.feedbackEvicted);
        REQUIRE_FALSE(coverage.incomplete.empty());
        CHECK(coverage.incomplete.front().first <= 1);
        CHECK(coverage.incomplete.front().last >= 1);

        ThrowingRenderer renderer(ThrowingRenderer::Mode::none);
        auto frame = matchingFrame();
        auto receipt = cuexis::playback::detail::presentOwnedFrame(
            frame, frame.context, 1, 7, renderer, [] { return 8; }, std::nullopt);
        REQUIRE(receipt);
        CHECK(receipt->status == PresentStatus::succeeded);
        CHECK(renderer.presentCalls == 1);
        CHECK(ledger->fault().reason == FaultSlot::Reason::none);
    }

    // Unknown-cardinality and unknown-evidence sources keep the conservative exact=false reading:
    // receipt/history ranges are not individually countable and unresolved evidence is incomplete.
    SECTION("F420 a merged receipt loss reports a known lower bound and is not exact") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "receipt-lost"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        auto frame = matchingFrame();
        frame.presentationTick = 0;
        frame.membership = {id};
        REQUIRE(ledger->publish(frame).has_value());
        REQUIRE(ledger->takeLatest());
        const auto unknownBefore = ledger->unknownCount();

        // Receipt ranges are merged before they reach the ledger, so only one known lower bound and
        // an unknown marker can be reported; the count is not exact.
        ledger->receiptLost(1, 1, 1, 1, 1, 1);

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        CHECK(ledger->unknownCount() == unknownBefore + 1);
        CHECK_FALSE(coverage.exactLossCount);
        CHECK(coverage.receiptLoss);
        CHECK_FALSE(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.historyMisses);
        auto observed = ledger->query(id);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);
    }

    SECTION("F420 unavailable history adds only the unknown marker") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        const auto before = ledger->coverage();
        const auto unknownBefore = ledger->unknownCount();

        // History that was never retained cannot be enumerated, so it adds no known lower bound
        // because it could overlap records already counted.
        ledger->historyMiss();

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == before.lossEvents);
        CHECK(ledger->unknownCount() == unknownBefore + 1);
        CHECK(ledger->historyUnavailable());
        CHECK_FALSE(coverage.exactLossCount);
        CHECK(coverage.historyMisses);
        CHECK_FALSE(coverage.receiptLoss);
    }

    SECTION("F420 an observed Unknown receipt keeps the report conservative") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "unknown-receipt"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        auto frame = matchingFrame();
        frame.presentationTick = 0;
        frame.membership = {id};
        REQUIRE(ledger->publish(frame).has_value());
        auto taken = ledger->takeLatest();
        REQUIRE(taken);
        REQUIRE(*taken);
        const auto unknownBefore = ledger->unknownCount();

        // The record still exists but its present evidence is unknown; an incomplete observation
        // must not read as exact evidence.
        PresentReceipt unknown{};
        unknown.context = (*taken)->context;
        unknown.frameId = (*taken)->frameId;
        unknown.projectionScope = (*taken)->projectionScope;
        unknown.status = PresentStatus::unknown;
        REQUIRE(ledger->observe(unknown).has_value());

        CHECK(ledger->unknownCount() == unknownBefore + 1);
        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 0);
        CHECK_FALSE(coverage.exactLossCount);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        auto observed = ledger->query(id);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);
    }

    SECTION("F420 evicting a submitted attempt with unknown receipt stays conservative") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 1, 4);
        REQUIRE(ledger);
        FeedbackId id{1, 1, 0, 0, "target", "pending"};
        REQUIRE(ledger->feedback(id, 0, 10).has_value());
        auto first = matchingFrame();
        first.presentationTick = 0;
        first.membership = {id};
        REQUIRE(ledger->publish(first).has_value());
        auto taken = ledger->takeLatest();
        REQUIRE(taken);
        REQUIRE(*taken);
        const auto unknownBefore = ledger->unknownCount();

        // Capacity evicts the submitted attempt before its receipt was observed. The attempt loss
        // is one known record, but its membership feedback is left UnknownEvidence, so the report
        // must stay inexact even though the loss itself was counted.
        auto second = matchingFrame();
        second.frameId = 2;
        second.presentationTick = 1;
        REQUIRE(ledger->publish(second).has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        CHECK(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        CHECK_FALSE(coverage.exactLossCount);
        CHECK(ledger->unknownCount() == unknownBefore + 1);
        auto observed = ledger->query(id);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);
    }

    SECTION("F420 a tombstone stays queryable before its one missing-record count") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 1, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.tombstones = 1;
        REQUIRE(ledger->configure(limits).has_value());

        const FeedbackId first{1, 1, 0, 0, "target", "tombstone-one"};
        const FeedbackId second{1, 2, 0, 0, "target", "tombstone-two"};
        const FeedbackId third{1, 3, 0, 0, "target", "tombstone-three"};
        REQUIRE(ledger->feedback(first, 0, 10).has_value());
        REQUIRE(ledger->feedback(second, 1, 20).has_value());

        // The first record moved into the still-queryable tombstone. It is not missing yet.
        auto live = ledger->coverage();
        CHECK(live.lossEvents == 0);
        CHECK(live.feedbackEvicted);
        CHECK(live.exactLossCount);
        CHECK(live.incomplete.empty());
        auto observed = ledger->query(first);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);

        // A third record overwrites the one-entry tombstone ring. The first record is now really
        // missing and contributes exactly one count, not two for the earlier move.
        REQUIRE(ledger->feedback(third, 2, 30).has_value());
        auto evicted = ledger->coverage();
        CHECK(evicted.lossEvents == 1);
        CHECK(evicted.feedbackEvicted);
        CHECK_FALSE(evicted.attemptsEvicted);
        CHECK_FALSE(evicted.receiptLoss);
        CHECK_FALSE(evicted.historyMisses);
        CHECK(evicted.exactLossCount);
        CHECK(evicted.incomplete.empty());
        CHECK_FALSE(ledger->query(first).has_value());
        auto retained = ledger->query(second);
        REQUIRE(retained);
        CHECK(retained->status == FeedbackStatus::unknownEvidence);

        // Expiring the remaining active and tombstoned records counts each missing record once.
        // Repeating maintenance must not count or wrap anything again.
        ledger->maintain(limits.retentionUs);
        auto expired = ledger->coverage();
        CHECK(expired.lossEvents == 3);
        CHECK(expired.exactLossCount);
        CHECK_FALSE(ledger->query(second).has_value());
        CHECK_FALSE(ledger->query(third).has_value());
        ledger->maintain(limits.retentionUs);
        CHECK(ledger->coverage().lossEvents == 3);
    }

    SECTION("F420 a frame-identified coverage loss records only its actual range") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 4);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.members = 1;
        REQUIRE(ledger->configure(limits).has_value());

        const FeedbackId first{1, 1, 0, 0, "target", "range-one"};
        const FeedbackId second{1, 2, 0, 0, "target", "range-two"};
        REQUIRE(ledger->feedback(first, 0, 10).has_value());
        REQUIRE(ledger->feedback(second, 0, 10).has_value());

        auto frame = matchingFrame();
        frame.presentationTick = 0;
        frame.membership = {first, second};
        REQUIRE(ledger->publish(frame).has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        CHECK_FALSE(coverage.exactLossCount);
        REQUIRE(coverage.incomplete.size() == 1);
        CHECK(coverage.incomplete[0].first == frame.frameId);
        CHECK(coverage.incomplete[0].last == frame.frameId);
        CHECK_FALSE(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        CHECK(ledger->retainedAttempts() == 0);
        auto observed = ledger->query(first);
        REQUIRE(observed);
        CHECK(observed->status == FeedbackStatus::unknownEvidence);
    }

    SECTION("F420 a failed record attempt retains its known frame range") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 2);
        REQUIRE(ledger);
        auto frame = matchingFrame();
        frame.presentationTick = 0;
        cuexis::playback::detail::armFrameObservationAllocationFault(
            FaultSlot::Stage::recordAttempt);
        auto recorded = ledger->recordAttempt(frame);
        REQUIRE(recorded.has_value());

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 1);
        CHECK_FALSE(coverage.exactLossCount);
        REQUIRE(coverage.incomplete.size() == 1);
        CHECK(coverage.incomplete[0].first == frame.frameId);
        CHECK(coverage.incomplete[0].last == frame.frameId);
        CHECK_FALSE(coverage.attemptsEvicted);
        CHECK_FALSE(coverage.feedbackEvicted);
        CHECK_FALSE(coverage.receiptLoss);
        CHECK_FALSE(coverage.historyMisses);
        CHECK(ledger->fault().reason == FaultSlot::Reason::none);
    }

    SECTION("F420 circular frame expiry merges wrapped losses into one ordered interval") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 3, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;

        // Capacity 3 holds slots [4, 5, 3]. Eviction records 1 and 2, then maintenance expires the
        // wrapped slots in the order 4, 5, 3. The trailing 3 must extend left and bridge both [1,2]
        // and [4,5], rather than being swallowed or leaving a hole between the two intervals.
        for (std::uint64_t frameId = 1; frameId <= 5; ++frameId)
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        const auto evicted = ledger->coverage();
        CHECK(evicted.lossEvents == 2);
        checkIncomplete(*ledger, std::array<Interval, 1>{Interval{1, 2}});

        {
            const f135_probe::CountScope scope;
            ledger->maintain(limits.retentionUs);
        }
        if (f135_probe::hasReliableAllocationObserver())
            CHECK(f135_probe::attemptCount() == 0);

        const auto expired = ledger->coverage();
        CHECK(expired.lossEvents == 5);
        CHECK(expired.exactLossCount);
        CHECK(expired.attemptsEvicted);
        CHECK(ledger->retainedAttempts() == 0);
        checkIncomplete(*ledger, std::array<Interval, 1>{Interval{1, 5}});

        ledger->maintain(limits.retentionUs);
        CHECK(ledger->coverage().lossEvents == 5);
        checkIncomplete(*ledger, std::array<Interval, 1>{Interval{1, 5}});
    }

    SECTION("F420 out-of-order non-adjacent losses stay sorted and separate") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 3, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;

        // After the ring wraps, maintenance visits slots in the order 7, 3, 5. None of those frame
        // identities touches [1,1] or another wrapped identity, so every identity stays separate.
        for (const auto frameId : std::array<std::uint64_t, 4>{1, 3, 5, 7})
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        ledger->maintain(limits.retentionUs);

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 4);
        CHECK(coverage.exactLossCount);
        CHECK(coverage.attemptsEvicted);
        checkIncomplete(*ledger, std::array<Interval, 4>{Interval{1, 1}, Interval{3, 3},
                                                         Interval{5, 5}, Interval{7, 7}});
    }

    SECTION("F420 an out-of-order bridged loss merges both adjacent intervals") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 3, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;

        // The wrapped ring expires 22, 20, 21 in that order. Frame 21 bridges the non-adjacent
        // intervals [20,20] and [22,22]; the already-recorded [10,10] must remain separate.
        for (const auto frameId : std::array<std::uint64_t, 4>{10, 20, 21, 22})
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        ledger->maintain(limits.retentionUs);

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 4);
        CHECK(coverage.exactLossCount);
        checkIncomplete(*ledger, std::array<Interval, 2>{Interval{10, 10}, Interval{20, 22}});
    }

    SECTION("F420 UINT64_MAX losses merge out of order without overflow") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 3, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;

        // The wrapped ring expires UINT64_MAX, UINT64_MAX-2, UINT64_MAX-1. Ordered insertion must
        // bridge around UINT64_MAX without evaluating UINT64_MAX + 1 as an unchecked increment.
        const std::array<std::uint64_t, 4> ids{1, UINT64_MAX - 2, UINT64_MAX - 1, UINT64_MAX};
        for (const auto frameId : ids)
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        ledger->maintain(limits.retentionUs);

        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 4);
        CHECK(coverage.exactLossCount);
        checkIncomplete(
            *ledger, std::array<Interval, 2>{Interval{1, 1}, Interval{UINT64_MAX - 2, UINT64_MAX}});
    }

    SECTION("F420 bounded coverage capacity retains conservative collapse and counts") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.coverageIntervals = 2;
        REQUIRE(ledger->configure(limits).has_value());

        // Two evictions fill both coverage slots with [1,1] and [3,3]. Expiring the wrapped slots
        // must reuse the bounded storage by collapsing [1,5] and then accepting a separate [7,7].
        for (const auto frameId : std::array<std::uint64_t, 4>{1, 3, 5, 7})
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        const auto full = ledger->coverage();
        CHECK(full.lossEvents == 2);
        checkIncomplete(*ledger, std::array<Interval, 2>{Interval{1, 1}, Interval{3, 3}});

        {
            const f135_probe::CountScope scope;
            ledger->maintain(limits.retentionUs);
        }
        if (f135_probe::hasReliableAllocationObserver())
            CHECK(f135_probe::attemptCount() == 0);
        const auto collapsed = ledger->coverage();
        CHECK(collapsed.lossEvents == 4);
        CHECK(collapsed.exactLossCount);
        checkIncomplete(*ledger, std::array<Interval, 2>{Interval{1, 5}, Interval{7, 7}});

        // The freed slot accepts [7,7]; a later non-adjacent identity collapses again with the
        // same conservative span and increments the missing-record count once.
        for (const auto frameId : std::array<std::uint64_t, 3>{9, 11, 13})
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        const auto collapsedAgain = ledger->coverage();
        CHECK(collapsedAgain.lossEvents == 5);
        CHECK(collapsedAgain.exactLossCount);
        CHECK(ledger->retainedAttempts() == 2);
        checkIncomplete(*ledger, std::array<Interval, 1>{Interval{1, 9}});
    }

    SECTION("F420 one coverage interval keeps the conservative collapse boundary") {
        auto ledger = FrameObservationLedger::create(rpa_b4_fixture::context(), 1, 2, 1);
        REQUIRE(ledger);
        FrameObservationLedger::Limits limits;
        limits.coverageIntervals = 1;
        REQUIRE(ledger->configure(limits).has_value());

        for (const auto frameId : std::array<std::uint64_t, 4>{1, 3, 5, 7})
            REQUIRE(ledger->publish(frameWithId(frameId)).has_value());
        const auto coverage = ledger->coverage();
        CHECK(coverage.lossEvents == 2);
        CHECK(coverage.exactLossCount);
        checkIncomplete(*ledger, std::array<Interval, 1>{Interval{1, 3}});
    }
}
