// rr_player_commands: the window action -> production command translation. The SDL surface,
// physical-key injection, and process-level vectors are added by T-15 alongside the platform
// target; these pure mappings stay independent of a window and of the T-14 owner matrix.

#include "player_control.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <string_view>

using cuexis::player::playerCommandForInput;
using cuexis::player::PlayerInputAction;
using cuexis::player::playerInputActionName;
using cuexis::player_support::PlayerAppState;
using cuexis::player_support::PlayerCommandKind;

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
}
