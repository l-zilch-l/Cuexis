// R-12 / rr_player_frame_selection: the startup --aspect / --rotate request feeds the real
// Playback layout API. The mapping and the content-stage Exact precheck are pure values; the loop
// cases drive the production PlayerController and frame loop with the real laid-out extraction and
// a neutral renderer, so no window, GL context, or audio device exists. A display-backed error
// window, the initial window sizing and resize re-selection stay device evidence.

#include "player_control_fixture.hpp"
#include "player_frame_selection.hpp"

#include <cuexis/playback/frame_layout_access.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using cuexis::playback::PlaybackMode;
using cuexis::playback::experimental::AspectRatio;
using cuexis::playback::experimental::FrameFraming;
using cuexis::playback::experimental::FrameRotation;
using cuexis::playback::experimental::FrameTarget;
using cuexis::playback::experimental::FramingSelection;
using cuexis::player::PlayerAspectOption;
using cuexis::player::PlayerFrameLoop;
using cuexis::player::PlayerInputAction;
using cuexis::player::PlayerOptions;
using cuexis::player::startupFrameRotation;
using cuexis::player::startupFramingRequest;
using cuexis::player::validateStartupFrameSelection;

[[nodiscard]] auto aspectOption(bool automatic, std::uint32_t width, std::uint32_t height)
    -> PlayerAspectOption {
    PlayerAspectOption option;
    option.automatic = automatic;
    option.width = width;
    option.height = height;
    return option;
}

[[nodiscard]] auto exactOptions(std::uint32_t width, std::uint32_t height) -> PlayerOptions {
    PlayerOptions options;
    options.aspect = aspectOption(false, width, height);
    return options;
}

// The prepared table used by the validation and loop cases: 16:9 first (the author default) and
// 7:3 (== 42:18 reduced) second.
constexpr std::array<FrameFraming, 2> declaredFramings{{
    FrameFraming{AspectRatio{16, 9}, 1.0},
    FrameFraming{AspectRatio{7, 3}, 1.0},
}};

// A prepared bundle of the legacy no-framing project used by the validation case.
[[nodiscard]] auto prepareLegacyBundle() -> cuexis::core::Result<cuexis::player::PlayerLoadBundle> {
    auto source = player_control_fixture::projectSource(player_control_fixture::chartClockProject);
    if (!source) {
        return cuexis::core::unexpected(std::move(source.error()));
    }
    return cuexis::player::preparePlayerLoadBundle(std::move(*source), PlaybackMode::ChartClock, 0);
}

// Captures what the production frame loop submitted: the physical target it selected the layout
// for and the framing the extraction actually chose.
struct LaidOutSubmissionProbe final {
    cuexis::presentation_renderer::TestPresentationRenderer* renderer{};
    std::vector<FrameTarget> targets;
    std::vector<std::optional<FrameFraming>> selectedFramings;
};

// The no-framing legacy project is enough to prove the loop forwards the startup rotation and the
// framing request; a real declared framing table needs the GL layout backend (R5 evidence) and the
// Player-level command/error-window vectors need a display, so they stay device evidence.
struct LoopHarness final {
    player_control_fixture::Fixture fixture;
    LaidOutSubmissionProbe probe{&fixture.renderer};
    cuexis::playback::detail::FrameLayoutRendererBinding binding{
        &fixture.renderer, &probe,
        [](void* state, const cuexis::playback::PresentationCandidateInput& candidate,
           std::span<const FrameFraming>)
            -> cuexis::core::Result<cuexis::presentation_renderer::PreparedPresentation> {
            return static_cast<LaidOutSubmissionProbe*>(state)->renderer->prepareOwned(candidate);
        },
        [](void* state, const cuexis::playback::experimental::LaidOutFrame& frame,
           const FrameTarget& current, const cuexis::render::RenderScene* scene)
            -> cuexis::core::Result<cuexis::presentation_renderer::DrawSummary> {
            auto& captured = *static_cast<LaidOutSubmissionProbe*>(state);
            captured.targets.push_back(current);
            captured.selectedFramings.push_back(frame.framing());
            return captured.renderer->submit(frame.snapshot(), scene);
        }};
    std::vector<std::vector<PlayerInputAction>> script{2};
    player_control_fixture::ScriptedSurface surface{std::move(script)};
};

} // namespace

