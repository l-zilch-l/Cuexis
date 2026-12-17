#pragma once

// Draws the two D-16 startup states inside the real window: the no-source Empty window and the
// retryable error window. The shell has no OpenGL context and no Playback snapshot, so it owns a
// small SDL renderer and paints a dark background plus ASCII reason lines. Policy: every in-window
// text line is ASCII rendered with SDL_RenderDebugText; hand-drawn glyphs and CJK glyphs are not
// used, so the window shows English only. SDL types stay out of the header.

#include "player_surface.hpp"

#include <cuexis/core/result.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>
#include <cuexis/render/render_scene.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

struct SDL_Renderer;

namespace cuexis::player {

// The playback window already owns a GL context. Rasterize the same SDL font offscreen
// and send its horizontal spans through the existing debug pass on an empty frame.
class PlayerLogger;
class ReloadFailurePage final {
  public:
    [[nodiscard]] auto draw(presentation_renderer::IPresentationRenderer& renderer,
                            std::string_view code, PlayerDrawableSize size, bool first,
                            PlayerLogger& logger) -> core::Result<void>;

  private:
    render::RenderScene scene_;
    playback::FrameSnapshot frame_;
};

struct StartupShellText final {
    // UTF-8 window title. Error windows carry the short real reason here as well.
    std::string title;
    // Lines drawn with SDL_RenderDebugText. Non-ASCII characters are replaced before this point;
    // a newline starts a new line.
    std::string ascii;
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
    std::size_t drawCount_{};
    std::size_t lastNonBackgroundPixels_{};
    std::uint64_t lastPixelHash_{};
    int lastPixelWidth_{};
    int lastPixelHeight_{};
};

} // namespace cuexis::player
