#pragma once

// Draws the two D-16 startup states inside the real window: the no-source Empty window and the
// retryable error window. The shell has no OpenGL context and no Playback snapshot, so it owns a
// small SDL renderer and paints a dark background, ASCII reason lines and, for the Empty state,
// author-created stroke figures for 「无资源」. SDL types stay out of the header.

#include <cuexis/core/result.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

struct SDL_Renderer;

namespace cuexis::player {

struct StartupShellText final {
    // UTF-8 window title. Error windows carry the short real reason here as well.
    std::string title;
    // Lines drawn with SDL_RenderDebugText. Non-ASCII characters are replaced before this point;
    // a newline starts a new line.
    std::string ascii;
    // Draws the author-created 「无资源」 stroke figures under the ASCII lines.
    bool noResources{false};
};

// One renderer bound to the shell window. create() reports a platform failure; the caller may still
// keep the title-only window as a degraded fallback.
class StartupShellRenderer final {
  public:
    [[nodiscard]] static auto create(platform_sdl::SdlWindow& window)
        -> core::Result<std::unique_ptr<StartupShellRenderer>>;

    ~StartupShellRenderer();

    StartupShellRenderer(const StartupShellRenderer&) = delete;
    auto operator=(const StartupShellRenderer&) -> StartupShellRenderer& = delete;
    StartupShellRenderer(StartupShellRenderer&&) = delete;
    auto operator=(StartupShellRenderer&&) -> StartupShellRenderer& = delete;

    // Clears, draws the current text (and figures) and presents. Called once per shell frame. Every
    // SDL call is checked; the first frame is also read back to count real non-background pixels.
    [[nodiscard]] auto draw(const StartupShellText& text) -> core::Result<void>;

    // Evidence for the process tests: what the last successful draw submitted and what the first
    // frame's readback actually contained.
    [[nodiscard]] auto lastAsciiBytes() const noexcept -> std::size_t {
        return lastAsciiBytes_;
    }
    [[nodiscard]] auto lastGlyphCount() const noexcept -> int {
        return lastGlyphCount_;
    }
    [[nodiscard]] auto drawCount() const noexcept -> std::size_t {
        return drawCount_;
    }
    [[nodiscard]] auto lastNonBackgroundPixels() const noexcept -> std::size_t {
        return lastNonBackgroundPixels_;
    }
    [[nodiscard]] auto lastPixelHash() const noexcept -> std::uint64_t {
        return lastPixelHash_;
    }
    [[nodiscard]] auto lastPixelWidth() const noexcept -> int {
        return lastPixelWidth_;
    }
    [[nodiscard]] auto lastPixelHeight() const noexcept -> int {
        return lastPixelHeight_;
    }

  private:
    StartupShellRenderer(platform_sdl::SdlWindow& window, SDL_Renderer* renderer) noexcept;

    platform_sdl::SdlWindow* window_;
    SDL_Renderer* renderer_;
    std::string lastTitle_;
    std::size_t lastAsciiBytes_{};
    int lastGlyphCount_{};
    std::size_t drawCount_{};
    std::size_t lastNonBackgroundPixels_{};
    std::uint64_t lastPixelHash_{};
    int lastPixelWidth_{};
    int lastPixelHeight_{};
};

} // namespace cuexis::player
