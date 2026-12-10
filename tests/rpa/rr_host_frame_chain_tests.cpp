// T-06 host frame chain: the owning frame payload variant, the laid-out request target, the
// bindings that submit it, and the non-fault deadline/target drops. The renderer is a neutral
// wrapper around the existing test presentation renderer; no window, GL context, or audio device
// is created.

#include "execution_fixture.hpp"

#include "../../app/player/src/execution_host.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <semaphore>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

using namespace cuexis;
using namespace cuexis::playback;
using namespace cuexis::playback::detail;

namespace {

class LayoutProbeRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    [[nodiscard]] auto capabilities() const noexcept -> const PresentationCapabilities& override {
        return inner_.capabilities();
    }
    [[nodiscard]] auto identity() const noexcept
        -> presentation_renderer::RendererIdentity override {
        return inner_.identity();
    }
    [[nodiscard]] auto prepare(PreparedPlayback& prepared, const PresentationRequest& request = {})
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        return inner_.prepare(prepared, request);
    }
    [[nodiscard]] auto prepareOwned(const PresentationCandidateInput& input)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        return inner_.prepareOwned(input);
    }
    [[nodiscard]] auto accepts(const presentation_renderer::PreparedPresentation& candidate) const
        -> core::Result<void> override {
        return inner_.accepts(candidate);
    }
    void activate(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.activate(std::move(candidate));
    }
    void discard(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.discard(std::move(candidate));
    }
    [[nodiscard]] auto hasActivePresentation() const noexcept -> bool override {
        return inner_.hasActivePresentation();
    }
    [[nodiscard]] auto submit(const FrameSnapshot& snapshot,
                              const render::RenderScene* debugScene = nullptr)
        -> core::Result<presentation_renderer::DrawSummary> override {
        ++plainSubmits;
        return inner_.submit(snapshot, debugScene);
    }
    [[nodiscard]] auto present() -> core::Result<void> override {
        ++presents;
        return inner_.present();
    }
    [[nodiscard]] auto resize(std::uint32_t width, std::uint32_t height)
        -> core::Result<void> override {
        return inner_.resize(width, height);
    }
    [[nodiscard]] auto rebuild() -> core::Result<void> override {
        return inner_.rebuild();
    }
    [[nodiscard]] auto close() -> core::Result<void> override {
        return inner_.close();
    }
    [[nodiscard]] auto submitLaidOut(const experimental::LaidOutFrame& frame,
                                     const experimental::FrameTarget& currentTarget,
                                     const render::RenderScene* debugScene = nullptr)
        -> core::Result<presentation_renderer::DrawSummary> {
        ++layoutSubmits;
        lastTarget = currentTarget;
        lastSubviewWidth = frame.layout().content.width;
        return inner_.submit(frame.snapshot(), debugScene);
    }
    [[nodiscard]] auto binding() -> FrameLayoutRendererBinding {
        return FrameLayoutRendererBinding{this, this, &prepareOwnedThunk, &submitThunk};
    }
    std::uint64_t plainSubmits{}, layoutSubmits{}, presents{};
    experimental::FrameTarget lastTarget{};
    std::uint32_t lastSubviewWidth{};

  private:
    static auto prepareOwnedThunk(void* object, const PresentationCandidateInput& input,
                                  std::span<const experimental::FrameFraming> framings)
        -> core::Result<presentation_renderer::PreparedPresentation> {
        // The legacy fixture carries no author framing table; the empty table is the contract's
        // legacy path and the renderer prepare stays the same one the plain path uses.
        REQUIRE(framings.empty());
        return static_cast<LayoutProbeRenderer*>(object)->prepareOwned(input);
    }
    static auto submitThunk(void* object, const experimental::LaidOutFrame& frame,
                            const experimental::FrameTarget& currentTarget,
                            const render::RenderScene* debugScene)
        -> core::Result<presentation_renderer::DrawSummary> {
        return static_cast<LayoutProbeRenderer*>(object)->submitLaidOut(frame, currentTarget,
                                                                        debugScene);
    }
    void detachCandidate(std::uint64_t, std::uint64_t,
                         const PresentationCandidateToken&) noexcept override {}
    presentation_renderer::TestPresentationRenderer inner_;
};

