// RR-F419 / rr_frame_diagnostics: the presented-frame render duration is a measured, non-negative
// interval and it is assigned before the notePresented hook consumes it. The renderer is a neutral
// wrapper around the test presentation renderer whose submit and present take a controllable
// duration, so the positive sample is deterministic instead of depending on machine speed. No
// window, GL context, or audio device is created.

#include "player_control_fixture.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "../../app/execution_host/frame_target.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using cuexis::core::Error;
using cuexis::core::Result;
using cuexis::core::unexpected;
using cuexis::player::PlayerController;
using cuexis::player::PlayerControlPorts;
using cuexis::player::PlayerFrameLoop;
using cuexis::player::PlayerHooks;
using cuexis::player::PlayerInputAction;
using cuexis::player::PlayerLogger;
using cuexis::player::PlayerPresentedFrame;
using cuexis::presentation_renderer::IPresentationRenderer;
using cuexis::presentation_renderer::PreparedPresentation;
using cuexis::presentation_renderer::TestPresentationRenderer;

// A renderer whose submit and present each block for a fixed duration. Everything else delegates to
// the neutral test renderer, so the frame pipeline stays the product one.
class SlowRenderer final : public IPresentationRenderer {
  public:
    explicit SlowRenderer(std::chrono::microseconds duration) : duration_(duration) {}

    [[nodiscard]] auto capabilities() const noexcept
        -> const cuexis::playback::PresentationCapabilities& override {
        return inner_.capabilities();
    }
    [[nodiscard]] auto identity() const noexcept
        -> cuexis::presentation_renderer::RendererIdentity override {
        return inner_.identity();
    }
    [[nodiscard]] auto prepare(cuexis::playback::PreparedPlayback& prepared,
                               const cuexis::playback::PresentationRequest& request = {})
        -> Result<PreparedPresentation> override {
        ++prepares;
        return inner_.prepare(prepared, request);
    }
    [[nodiscard]] auto prepareOwned(const cuexis::playback::PresentationCandidateInput& input)
        -> Result<PreparedPresentation> override {
        return inner_.prepareOwned(input);
    }
    [[nodiscard]] auto accepts(const PreparedPresentation& candidate) const
        -> Result<void> override {
        return inner_.accepts(candidate);
    }
    void activate(PreparedPresentation&& candidate) noexcept override {
        inner_.activate(std::move(candidate));
    }
    void discard(PreparedPresentation&& candidate) noexcept override {
        inner_.discard(std::move(candidate));
    }
    [[nodiscard]] auto hasActivePresentation() const noexcept -> bool override {
        return inner_.hasActivePresentation();
    }
    [[nodiscard]] auto submit(const cuexis::playback::FrameSnapshot& snapshot,
                              const cuexis::render::RenderScene* debugScene = nullptr)
        -> Result<cuexis::presentation_renderer::DrawSummary> override {
        burn();
        ++submits;
        return inner_.submit(snapshot, debugScene);
    }
    [[nodiscard]] auto present() -> Result<void> override {
        burn();
        ++presents;
        return inner_.present();
    }
    [[nodiscard]] auto resize(std::uint32_t width, std::uint32_t height) -> Result<void> override {
        return inner_.resize(width, height);
    }
    [[nodiscard]] auto rebuild() -> Result<void> override {
        return inner_.rebuild();
    }
    [[nodiscard]] auto close() -> Result<void> override {
        return inner_.close();
    }

    std::size_t prepares{}, submits{}, presents{};

  private:
    void burn() const {
        if (duration_.count() > 0) {
            std::this_thread::sleep_for(duration_);
        }
    }
    void detachCandidate(std::uint64_t, std::uint64_t,
                         const cuexis::playback::PresentationCandidateToken&) noexcept override {}
    TestPresentationRenderer inner_;
    std::chrono::microseconds duration_;
};

// The smallest control harness the frame loop needs: one ChartClock source and no audio device.
struct DiagnosticFixture final {
    explicit DiagnosticFixture(std::chrono::microseconds duration) : renderer(duration) {
        auto created = PlayerLogger::create("cuexis_player_control_tests");
        REQUIRE(created.has_value());
        logger = std::move(*created);
        PlayerControlPorts ports;
        ports.makeSource = [] { return projectSource(chartClockProject); };
        ports.prepareClip =
            [](cuexis::playback::PreparedPlayback&,
               cuexis::audio::AudioClipStore&) -> Result<cuexis::audio::AudioClipHandle> {
            return unexpected(Error{"test.clip.unexpected", "The chart has no audio track"});
        };
        ports.openAudio = [](const std::optional<cuexis::audio::AudioClipHandle>&, double,
                             double) -> Result<std::unique_ptr<cuexis::player::PlayerAudioSeat>> {
            return std::unique_ptr<cuexis::player::PlayerAudioSeat>{};
        };
        controller.emplace(renderer, store, 1.0, std::int64_t{0}, std::move(ports), *logger);
    }

