#pragma once

// Window facts and user input the control loop can consume without including SDL.

#include <cuexis/core/result.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace cuexis::player {

struct PlayerDrawableSize final {
    int width{0};
    int height{0};
};

[[nodiscard]] inline auto
fullDrawableTarget(PlayerDrawableSize drawable,
                   playback::experimental::FrameRotation rotation =
                       playback::experimental::FrameRotation::Deg0) noexcept
    -> playback::experimental::FrameTarget {
    const auto width = static_cast<std::uint32_t>(std::max(drawable.width, 0));
    const auto height = static_cast<std::uint32_t>(std::max(drawable.height, 0));
    return {{width, height}, {0, 0, width, height}, rotation};
}

// One user action a control surface can report. The action is independent of the windowing system
// and of the application state; PlayerController decides whether the resulting command is legal.
enum class PlayerInputAction : std::uint8_t {
    PlayPause = 0,
    Stop,
    SeekBackward,
    SeekForward,
    Reload,
    Rebuild,
    Quit,
    // Reopen from the cached prepared content without reading the source again. The production
    // command kind is owned by T-14; this action only carries the window request to it.
    Retry = 7,
};

// What the surface observed since the previous poll.
struct PlayerInput final {
    bool quitRequested{false};
    std::vector<PlayerInputAction> actions;
    struct Key final {
        std::uint32_t scanCode;
        bool pressed;
        std::uint64_t timestampNs;
    };
    std::vector<Key> keys;
    bool focusLost{false};
};

class PlayerSurface {
  public:
    virtual ~PlayerSurface() = default;

    PlayerSurface(const PlayerSurface&) = delete;
    auto operator=(const PlayerSurface&) -> PlayerSurface& = delete;
    PlayerSurface(PlayerSurface&&) = delete;
    auto operator=(PlayerSurface&&) -> PlayerSurface& = delete;

    // Drains the window event queue. Every action is reported exactly once per press.
    [[nodiscard]] virtual auto pollInput() -> core::Result<PlayerInput> = 0;
    [[nodiscard]] virtual auto drawableSize() -> core::Result<PlayerDrawableSize> = 0;

  protected:
    PlayerSurface() = default;
};

} // namespace cuexis::player