auto options(std::function<std::int64_t()> clock, std::chrono::milliseconds replyDeadline)
    -> player::ExecutionHostOptions {
    player::ExecutionHostOptions result;
    result.session = {64, 16, 128, 32, 32, 64, true, std::move(clock)};
    result.audio.testOnly = true;
    result.hostCapacity = 16;
    result.captureCapacity = 64;
    result.captureReserve = 16;
    result.replyDeadline = replyDeadline;
    result.viewport = {640, 480};
    return result;
}

[[nodiscard]] auto hasReason(const core::Error& error, std::string_view reason) -> bool {
    for (const auto& context : error.context())
        if (context.key == "reason" && context.value == reason)
            return true;
    return false;
}

} // namespace

TEST_CASE("T-06 host samples and presents one laid-out owning frame", "[rpa][t06][frame-chain]") {
    LayoutProbeRenderer renderer;
    std::int64_t clock = 1000;
    auto settings = options([&] { return clock; }, std::chrono::seconds{5});
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    auto sampled = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(sampled);
    REQUIRE(sampled->payload);
    REQUIRE(sampled->laidOutView());
    REQUIRE(sampled->layoutView());
    // The frame, its layout, its source and its token come from the same owning extraction.
    CHECK(sampled->snapshotView().viewportWidth == 640);
    CHECK(sampled->snapshotView().viewportHeight == 480);
    CHECK(sampled->layoutView()->target.extent.width == 640);
    CHECK(sampled->layoutView()->target.extent.height == 480);
    CHECK(sampled->layoutView()->content.width == 640);
    CHECK(sampled->layoutView()->content.height == 480);
    CHECK_FALSE(sampled->laidOutView()->framing().has_value());
    CHECK(sampled->source.has_value());

    auto receipt = host.present(*sampled);
    REQUIRE(receipt);
    CHECK(receipt->status == PresentStatus::succeeded);
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.plainSubmits == 0);
    CHECK(renderer.presents == 1);
    CHECK(renderer.lastTarget.extent.width == 640);
    CHECK(renderer.lastTarget.extent.height == 480);

    REQUIRE(host.close());
}

TEST_CASE("T-06 host drops a deadline-expired attempt before any device call",
          "[rpa][t06][frame-chain]") {
    LayoutProbeRenderer renderer;
    std::int64_t clock = 1000;
    auto settings = options([&] { return clock; }, std::chrono::milliseconds{1000});
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    // Inside the deadline the same injected clock still submits and presents once.
    auto inside = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(inside);
    clock = 1'000'999;
    auto accepted = host.present(*inside);
    REQUIRE(accepted);
    CHECK(accepted->status == PresentStatus::succeeded);
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.presents == 1);

    // At the exact deadline the attempt ends as a non-fault stale drop: zero submit, zero
    // present, no renderer failure, and the previous retained presentation stays valid.
    clock = 2'000'000;
    auto expired = host.sample(1, {0, 0, host.context().clockSegment}, true);
    REQUIRE(expired);
    CHECK(expired->payload == inside->payload);
    REQUIRE(inside->dispatch);
    REQUIRE(expired->dispatch);
    CHECK(expired->dispatch->deadlineMonotonicUs == 3'000'000);
    CHECK(expired->dispatch->deadlineMonotonicUs != inside->dispatch->deadlineMonotonicUs);
    clock = 3'000'000;
    auto dropped = host.present(*expired);
    REQUIRE(dropped);
    CHECK(dropped->status == PresentStatus::dropped);
    REQUIRE(dropped->cause);
    CHECK(dropped->cause->code() == "host.rpa.context_stale");
    CHECK(hasReason(*dropped->cause, "frame_deadline"));
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.plainSubmits == 0);
    CHECK(renderer.presents == 1);
    CHECK(host.state() == HostState::running);
    CHECK(host.deliveryStatus() == DeliveryStatus::expiredRequest);

    auto recovery = host.sample(2, {0, 0, host.context().clockSegment}, true);
    REQUIRE(recovery);
    CHECK(recovery->payload == inside->payload);
    REQUIRE(recovery->dispatch);
    CHECK(recovery->dispatch->deadlineMonotonicUs == 4'000'000);
    clock = 3'999'999;
    auto recovered = host.present(*recovery);
    REQUIRE(recovered);
    CHECK(recovered->status == PresentStatus::succeeded);
    CHECK(renderer.layoutSubmits == 2);
    CHECK(renderer.presents == 2);
    REQUIRE(host.close());
}