    SlowRenderer renderer;
    cuexis::audio::AudioClipStore store;
    std::unique_ptr<PlayerLogger> logger;
    std::optional<PlayerController> controller;
};

struct PresentedProbe final {
    std::vector<std::uint32_t> notedFrames;
    std::vector<double> notedMicroseconds;
    std::vector<double> validatedMicroseconds;
};

[[nodiscard]] auto runDiagnosticLoop(DiagnosticFixture& fixture, std::size_t frames)
    -> PresentedProbe {
    REQUIRE(fixture.controller.has_value());
    auto& controller = *fixture.controller;
    REQUIRE(controller
                .apply(cuexis::player::PlayerCommand{
                    .kind = cuexis::player_support::PlayerCommandKind::Load})
                .has_value());
    REQUIRE(controller
                .apply(cuexis::player::PlayerCommand{
                    .kind = cuexis::player_support::PlayerCommandKind::Play})
                .has_value());

    PresentedProbe probe;
    PlayerHooks hooks;
    hooks.notePresented = [&probe](const PlayerPresentedFrame& presented) -> Result<void> {
        probe.notedFrames.push_back(presented.renderedFrames);
        probe.notedMicroseconds.push_back(presented.renderMicroseconds);
        return {};
    };
    hooks.validatePresented = [&probe](const PlayerPresentedFrame& presented) -> Result<void> {
        probe.validatedMicroseconds.push_back(presented.renderMicroseconds);
        return {};
    };
    std::vector<std::vector<PlayerInputAction>> script(frames);
    ScriptedSurface surface{std::move(script)};
    PlayerFrameLoop loop{.controller = controller,
                         .renderer = fixture.renderer,
                         .surface = surface,
                         .smokeTest = false,
                         .audioSmokeTest = false,
                         .diagnostics = nullptr,
                         .hooks = std::move(hooks),
                         .logger = *fixture.logger};
    const auto ran = runPlayerFrameLoop(loop);
    INFO("frame loop: " << (ran ? std::string{"ok"} : std::string{ran.error().code()}));
    REQUIRE(ran.has_value());
    REQUIRE_FALSE(probe.notedMicroseconds.empty());
    return probe;
}

} // namespace

TEST_CASE("rr_frame_diagnostics", "[player][control][frame][diagnostics]") {
    SECTION("ordinary path reports a real non-negative measurement") {
        // The ordinary path only guarantees a real measurement: never a sentinel such as -1, and
        // never something larger than any plausible single frame. A zero reading is the microsecond
        // quantization of a measured interval, not a marker for "no measurement".
        DiagnosticFixture fixture{std::chrono::microseconds{0}};
        const auto probe = runDiagnosticLoop(fixture, 4);
        CHECK(probe.notedFrames.size() == probe.notedMicroseconds.size());
        for (std::size_t index = 0; index < probe.notedMicroseconds.size(); ++index) {
            const double microseconds = probe.notedMicroseconds[index];
            INFO("presented frame " << probe.notedFrames[index] << " duration_us " << microseconds);
            CHECK(std::isfinite(microseconds));
            CHECK(microseconds >= 0.0);
            CHECK(microseconds < 500000.0);
        }
        CHECK(probe.notedMicroseconds == probe.validatedMicroseconds);
    }

    SECTION("render duration is assigned before notePresented consumes it") {
        // Each submitted frame takes two fixed sleeps, so the first presented frame must report a
        // duration at least as large as one of them. A hook that observed the field before the loop
        // assigned it would see the default zero, which is exactly the F419 defect.
        constexpr auto sleepDuration = std::chrono::milliseconds{2};
        DiagnosticFixture fixture{sleepDuration};
        const auto probe = runDiagnosticLoop(fixture, 3);
        REQUIRE(probe.notedMicroseconds.size() >= 2);
        REQUIRE(probe.validatedMicroseconds.size() == probe.notedMicroseconds.size());
        const double floorMicroseconds = 1000.0; // one 2 ms sleep, with room for scheduler slack
        for (std::size_t index = 0; index < probe.notedMicroseconds.size(); ++index) {
            INFO("noted frame " << index << " duration_us " << probe.notedMicroseconds[index]);
            CHECK(probe.notedMicroseconds[index] >= floorMicroseconds);
            CHECK(probe.notedMicroseconds[index] == probe.validatedMicroseconds[index]);
        }
        CHECK(probe.notedFrames.front() == 0);
        CHECK(fixture.renderer.submits == probe.notedMicroseconds.size());
        CHECK(fixture.renderer.presents == probe.notedMicroseconds.size());
    }
}

