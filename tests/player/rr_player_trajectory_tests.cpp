// rr_player_trajectory_diff (P4-08 control-trajectory differential): the development wrapper mode
// and the formal entry mode must apply the same user input to the same production control path and
// produce the same control trajectory. Both runs below drive the real runPlayerFrameLoop and the
// real PlayerController; the formal run reads the production SdlPlayerSurface over injected SDL
// events, the wrapper run reads a scripted test surface while the smoke-test wrapper mode is
// enabled (the deterministic wrapper clock), so the comparison also pins that the wrapper adds no
// control divergence. A negative control proves the comparison is sensitive to different input.

#include "player_assembly.hpp"
#include "player_control.hpp"
#include "player_control_fixture.hpp"
#include "player_log.hpp"
#include "player_surface.hpp"

#include <cuexis/platform_sdl/sdl_runtime.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>

#include <SDL3/SDL.h>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using cuexis::player::PlayerFrameLoop;
using cuexis::player::PlayerInput;
using cuexis::player::PlayerInputAction;
using cuexis::player::PlayerRunEndReason;
using cuexis::player::PlayerSurface;
using cuexis::player::runPlayerFrameLoop;
using cuexis::player_support::PlayerAppState;

constexpr std::uint32_t trajectoryFrames = 6;

struct TrajectoryStep final {
    std::uint32_t frame{};
    PlayerAppState state{PlayerAppState::Empty};
    std::uint64_t runEpoch{};
    PlayerRunEndReason endReason{PlayerRunEndReason::None};
    friend auto operator==(const TrajectoryStep&, const TrajectoryStep&) -> bool = default;
};

using Trajectory = std::vector<TrajectoryStep>;

// The development-wrapper surface: reports one scripted action batch per poll. It is the same
// test double the control suite already uses to drive the production loop without a window.
class WrapperSurface final : public PlayerSurface {
  public:
    explicit WrapperSurface(std::vector<std::vector<PlayerInputAction>> script)
        : script_(std::move(script)) {}

    [[nodiscard]] auto pollInput() -> cuexis::core::Result<PlayerInput> override {
        PlayerInput input;
        if (pollCount_ >= script_.size()) {
            input.quitRequested = true;
            return input;
        }
        input.actions = script_[pollCount_++];
        return input;
    }

    [[nodiscard]] auto drawableSize()
        -> cuexis::core::Result<cuexis::player::PlayerDrawableSize> override {
        return cuexis::player::PlayerDrawableSize{.width = 320, .height = 240};
    }

  private:
    std::vector<std::vector<PlayerInputAction>> script_;
    std::size_t pollCount_{};
};

// The formal-entry side: a real SDL window under the dummy driver plus the production surface
// factory. Events are pushed between frame-loop iterations so each iteration sees exactly one
// user transition, like a real window event queue drained once per frame.
class FormalEntryHarness final {
  public:
    FormalEntryHarness() {
        auto runtime = cuexis::platform_sdl::SdlRuntime::create();
        REQUIRE(runtime.has_value());
        runtime_.emplace(std::move(*runtime));
        cuexis::platform_sdl::WindowConfig config{};
        config.title = "cuexis trajectory diff";
        config.width = 320;
        config.height = 240;
        config.resizable = false;
        config.highDpi = false;
        config.openGl = false;
        auto window = cuexis::platform_sdl::SdlWindow::create(*runtime_, config);
        REQUIRE(window.has_value());
        window_.emplace(std::move(*window));
        const auto lease = window_->lease();
        windowId_ = SDL_GetWindowID(static_cast<SDL_Window*>(lease.nativeHandle()));
        REQUIRE(windowId_ != 0);
    }

    [[nodiscard]] auto surface() -> std::unique_ptr<PlayerSurface> {
        return cuexis::player::makePlayerSurface(*window_);
    }

    void apply(PlayerInputAction action) {
        switch (action) {
        case PlayerInputAction::PlayPause:
            push(SDL_SCANCODE_SPACE);
            break;
        case PlayerInputAction::Stop:
            push(SDL_SCANCODE_S);
            break;
        case PlayerInputAction::Reload:
            push(SDL_SCANCODE_F5);
            break;
        case PlayerInputAction::Retry:
            push(SDL_SCANCODE_R);
            break;
        case PlayerInputAction::Rebuild:
            push(SDL_SCANCODE_B);
            break;
        case PlayerInputAction::Quit:
            push(SDL_SCANCODE_ESCAPE);
            break;
        case PlayerInputAction::SeekBackward:
        case PlayerInputAction::SeekForward:
            push(action == PlayerInputAction::SeekBackward ? SDL_SCANCODE_LEFT
                                                           : SDL_SCANCODE_RIGHT);
            break;
        }
    }