TEST_CASE("T-06 host drops a changed target and keeps the old retained frame",
          "[rpa][t06][frame-chain]") {
    LayoutProbeRenderer renderer;
    std::int64_t clock = 5000;
    auto settings = options([&] { return clock; }, std::chrono::seconds{5});
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    auto first = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(first);
    REQUIRE(host.present(*first));

    auto changed = host.sample(1, {0.001, 0.001, host.context().clockSegment}, false);
    REQUIRE(changed);
    REQUIRE(host.setFrameTarget(experimental::FrameTarget{
        {1600, 1000}, {200, 50, 1280, 721}, experimental::FrameRotation::Deg0}));
    auto dropped = host.present(*changed);
    REQUIRE(dropped);
    CHECK(dropped->status == PresentStatus::dropped);
    REQUIRE(dropped->cause);
    CHECK(dropped->cause->code() == "host.rpa.context_stale");
    CHECK(hasReason(*dropped->cause, "frame_target_changed"));
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.presents == 1);
    CHECK(host.state() == HostState::running);
    // A caller that drops the stale attempt releases its backing before the next request.
    changed->payload.reset();

    // The old retained owning frame survives the drop; a frozen request relayouts it to the new
    // target from its own sampled projection and still reports the original source.
    auto retainedResult = host.trySample(2, {}, true);
    REQUIRE(retainedResult);
    INFO("delivery status " << static_cast<unsigned>(host.deliveryStatus()));
    auto retained = std::move(*retainedResult);
    REQUIRE(retained);
    REQUIRE(retained->laidOutView());
    REQUIRE(retained->source);
    CHECK(retained->source->resultVersion == first->source->resultVersion);
    CHECK(retained->layoutView()->target.extent.width == 1600);
    CHECK(retained->layoutView()->target.extent.height == 1000);
    CHECK(host.present(*retained));
    CHECK(renderer.layoutSubmits == 2);
    retained->payload.reset();
    first->payload.reset();

    // The next ordinary request uses the new target and presents normally.
    auto fresh = host.sample(3, {0.003, 0.001, host.context().clockSegment}, false);
    if (!fresh)
        UNSCOPED_INFO("fresh error: " << fresh.error().code());
    REQUIRE(fresh);
    CHECK(fresh->layoutView()->target.extent.width == 1600);
    CHECK(fresh->layoutView()->target.extent.height == 1000);
    REQUIRE(host.present(*fresh));
    CHECK(renderer.layoutSubmits == 3);
    CHECK(renderer.lastTarget.host.x == 200);
    CHECK(renderer.lastTarget.host.width == 1280);

    REQUIRE(host.close());
}