TEST_CASE("ordinary Player discards changed physical layout before submit and recovers",
          "[player][control][frame][frame-layout]") {
    using cuexis::playback::detail::FrameLayoutRendererBinding;
    using cuexis::playback::detail::sameFrameTarget;
    using cuexis::playback::experimental::FrameFraming;
    using cuexis::playback::experimental::FrameRotation;
    using cuexis::playback::experimental::FrameTarget;
    using cuexis::playback::experimental::LaidOutFrame;
    const std::string_view changedField =
        GENERATE("host.x", "host.y", "host.width", "host.height", "rotation", "extent", "empty");
    CAPTURE(changedField);
    const FrameTarget original{{1600, 1000}, {100, 50, 1280, 721}, FrameRotation::Deg0};
    FrameTarget next = original;
    if (changedField == "host.x")
        next.host.x = 200;
    if (changedField == "host.y")
        next.host.y = 80;
    if (changedField == "host.width")
        next.host.width = 1279;
    if (changedField == "host.height")
        next.host.height = 720;
    if (changedField == "rotation")
        next.rotation = FrameRotation::Deg90;
    if (changedField == "extent")
        next.extent.width = 1700;
    if (changedField == "empty")
        next = FrameTarget{{0, 0}, {0, 0, 0, 0}, FrameRotation::Deg0};

    DiagnosticFixture fixture{std::chrono::microseconds{0}};
    auto& controller = *fixture.controller;
    REQUIRE(controller.apply({.kind = cuexis::player_support::PlayerCommandKind::Load}));
    REQUIRE(controller.apply({.kind = cuexis::player_support::PlayerCommandKind::Play}));
    REQUIRE(fixture.renderer.prepares == 1);
    REQUIRE(fixture.renderer.hasActivePresentation());
    struct SubmissionProbe final {
        SlowRenderer& renderer;
        std::vector<FrameTarget> targets;
        const LaidOutFrame* submitted{};
    } submissions{fixture.renderer, {}, nullptr};
    const FrameLayoutRendererBinding binding{
        &fixture.renderer, &submissions,
        [](void* state, const cuexis::playback::PresentationCandidateInput& candidate,
           std::span<const FrameFraming>) -> Result<PreparedPresentation> {
            return static_cast<SubmissionProbe*>(state)->renderer.prepareOwned(candidate);
        },
        [](void* state, const LaidOutFrame& frame, const FrameTarget& current,
           const cuexis::render::RenderScene* scene)
            -> Result<cuexis::presentation_renderer::DrawSummary> {
            auto& probe = *static_cast<SubmissionProbe*>(state);
            CHECK(sameFrameTarget(frame.layout().target, current));
            CHECK(probe.renderer.prepares == 1);
            CHECK(probe.renderer.hasActivePresentation());
            probe.targets.push_back(current);
            probe.submitted = &frame;
            return probe.renderer.submit(frame.snapshot(), scene);
        }};
    const bool empty = changedField == "empty";
    ScriptedSurface surface{std::vector<std::vector<PlayerInputAction>>(empty ? 4 : 3)};
    FrameTarget ownerTarget = original;
    std::size_t rounds = 0;
    std::size_t receipts = 0;
    std::size_t reads = 0;
    const LaidOutFrame* observed{};
    PlayerHooks hooks;
    hooks.beforeAudioService = [&](std::uint32_t rendered) -> Result<void> {
        ++rounds;
        if (rounds == 3 || (empty && rounds == 4)) {
            // The old attempt performed neither submit nor present, even for a valid target
            // with the same extent. An empty attempt also produces no successful receipt.
            CHECK(fixture.renderer.submits == 1);
            CHECK(fixture.renderer.presents == 1);
            CHECK(rendered == 1);
            CHECK(receipts == 1);
            CHECK(controller.state() == cuexis::player_support::PlayerAppState::Playing);
        }
        if (empty && rounds == 4) {
            ownerTarget = original;
        }
        return {};
    };
    hooks.beforeLaidOutSubmit = [&](const LaidOutFrame& frame, const FrameTarget& current,
                                    std::uint32_t) -> Result<void> {
        CHECK(sameFrameTarget(frame.layout().target, current));
        observed = &frame;
        if (rounds == 2) {
            // This hook runs after the FPS overlay, immediately before the final target read.
            ownerTarget = next;
        }
        return {};
    };
    hooks.notePresented = [&](const PlayerPresentedFrame& presented) -> Result<void> {
        ++receipts;
        CHECK(presented.laidOutFrame == observed);
        CHECK(presented.laidOutFrame == submissions.submitted);
        return {};
    };
    PlayerFrameLoop loop{.controller = controller,
                         .renderer = fixture.renderer,
                         .surface = surface,
                         .showFps = true,
                         .layoutBinding = &binding,
                         .readFrameTarget = [&]() -> Result<FrameTarget> {
                             ++reads;
                             return ownerTarget;
                         },
                         .hooks = std::move(hooks),
                         .logger = *fixture.logger};
    REQUIRE(runPlayerFrameLoop(loop));
    REQUIRE(submissions.targets.size() == 2);
    CHECK(sameFrameTarget(submissions.targets[0], original));
    CHECK(sameFrameTarget(submissions.targets[1], empty ? original : next));
    CHECK(fixture.renderer.presents == 2);
    CHECK(receipts == 2);
    CHECK(reads == (empty ? 10 : 9));
}