  private:
    void push(SDL_Scancode scanCode) {
        SDL_Event down{};
        down.type = SDL_EVENT_KEY_DOWN;
        down.key.windowID = windowId_;
        down.key.scancode = scanCode;
        down.key.key = SDLK_Q;
        REQUIRE(SDL_PushEvent(&down));
        SDL_Event up{};
        up.type = SDL_EVENT_KEY_UP;
        up.key.windowID = windowId_;
        up.key.scancode = scanCode;
        up.key.key = SDLK_Q;
        REQUIRE(SDL_PushEvent(&up));
    }

    std::optional<cuexis::platform_sdl::SdlRuntime> runtime_;
    std::optional<cuexis::platform_sdl::SdlWindow> window_;
    SDL_WindowID windowId_{};
};

[[nodiscard]] auto recordStep(std::uint32_t frame, Fixture& fixture) -> TrajectoryStep {
    return TrajectoryStep{.frame = frame,
                          .state = fixture.controller->state(),
                          .runEpoch = fixture.controller->runEpoch(),
                          .endReason = fixture.controller->runEndReason()};
}

// Runs one trajectory through the production frame loop. `wrapper` selects the development
// wrapper mode; the action list is the same user input in both runs.
[[nodiscard]] auto runOne(bool wrapper, std::span<const PlayerInputAction> actions) -> Trajectory {
    Fixture fixture;
    REQUIRE(fixture.load(chartClockProject));
    Trajectory trajectory;
    if (wrapper) {
        std::vector<std::vector<PlayerInputAction>> script;
        for (const auto action : actions) {
            script.push_back({action});
        }
        WrapperSurface surface{std::move(script)};
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = surface,
                             .smokeTest = true,
                             .logger = *fixture.logger};
        loop.hooks.beforeAudioService =
            [&](std::uint32_t renderedFrames) -> cuexis::core::Result<void> {
            if (renderedFrames < actions.size()) {
                trajectory.push_back(recordStep(renderedFrames, fixture));
            }
            return {};
        };
        auto ran = runPlayerFrameLoop(loop);
        REQUIRE(ran);
    } else {
        FormalEntryHarness harness;
        auto surface = harness.surface();
        // The first user transition is queued before the loop; every later one is queued from the
        // hook after the previous iteration consumed its event, so each frame sees one batch.
        harness.apply(actions[0]);
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = *surface,
                             .smokeTest = false,
                             .logger = *fixture.logger};
        loop.hooks.beforeAudioService =
            [&](std::uint32_t renderedFrames) -> cuexis::core::Result<void> {
            if (renderedFrames < actions.size()) {
                trajectory.push_back(recordStep(renderedFrames, fixture));
                const auto nextFrame = renderedFrames + 1;
                harness.apply(nextFrame < actions.size() ? actions[nextFrame]
                                                         : PlayerInputAction::Quit);
            }
            return {};
        };
        auto ran = runPlayerFrameLoop(loop);
        REQUIRE(ran);
    }
    return trajectory;
}

[[nodiscard]] auto equalTrajectories(const Trajectory& left, const Trajectory& right) -> bool {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (!(left[index] == right[index])) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("rr_player_trajectory_diff", "[player][rr][trajectory][wrapper][p4-08]") {
    // The same user input: play, stop, play, pause, reload, play again.
    const std::vector<PlayerInputAction> input{
        PlayerInputAction::PlayPause, PlayerInputAction::Stop,   PlayerInputAction::PlayPause,
        PlayerInputAction::PlayPause, PlayerInputAction::Reload, PlayerInputAction::PlayPause};

    const auto wrapper = runOne(true, input);
    const auto formal = runOne(false, input);
    REQUIRE(wrapper.size() == trajectoryFrames);
    REQUIRE(formal.size() == trajectoryFrames);
    CHECK(equalTrajectories(wrapper, formal));

    // Pin the expected control trajectory so a change in either path is visible in the failure.
    const std::vector<PlayerAppState> expectedStates{
        PlayerAppState::Playing, PlayerAppState::Stopped, PlayerAppState::Playing,
        PlayerAppState::Paused,  PlayerAppState::Paused,  PlayerAppState::Playing};
    for (std::size_t index = 0; index < expectedStates.size(); ++index) {
        CHECK(wrapper[index].state == expectedStates[index]);
        CHECK(formal[index].state == expectedStates[index]);
    }
    // The first step is before any run-end transition; later steps may carry the Stop marker and
    // the reload's reset, and the cross-trajectory comparison above already includes them.
    CHECK(formal[0].endReason == PlayerRunEndReason::None);

    SECTION("the differential is sensitive to a different input order") {
        // Replacing the reload with a stop makes the fifth step Stopped instead of Paused. A
        // comparison that reported equality regardless of input would miss this difference.
        auto different = input;
        different[4] = PlayerInputAction::Stop;
        const auto differentTrajectory = runOne(false, different);
        REQUIRE(differentTrajectory.size() == trajectoryFrames);
        CHECK_FALSE(equalTrajectories(differentTrajectory, formal));
        CHECK(differentTrajectory[4].state == PlayerAppState::Stopped);
        CHECK(formal[4].state == PlayerAppState::Paused);
    }
}