TEST_CASE("worker Player rechecks late physical resize and deadline after taking a frame",
          "[rpa][t06][frame-chain]") {
    enum class Change { Resize, Minimize, Deadline, ResizeAndDeadline };
    const auto change =
        GENERATE(Change::Resize, Change::Minimize, Change::Deadline, Change::ResizeAndDeadline);
    const bool minimized = change == Change::Minimize;
    const bool resized = change == Change::Resize || change == Change::ResizeAndDeadline;
    const bool expires = change == Change::Deadline || change == Change::ResizeAndDeadline;
    CAPTURE(minimized, resized, expires);
    constexpr experimental::FrameTarget original{
        {640, 480}, {0, 0, 640, 480}, experimental::FrameRotation::Deg0};
    constexpr experimental::FrameTarget larger{
        {800, 600}, {0, 0, 800, 600}, experimental::FrameRotation::Deg0};
    const experimental::FrameTarget changed =
        minimized ? experimental::FrameTarget{} : (resized ? larger : original);
    LayoutProbeRenderer renderer;
    std::int64_t clock = 1'000;
    std::size_t targetReads{};
    std::optional<std::int64_t> expireOnRead;
    auto physicalTarget = original;
    auto settings = options([&] { return clock; }, std::chrono::seconds{1});
    settings.frameLayout = renderer.binding();
    settings.showFps = true;
    player::ExecutionHostPorts ports;
    ports.readFrameTarget = [&]() -> core::Result<experimental::FrameTarget> {
        ++targetReads;
        if (expireOnRead) {
            CHECK(clock < *expireOnRead);
            clock = *expireOnRead;
            expireOnRead.reset();
        }
        return physicalTarget;
    };
    auto made = player::ExecutionHost::create(renderer, settings, std::move(ports));
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    const auto first = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(first);
    const auto accepted = host.present(*first);
    REQUIRE(accepted);
    REQUIRE(accepted->status == PresentStatus::succeeded);
    REQUIRE(targetReads == 2);

    auto attempt = host.sample(1, {0, 0, host.context().clockSegment}, true);
    REQUIRE(attempt);
    REQUIRE(attempt->dispatch);
    CHECK(attempt->payload == first->payload);
    CHECK(targetReads == 3);
    REQUIRE(attempt->retainedSerial != 0);
    const auto retainedSerial = attempt->retainedSerial;
    CHECK(sameFrameTarget(host.frameTarget(), original));
    physicalTarget = changed;
    clock = attempt->dispatch->deadlineMonotonicUs - 1;
    if (expires) {
        // This callback is only entered after RendererConsumerGate::begin and the overlay.
        expireOnRead = attempt->dispatch->deadlineMonotonicUs;
    }
    const auto dropped = host.present(*attempt);
    REQUIRE(dropped);
    REQUIRE(dropped->status == PresentStatus::dropped);
    REQUIRE(dropped->cause);
    const std::string_view reason =
        minimized || resized ? "frame_target_changed" : "frame_deadline";
    CHECK(hasReason(*dropped->cause, reason));
    if (expires) {
        CHECK(dropped->callMonotonicUs == attempt->dispatch->deadlineMonotonicUs);
    }
    CHECK(hasReason(*dropped->cause, "frame_deadline") ==
          (host.deliveryStatus() == DeliveryStatus::expiredRequest));
    CHECK(targetReads == 4);
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.plainSubmits == 0);
    CHECK(renderer.presents == 1);
    CHECK(host.state() == HostState::running);
    CHECK(sameFrameTarget(host.frameTarget(), original));

    // The owner applies the new drawable before requesting again. Even an empty drawable is
    // applied, so the worker completes that request without dispatching a frame.
    if (minimized) {
        auto empty = host.trySample(2, {}, false);
        REQUIRE(empty);
        CHECK_FALSE(*empty);
        CHECK(host.deliveryStatus() == DeliveryStatus::skippedEmptyLayout);
        CHECK(renderer.layoutSubmits == 1);
        CHECK(renderer.presents == 1);
        physicalTarget = original;
    }
    const auto recovered = host.sample(3, {0, 0, host.context().clockSegment}, true);
    REQUIRE(recovered);
    REQUIRE(recovered->layoutView());
    CHECK(recovered->retainedSerial == retainedSerial);
    CHECK(recovered->retainedFrameId == first->frameId);
    CHECK(sameFrameTarget(recovered->layoutView()->target, physicalTarget));
    const auto presented = host.present(*recovered);
    REQUIRE(presented);
    CHECK(presented->status == PresentStatus::succeeded);
    CHECK(renderer.layoutSubmits == 2);
    CHECK(renderer.presents == 2);
    CHECK(sameFrameTarget(renderer.lastTarget, physicalTarget));
    REQUIRE(host.close());
}