TEST_CASE("startup frame selection maps --aspect and --rotate onto the layout request",
          "[player][frame][layout][selection]") {
    SECTION("omitted aspect keeps the author default and omitted rotate is zero") {
        const PlayerOptions options;
        const auto request = startupFramingRequest(options);
        CHECK(request.selection == FramingSelection::Default);
        CHECK_FALSE(request.exact.has_value());
        CHECK(startupFrameRotation(options) == FrameRotation::Deg0);
    }

    SECTION("auto selects the largest declared ratio and explicit W:H selects it exactly") {
        PlayerOptions options;
        options.aspect = aspectOption(true, 0, 0);
        auto automatic = startupFramingRequest(options);
        CHECK(automatic.selection == FramingSelection::BestFit);
        CHECK_FALSE(automatic.exact.has_value());

        options.aspect = aspectOption(false, 7, 3);
        auto exact = startupFramingRequest(options);
        CHECK(exact.selection == FramingSelection::Exact);
        REQUIRE(exact.exact.has_value());
        CHECK(exact.exact->width == 7);
        CHECK(exact.exact->height == 3);
    }

    SECTION("every accepted rotate value keeps its quarter turn") {
        for (const auto& [degrees, rotation] :
             {std::pair{std::uint16_t{0}, FrameRotation::Deg0},
              std::pair{std::uint16_t{90}, FrameRotation::Deg90},
              std::pair{std::uint16_t{180}, FrameRotation::Deg180},
              std::pair{std::uint16_t{270}, FrameRotation::Deg270}}) {
            PlayerOptions options;
            options.rotationDegrees = degrees;
            INFO("degrees: " << degrees);
            CHECK(startupFrameRotation(options) == rotation);
        }
    }
}

TEST_CASE("startup exact aspect is prechecked against the prepared framings",
          "[player][frame][layout][selection]") {
    // The legacy project has no declared framings: Default and BestFit stay accepted and an Exact
    // request fails with the documented aspect_unavailable code before any device exists.
    auto legacy = prepareLegacyBundle();
    REQUIRE(legacy.has_value());

    const PlayerOptions defaultOptions;
    CHECK(validateStartupFrameSelection(legacy->prepared, defaultOptions).has_value());

    PlayerOptions automaticOptions;
    automaticOptions.aspect = aspectOption(true, 0, 0);
    CHECK(validateStartupFrameSelection(legacy->prepared, automaticOptions).has_value());

    const auto undeclared = validateStartupFrameSelection(legacy->prepared, exactOptions(3, 2));
    REQUIRE_FALSE(undeclared.has_value());
    CHECK(undeclared.error().code() == "playback.presentation.layout.aspect_unavailable");
    CHECK(player_control_fixture::contextValue(undeclared.error(), "width") == "3");
    CHECK(player_control_fixture::contextValue(undeclared.error(), "height") == "2");

    // A declared table accepts the matching exact ratio and still refuses another one.
    auto bundle = prepareLegacyBundle();
    REQUIRE(bundle.has_value());
    REQUIRE(cuexis::playback::detail::FrameLayoutAccess::attachFramings(bundle->prepared,
                                                                        declaredFramings)
                .has_value());
    CHECK(validateStartupFrameSelection(bundle->prepared, exactOptions(7, 3)).has_value());
    const auto mismatch = validateStartupFrameSelection(bundle->prepared, exactOptions(8, 5));
    REQUIRE_FALSE(mismatch.has_value());
    CHECK(mismatch.error().code() == "playback.presentation.layout.aspect_unavailable");
}

TEST_CASE("the ordinary frame loop carries the startup rotation into the physical target",
          "[player][frame][layout][selection][loop]") {
    LoopHarness harness;
    REQUIRE(harness.fixture.load(player_control_fixture::chartClockProject).has_value());
    REQUIRE(harness.fixture.play().has_value());

    PlayerFrameLoop loop{.controller = *harness.fixture.controller,
                         .renderer = harness.fixture.renderer,
                         .surface = harness.surface,
                         .layoutBinding = &harness.binding,
                         .rotation = FrameRotation::Deg90,
                         .logger = *harness.fixture.logger};
    const auto ran = cuexis::player::runPlayerFrameLoop(loop);
    REQUIRE(ran.has_value());
    REQUIRE_FALSE(harness.probe.targets.empty());
    // The startup rotation is part of every physical target the layout API selects for, and the
    // legacy no-framing content keeps its established projection for that target.
    CHECK(harness.probe.targets.front().rotation == FrameRotation::Deg90);
    CHECK(harness.probe.targets.front().extent.width == 320);
    CHECK(harness.probe.targets.front().extent.height == 180);
    CHECK_FALSE(harness.probe.selectedFramings.front().has_value());
}

TEST_CASE("the ordinary frame loop forwards the startup framing request to the layout extraction",
          "[player][frame][layout][selection][loop]") {
    LoopHarness harness;
    REQUIRE(harness.fixture.load(player_control_fixture::chartClockProject).has_value());
    REQUIRE(harness.fixture.play().has_value());

    PlayerFrameLoop loop{.controller = *harness.fixture.controller,
                         .renderer = harness.fixture.renderer,
                         .surface = harness.surface,
                         .layoutBinding = &harness.binding,
                         .framingRequest = startupFramingRequest(exactOptions(7, 3)),
                         .logger = *harness.fixture.logger};
    const auto ran = cuexis::player::runPlayerFrameLoop(loop);
    // The exact request reaches the real extraction: the legacy content declares no framings, so
    // the documented selection diagnostic is returned instead of silently presenting the default
    // framing.
    REQUIRE_FALSE(ran.has_value());
    CHECK(ran.error().code() == "playback.presentation.layout.aspect_unavailable");
    CHECK(player_control_fixture::contextValue(ran.error(), "width") == "7");
    CHECK(player_control_fixture::contextValue(ran.error(), "height") == "3");
    CHECK(harness.probe.targets.empty());
}