TEST_CASE("ordinary Player stops before formal submit when its laid-out hook fails",
          "[player][control][frame][frame-layout]") {
    using cuexis::playback::detail::FrameLayoutRendererBinding;
    using cuexis::playback::experimental::FrameFraming;
    using cuexis::playback::experimental::FrameTarget;
    using cuexis::playback::experimental::LaidOutFrame;
    const std::string_view failure = GENERATE("draw_empty", "read_empty");
    const auto run = [&](bool enableHook) {
        DiagnosticFixture fixture{std::chrono::microseconds{0}};
        auto& controller = *fixture.controller;
        REQUIRE(controller.apply({.kind = cuexis::player_support::PlayerCommandKind::Load}));
        REQUIRE(controller.apply({.kind = cuexis::player_support::PlayerCommandKind::Play}));
        const FrameLayoutRendererBinding binding{
            &fixture.renderer, &fixture.renderer,
            [](void* object, const cuexis::playback::PresentationCandidateInput& candidate,
               std::span<const FrameFraming>) -> Result<PreparedPresentation> {
                return static_cast<SlowRenderer*>(object)->prepareOwned(candidate);
            },
            [](void* object, const LaidOutFrame& frame, const FrameTarget&,
               const cuexis::render::RenderScene* scene)
                -> Result<cuexis::presentation_renderer::DrawSummary> {
                return static_cast<SlowRenderer*>(object)->submit(frame.snapshot(), scene);
            }};
        ScriptedSurface surface{std::vector<std::vector<PlayerInputAction>>(enableHook ? 2 : 1)};
        std::size_t receipts = 0;
        std::size_t hookCalls = 0;
        const LaidOutFrame* probed{};
        PlayerHooks hooks;
        if (enableHook) {
            hooks.beforeLaidOutSubmit = [&](const LaidOutFrame& frame, const FrameTarget&,
                                            std::uint32_t rendered) -> Result<void> {
                ++hookCalls;
                CHECK(fixture.renderer.submits == rendered);
                CHECK(fixture.renderer.presents == rendered);
                CHECK(receipts == rendered);
                if (rendered == 1) {
                    return unexpected(
                        Error{"test.borrowed_probe.failure", "Injected probe failure"}.withContext(
                            "probe_stage", std::string{failure}));
                }
                probed = &frame;
                return {};
            };
        }
        hooks.notePresented = [&](const PlayerPresentedFrame& frame) -> Result<void> {
            if (enableHook) {
                CHECK(frame.laidOutFrame == probed);
            }
            ++receipts;
            return {};
        };
        PlayerFrameLoop loop{.controller = controller,
                             .renderer = fixture.renderer,
                             .surface = surface,
                             .layoutBinding = &binding,
                             .hooks = std::move(hooks),
                             .logger = *fixture.logger};
        const auto result = runPlayerFrameLoop(loop);
        if (enableHook) {
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "test.borrowed_probe.failure");
            CHECK(result.error().message() == "Injected probe failure");
            REQUIRE(result.error().context().size() == 1);
            CHECK(result.error().context()[0].key == "probe_stage");
            CHECK(result.error().context()[0].value == failure);
            CHECK(hookCalls == 2);
        } else {
            REQUIRE(result);
        }
        CHECK(fixture.renderer.prepares == 1);
        CHECK(fixture.renderer.submits == 1);
        CHECK(fixture.renderer.presents == 1);
        CHECK(controller.state() == cuexis::player_support::PlayerAppState::Playing);
        CHECK(receipts == 1);
    };
    run(true);
    run(false);
}