TEST_CASE("worker Player retires empty priming and restores pause with a retained frame",
          "[rpa][t06][frame-chain]") {
    constexpr experimental::FrameTarget initial{
        {640, 480}, {0, 0, 640, 480}, experimental::FrameRotation::Deg0};
    constexpr experimental::FrameTarget larger{
        {800, 600}, {0, 0, 800, 600}, experimental::FrameRotation::Deg0};
    constexpr experimental::FrameTarget moved{
        {800, 600}, {40, 0, 760, 600}, experimental::FrameRotation::Deg0};
    constexpr experimental::FrameTarget restored{
        {960, 720}, {0, 0, 960, 720}, experimental::FrameRotation::Deg0};
    LayoutProbeRenderer renderer;
    const auto monotonicUs = [] {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    auto settings = options(monotonicUs, std::chrono::seconds{1});
    constexpr ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1000000}};
    settings.realtime = SessionRealtimeStart{{1000000, 10, 128, "", true}, mapping, {}, "r5.prime"};
    settings.frameLayout = renderer.binding();
    experimental::FrameTarget physical = initial;
    std::atomic<bool> gateNextUpdate{false};
    std::atomic<bool> workerWaiting{false};
    std::binary_semaphore releaseUpdate{0};
    bool appliedWhileWaiting = false;
    std::size_t reads = 0;
    settings.session.beforeDispatch = [&](std::uint64_t, const SessionCommand& command) {
        if (std::holds_alternative<SessionUpdatePresentation>(command) &&
            gateNextUpdate.exchange(false)) {
            workerWaiting = true;
            if (!releaseUpdate.try_acquire_for(std::chrono::seconds{2})) {
                throw std::runtime_error("Owner did not pump while awaiting the update");
            }
        }
    };
    player::ExecutionHostPorts ports;
    ports.pumpMain = [&]() -> core::Result<void> {
        if (workerWaiting.exchange(false)) {
            physical = larger;
            appliedWhileWaiting = true;
            releaseUpdate.release();
        }
        return {};
    };
    ports.readFrameTarget = [&]() -> core::Result<experimental::FrameTarget> {
        ++reads;
        CHECK(appliedWhileWaiting);
        if (reads == 2) {
            // The first frame already carries the new extent. Moving the host rectangle after
            // delivery still drops that frame.
            physical = moved;
        } else if (reads == 3) {
            physical = {};
        }
        return physical;
    };
    auto made = player::ExecutionHost::create(renderer, settings, std::move(ports));
    REQUIRE(made);
    auto& provisional = **made;
    test_support::SessionTestContent gameplay;
    test_support::rpa(gameplay, mapping);
    REQUIRE(provisional.load(test_support::presentation(), gameplay.content()));
    gateNextUpdate = true;
    std::size_t waits = 0;
    const auto interrupted = provisional.establishInitialPresentation(
        0, {0, 0, provisional.context().clockSegment}, [&]() -> core::Result<bool> {
            CHECK(renderer.layoutSubmits == 0);
            CHECK(renderer.presents == 0);
            CHECK(provisional.state() == HostState::running);
            REQUIRE(++waits == 1);
            CHECK(sameFrameTarget(provisional.frameTarget(), larger));
            return true;
        });
    REQUIRE(interrupted);
    CHECK_FALSE(*interrupted);
    CHECK(waits == 1);
    CHECK(provisional.deliveryStatus() == DeliveryStatus::skippedEmptyLayout);
    CHECK(renderer.layoutSubmits == 0);
    CHECK(renderer.presents == 0);
    REQUIRE(provisional.close());
    CHECK(provisional.state() == HostState::closed);

    // The Player waits for a drawable with no active owner, then starts a new run.
    LayoutProbeRenderer replacementRenderer;
    settings.viewport = restored.extent;
    settings.frameLayout = replacementRenderer.binding();
    settings.session.beforeDispatch = {};
    player::ExecutionHostPorts replacementPorts;
    replacementPorts.readFrameTarget = [restored]() -> core::Result<experimental::FrameTarget> {
        return restored;
    };
    auto replacement =
        player::ExecutionHost::create(replacementRenderer, settings, std::move(replacementPorts));
    REQUIRE(replacement);
    auto& host = **replacement;
    REQUIRE(host.load(test_support::presentation(), gameplay.content()));
    std::size_t restoredWaits = 0;
    const auto primed = host.establishInitialPresentation(0, {0, 0, host.context().clockSegment},
                                                          [&]() -> core::Result<bool> {
                                                              ++restoredWaits;
                                                              return false;
                                                          });
    REQUIRE(primed);
    CHECK(*primed);
    CHECK(restoredWaits == 0);
    CHECK(replacementRenderer.layoutSubmits == 1);
    CHECK(replacementRenderer.presents == 1);
    CHECK(sameFrameTarget(replacementRenderer.lastTarget, restored));
    // Reload restores pause only after this frame exists. The paused redraw uses that retained
    // frame, including its original serial, while the replacement stays paused.
    const auto now = monotonicUs();
    const ClockObservation pauseAt{.monotonicDomain = "r5.prime",
                                   .segment = host.context().clockSegment,
                                   .publicationSequence = 1,
                                   .sampleMonotonicUs = now,
                                   .validUntilMonotonicUs = now + 1'000'000,
                                   .source = ClockFramePosition{0, 1000000},
                                   .presented = ClockFramePosition{0, 1000000},
                                   .playback = ClockPlaybackState::Playing,
                                   .quality = ClockQuality::Exact};
    const auto paused = host.pause(pauseAt);
    if (!paused) {
        INFO(paused.error().code() << " / " << paused.error().message());
        REQUIRE(paused);
    }
    CHECK(host.state() == HostState::paused);
    const auto frozen = host.sample(0, {}, true);
    REQUIRE(frozen);
    CHECK(frozen->retainedSerial == 1);
    REQUIRE(frozen->layoutView());
    CHECK(sameFrameTarget(frozen->layoutView()->target, restored));
    const auto presented = host.present(*frozen);
    REQUIRE(presented);
    CHECK(presented->status == PresentStatus::succeeded);
    REQUIRE(host.close());
}

