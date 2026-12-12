// rr_player_commands: the window action -> production command translation, driven through the
// production SDL surface factory (SdlPlayerSurface) and the same PlayerController command entry.
// The pure mappings that stay independent of a window and of the T-14 owner matrix are kept as
// the first sections. The surface sections inject real SDL events under SDL_VIDEODRIVER=dummy.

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
#include <iterator>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace {

using cuexis::player::makePlayerSurface;
using cuexis::player::playerCommandForInput;
using cuexis::player::PlayerInputAction;
using cuexis::player::playerInputActionName;
using cuexis::player::PlayerSurface;
using cuexis::player_support::PlayerAppState;
using cuexis::player_support::PlayerCommandKind;

// One real SDL runtime/window pair under the dummy video driver. The surface factory consumes the
// production SdlPlayerSurface, so the key events below are the same ones a real window reports.
class SdlSurfaceHarness final {
  public:
    SdlSurfaceHarness() {
        auto runtime = cuexis::platform_sdl::SdlRuntime::create();
        REQUIRE(runtime.has_value());
        runtime_.emplace(std::move(*runtime));
        cuexis::platform_sdl::WindowConfig config{};
        config.title = "cuexis rr_player_commands surface";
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

    [[nodiscard]] auto surface(std::vector<std::uint32_t> gameplayKeys = {})
        -> std::unique_ptr<PlayerSurface> {
        return makePlayerSurface(*window_, std::move(gameplayKeys));
    }

    void pushKey(SDL_Scancode scancode, bool pressed, SDL_Keymod modifiers = SDL_KMOD_NONE) const {
        SDL_Event event{};
        event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = windowId_;
        event.key.scancode = scancode;
        // The physical scancode names the key; an unrelated keycode proves the surface does not
        // read layout text.
        event.key.key = SDLK_Q;
        event.key.mod = modifiers;
        REQUIRE(SDL_PushEvent(&event));
    }

    [[nodiscard]] auto poll(PlayerSurface& surface) const -> cuexis::player::PlayerInput {
        auto input = surface.pollInput();
        REQUIRE(input.has_value());
        return std::move(*input);
    }

  private:
    std::optional<cuexis::platform_sdl::SdlRuntime> runtime_;
    std::optional<cuexis::platform_sdl::SdlWindow> window_;
    SDL_WindowID windowId_{};
};

struct ControlKey final {
    SDL_Scancode scancode;
    PlayerInputAction action;
    const char* name;
};

constexpr ControlKey surfaceControlKeys[] = {
    {SDL_SCANCODE_R, PlayerInputAction::Retry, "retry"},
    {SDL_SCANCODE_F5, PlayerInputAction::Reload, "reload"},
    {SDL_SCANCODE_SPACE, PlayerInputAction::PlayPause, "play_pause"},
    {SDL_SCANCODE_S, PlayerInputAction::Stop, "stop"},
    {SDL_SCANCODE_B, PlayerInputAction::Rebuild, "rebuild"},
    {SDL_SCANCODE_ESCAPE, PlayerInputAction::Quit, "quit"},
};

[[nodiscard]] auto containsScanCode(const std::vector<cuexis::player::PlayerInput::Key>& keys,
                                    std::uint32_t scanCode) -> bool {
    for (const auto& key : keys) {
        if (key.scanCode == scanCode) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("rr_player_commands", "[player][rr][commands][input]") {
    SECTION("Retry has a stable action name and maps to the production Retry command") {
        CHECK(playerInputActionName(PlayerInputAction::Retry) == "retry");
        for (const auto state : {PlayerAppState::Empty, PlayerAppState::Playing,
                                 PlayerAppState::Paused, PlayerAppState::Failed}) {
            const auto command = playerCommandForInput(PlayerInputAction::Retry, state, 1234.0);
            CHECK(command.kind == PlayerCommandKind::Retry);
            // Retry reuses cached content: the input path does not reload or seek.
            CHECK(command.seekTargetMs == 0.0);
            CHECK(command.pauseSource == 0);
        }
    }

    SECTION("existing action mappings keep their command identity") {
        CHECK(playerInputActionName(PlayerInputAction::Reload) == "reload");
        CHECK(playerInputActionName(PlayerInputAction::PlayPause) == "play_pause");
        CHECK(playerCommandForInput(PlayerInputAction::Reload, PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Reload);
        CHECK(playerCommandForInput(PlayerInputAction::Stop, PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Stop);
        CHECK(
            playerCommandForInput(PlayerInputAction::Rebuild, PlayerAppState::Playing, 0.0).kind ==
            PlayerCommandKind::Rebuild);
    }

    SECTION("Space resolves Pause while playing and Play in every other state") {
        CHECK(playerCommandForInput(PlayerInputAction::PlayPause, PlayerAppState::Playing, 0.0)
                  .kind == PlayerCommandKind::Pause);
        for (const auto state :
             {PlayerAppState::Empty, PlayerAppState::Paused, PlayerAppState::Failed}) {
            CHECK(playerCommandForInput(PlayerInputAction::PlayPause, state, 0.0).kind ==
                  PlayerCommandKind::Play);
        }
    }

    SECTION("seek step keeps the existing five-second window mapping") {
        CHECK(
            playerCommandForInput(PlayerInputAction::SeekBackward, PlayerAppState::Playing, 6000.0)
                .seekTargetMs == 1000.0);
        CHECK(playerCommandForInput(PlayerInputAction::SeekForward, PlayerAppState::Playing, 0.0)
                  .seekTargetMs == 5000.0);
    }

    SECTION("the production SdlPlayerSurface reports named actions and drops reserved keys") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface({static_cast<std::uint32_t>(SDL_SCANCODE_H)});
        for (const auto& key : surfaceControlKeys) {
            harness.pushKey(key.scancode, true);
            harness.pushKey(key.scancode, false);
        }
        // A gameplay-mapped key never produces a named action, but its raw transitions stay in the
        // gameplay stream.
        harness.pushKey(SDL_SCANCODE_H, true);
        harness.pushKey(SDL_SCANCODE_H, false);
        const auto input = harness.poll(*surface);
        REQUIRE(input.actions.size() == std::size(surfaceControlKeys));
        for (std::size_t index = 0; index < std::size(surfaceControlKeys); ++index) {
            CHECK(input.actions[index] == surfaceControlKeys[index].action);
        }
        // Every reserved control press and release is filtered from the gameplay keys, including
        // the Escape and Space transitions that would otherwise look like raw gameplay input.
        for (const auto& key : surfaceControlKeys) {
            CHECK_FALSE(containsScanCode(input.keys, static_cast<std::uint32_t>(key.scancode)));
        }
        // The unmodified gameplay key keeps exactly one press and one release.
        REQUIRE(input.keys.size() == 2);
        CHECK(input.keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK(input.keys[0].pressed);
        CHECK(input.keys[1].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK_FALSE(input.keys[1].pressed);

        // Same real surface -> the same production command translation the frame loop uses.
        CHECK(playerCommandForInput(input.actions[0], PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Retry);
        CHECK(playerCommandForInput(input.actions[1], PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Reload);
        CHECK(playerCommandForInput(input.actions[2], PlayerAppState::Paused, 0.0).kind ==
              PlayerCommandKind::Play);
        CHECK(playerCommandForInput(input.actions[3], PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Stop);
        CHECK(playerCommandForInput(input.actions[4], PlayerAppState::Playing, 0.0).kind ==
              PlayerCommandKind::Rebuild);
    }

    SECTION("modified keys keep their raw release while only presses suppress named commands") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        // Shift+R: the named command is suppressed by the platform, but the physical transition is
        // still reported so later gameplay routing sees the real release.
        harness.pushKey(SDL_SCANCODE_R, true, SDL_KMOD_LSHIFT);
        harness.pushKey(SDL_SCANCODE_R, false, SDL_KMOD_LSHIFT);
        // Shift+H is not a control key: the press and its paired release stay in the gameplay
        // stream exactly once each even though the named key is Unknown while Shift is held.
        harness.pushKey(SDL_SCANCODE_H, true, SDL_KMOD_LSHIFT);
        harness.pushKey(SDL_SCANCODE_H, false, SDL_KMOD_LSHIFT);
        const auto input = harness.poll(*surface);
        // The reserved R transitions are filtered by scancode even though the named key is Unknown.
        CHECK_FALSE(containsScanCode(input.keys, static_cast<std::uint32_t>(SDL_SCANCODE_R)));
        CHECK(input.actions.empty());
        REQUIRE(input.keys.size() == 2);
        CHECK(input.keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK(input.keys[0].pressed);
        CHECK(input.keys[1].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK_FALSE(input.keys[1].pressed);
    }

    SECTION("reserved keys bound as gameplay scan codes still produce no named command") {
        SdlSurfaceHarness harness;
        // Production content binding a reserved key would be rejected by the judgement admission;
        // the surface keeps the defensive behaviour: the reserved physical key neither sends a
        // named command nor enters the gameplay stream.
        auto surface = harness.surface({static_cast<std::uint32_t>(SDL_SCANCODE_SPACE)});
        harness.pushKey(SDL_SCANCODE_SPACE, true);
        harness.pushKey(SDL_SCANCODE_SPACE, false);
        const auto input = harness.poll(*surface);
        CHECK(input.actions.empty());
        CHECK(input.keys.empty());
    }

    SECTION("D-14 resume routing: Space is a control request, never a gameplay transition") {
        // The resume key is routed through the same real surface and command entry as the frame
        // loop. The frozen-frame confirmation and same-run proof stay in the ExecutionHost owner
        // matrix; this case pins the window-side routing contract: the resume press/release never
        // enters the gameplay key stream, no state changes before the explicit submission, and the
        // following non-reserved key still produces exactly one Press and one Release.
        Fixture fixture;
        REQUIRE(fixture.load(chartClockProject));
        REQUIRE(fixture.play());
        auto pause =
            playerCommandForInput(PlayerInputAction::PlayPause, PlayerAppState::Playing, 0.0);
        REQUIRE(pause.kind == PlayerCommandKind::Pause);
        REQUIRE(fixture.apply(std::move(pause)));
        REQUIRE(fixture.controller->state() == PlayerAppState::Paused);

        SdlSurfaceHarness harness;
        auto surface = harness.surface({static_cast<std::uint32_t>(SDL_SCANCODE_H)});
        harness.pushKey(SDL_SCANCODE_SPACE, true);
        harness.pushKey(SDL_SCANCODE_SPACE, false);
        const auto resumeInput = harness.poll(*surface);
        REQUIRE(resumeInput.actions.size() == 1);
        CHECK(resumeInput.actions[0] == PlayerInputAction::PlayPause);
        CHECK(resumeInput.keys.empty());
        // The press alone does not change the application state; the accepted command is submitted
        // explicitly through the same entry afterwards.
        CHECK(fixture.controller->state() == PlayerAppState::Paused);
        auto resume =
            playerCommandForInput(resumeInput.actions[0], fixture.controller->state(), 0.0);
        CHECK(resume.kind == PlayerCommandKind::Play);
        REQUIRE(fixture.apply(std::move(resume)));
        CHECK(fixture.controller->state() == PlayerAppState::Playing);

        // The resume key routing did not swallow the next ordinary gameplay key: one physical
        // press and its paired release are delivered exactly once.
        harness.pushKey(SDL_SCANCODE_H, true);
        harness.pushKey(SDL_SCANCODE_H, false);
        const auto gameplayInput = harness.poll(*surface);
        CHECK(gameplayInput.actions.empty());
        REQUIRE(gameplayInput.keys.size() == 2);
        CHECK(gameplayInput.keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK(gameplayInput.keys[0].pressed);
        CHECK(gameplayInput.keys[1].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK_FALSE(gameplayInput.keys[1].pressed);
    }
}