TEST_CASE("T-06 host finishes an empty laid-out target as skipped empty layout",
          "[rpa][t06][frame-chain]") {
    LayoutProbeRenderer renderer;
    std::int64_t clock = 9000;
    auto settings = options([&] { return clock; }, std::chrono::seconds{5});
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    REQUIRE(host.setFrameTarget(
        experimental::FrameTarget{{0, 0}, {0, 0, 0, 0}, experimental::FrameRotation::Deg0}));
    auto empty = host.trySample(0, {}, false);
    REQUIRE(empty);
    CHECK_FALSE(*empty);
    CHECK(host.deliveryStatus() == DeliveryStatus::skippedEmptyLayout);
    CHECK(renderer.layoutSubmits == 0);
    CHECK(renderer.presents == 0);
    CHECK(host.state() == HostState::running);

    REQUIRE(host.close());
}

TEST_CASE("T-06 retained handles keep their mode in both directions",
          "[rpa][t06][frame-chain][retained]") {
    std::int64_t clock = 1000;
    auto settings = options([&] { return clock; }, std::chrono::seconds{5});
    LayoutProbeRenderer renderer;
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    auto layoutFrame = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(layoutFrame);
    REQUIRE(layoutFrame->laidOutView() != nullptr);
    REQUIRE(host.present(*layoutFrame));

    // A laid-out retained handle cannot answer a legacy (no target) frozen request. The refusal is
    // recorded as the terminal status before any frame id, attempt or reservation exists, so the
    // following poll reports the same state instead of a history miss.
    auto legacyRetained =
        host.trySample(1, {}, true, player::FrameSampleShape{.legacyRequest = true});
    REQUIRE(legacyRetained);
    CHECK_FALSE(*legacyRetained);
    CHECK(host.deliveryStatus() == DeliveryStatus::noRetainedFrame);
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.plainSubmits == 0);
    CHECK(renderer.presents == 1);
    auto repeated = host.trySample(2, {}, true, player::FrameSampleShape{.legacyRequest = true});
    REQUIRE(repeated);
    CHECK_FALSE(*repeated);
    CHECK(host.deliveryStatus() == DeliveryStatus::noRetainedFrame);

    // The matching mode still reuses the original layout attempt and keeps its retained identity.
    auto matching = host.trySample(3, {}, true);
    REQUIRE(matching);
    REQUIRE(*matching);
    CHECK((*matching)->retainedSerial != 0);
    CHECK((*matching)->retainedFrameId == layoutFrame->frameId);
    REQUIRE(host.present(**matching));
    CHECK(renderer.layoutSubmits == 2);
    CHECK(renderer.plainSubmits == 0);
    (*matching)->payload.reset();
    layoutFrame->payload.reset();

    // The other direction: a legacy handle cannot answer a laid-out frozen request.
    LayoutProbeRenderer legacyRenderer;
    auto legacySettings = options([&] { return clock; }, std::chrono::seconds{5});
    auto legacyHost = player::ExecutionHost::create(legacyRenderer, legacySettings, {});
    REQUIRE(legacyHost);
    auto& plain = **legacyHost;
    REQUIRE(plain.load(test_support::presentation()));
    auto legacyFrame = plain.sample(0, {0, 0, plain.context().clockSegment}, false);
    REQUIRE(legacyFrame);
    CHECK(legacyFrame->laidOutView() == nullptr);
    REQUIRE(plain.present(*legacyFrame));

    auto layoutRetained =
        plain.trySample(1, {}, true,
                        player::FrameSampleShape{
                            .target = experimental::FrameTarget{
                                {640, 480}, {0, 0, 640, 480}, experimental::FrameRotation::Deg0}});
    REQUIRE(layoutRetained);
    CHECK_FALSE(*layoutRetained);
    CHECK(plain.deliveryStatus() == DeliveryStatus::noRetainedFrame);
    CHECK(legacyRenderer.layoutSubmits == 0);
    CHECK(legacyRenderer.plainSubmits == 1);
    CHECK(legacyRenderer.presents == 1);

    auto legacyMatching = plain.trySample(2, {}, true);
    REQUIRE(legacyMatching);
    REQUIRE(*legacyMatching);
    CHECK((*legacyMatching)->retainedSerial != 0);
    REQUIRE(plain.present(**legacyMatching));
    CHECK(legacyRenderer.plainSubmits == 2);
    (*legacyMatching)->payload.reset();
    legacyFrame->payload.reset();

    REQUIRE(host.close());
    REQUIRE(plain.close());
}

TEST_CASE("T-06 retained layout keeps the framing selection that produced it",
          "[rpa][t06][frame-chain][retained]") {
    std::int64_t clock = 2000;
    auto settings = options([&] { return clock; }, std::chrono::seconds{5});
    LayoutProbeRenderer renderer;
    settings.frameLayout = renderer.binding();
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));

    auto first = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(first);
    REQUIRE(first->laidOutView() != nullptr);
    REQUIRE(host.present(*first));

    // The default selection produced the handle. A BestFit request must not relayout the handle
    // under another selection, which is what relayout from the retained request would do.
    auto bestFit = host.trySample(
        1, {}, true,
        player::FrameSampleShape{.framing = experimental::FramingRequest{
                                     .selection = experimental::FramingSelection::BestFit}});
    REQUIRE(bestFit);
    CHECK_FALSE(*bestFit);
    CHECK(host.deliveryStatus() == DeliveryStatus::noRetainedFrame);
    CHECK(renderer.layoutSubmits == 1);
    CHECK(renderer.presents == 1);

    // The same normalized selection still reuses the handle.
    auto sameSelection = host.trySample(
        2, {}, true,
        player::FrameSampleShape{.framing = experimental::FramingRequest{
                                     .selection = experimental::FramingSelection::Default}});
    REQUIRE(sameSelection);
    REQUIRE(*sameSelection);
    REQUIRE(host.present(**sameSelection));
    CHECK(renderer.layoutSubmits == 2);
    (*sameSelection)->payload.reset();
    first->payload.reset();
    REQUIRE(host.close());
}

TEST_CASE("t14_s2_try_sample_control_pending_with_real_pending_job_then_progress",
          "[rpa][host][try-sample][control-pending][s2]") {
    std::int64_t clock = 1000;
    auto settings = options([&] { return clock; }, std::chrono::milliseconds{100});
    LayoutProbeRenderer renderer;
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));
    auto frame = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(frame);
    REQUIRE(host.present(*frame));
    frame->payload.reset();

    REQUIRE(host.testPostPendingObservation());
    CHECK(host.testHasPendingSessionJob());
    const auto observed = host.trySample(1, {}, false);
    REQUIRE_FALSE(observed);
    CHECK(observed.error().code() == "host.rpa.control_pending");
    CHECK_FALSE(host.failedUnrecovered());
    CHECK_FALSE(host.testHasPendingSessionJob());

    const auto progressed = host.trySample(2, {}, false);
    REQUIRE(progressed);
    CHECK_FALSE(host.failedUnrecovered());
    static_cast<void>(host.close());
}

TEST_CASE("t14_s2_try_sample_control_pending_with_stuck_job_ends_with_explicit_terminal_error",
          "[rpa][host][try-sample][control-pending][s2]") {
    std::int64_t clock = 1000;
    std::atomic<bool> hold{false};
    std::atomic<bool> release{false};
    auto settings = options([&] { return clock; }, std::chrono::milliseconds{1500});
    settings.session.beforeDispatch = [&](std::uint64_t, const SessionCommand&) {
        if (hold.load())
            while (!release.load())
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
    };
    LayoutProbeRenderer renderer;
    auto made = player::ExecutionHost::create(renderer, settings, {});
    REQUIRE(made);
    auto& host = **made;
    REQUIRE(host.load(test_support::presentation()));
    auto frame = host.sample(0, {0, 0, host.context().clockSegment}, false);
    REQUIRE(frame);
    REQUIRE(host.present(*frame));
    frame->payload.reset();

    hold = true;
    REQUIRE(host.testPostPendingObservation());
    std::optional<core::Error> terminal;
    for (int attempt = 0; attempt != 12; ++attempt) {
        const auto sampled = host.trySample(attempt + 1, {}, false);
        if (sampled)
            continue;
        if (sampled.error().code() == "host.rpa.control_pending")
            continue;
        terminal = sampled.error();
        break;
    }
    REQUIRE(terminal.has_value());
    CHECK(terminal->code() == "host.rpa.control_pending_exhausted");
    CHECK(host.failedUnrecovered());
    release = true;
    hold = false;
    static_cast<void>(host.close());
}
