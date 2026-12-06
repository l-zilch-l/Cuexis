#include "player_startup_shell.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::player {
namespace {

// Author-created stroke figures for 「无资源」: simple hand-drawn line segments on a 16x16 grid,
// owned by this project and not derived from any font file or font outline. They are only
// decorative window text for the D-16 Empty state.
struct GlyphStroke final {
    std::int8_t x1;
    std::int8_t y1;
    std::int8_t x2;
    std::int8_t y2;
};

struct Glyph final {
    std::string_view name;
    std::vector<GlyphStroke> strokes;
};

const std::array<Glyph, 3> noResourcesGlyphs{{
    {"wu",
     {{2, 3, 12, 3},
      {1, 6, 14, 6},
      {8, 4, 4, 12},
      {8, 4, 8, 12},
      {3, 12, 12, 12},
      {12, 12, 12, 9}}},
    {"zi",
     {{2, 2, 2, 4},
      {5, 3, 5, 5},
      {6, 2, 12, 2},
      {10, 2, 7, 7},
      {7, 4, 7, 6},
      {8, 6, 13, 6},
      {9, 6, 9, 9},
      {12, 7, 9, 9},
      {4, 8, 12, 8},
      {4, 8, 4, 13},
      {12, 8, 12, 13},
      {4, 13, 12, 13},
      {5, 13, 3, 15},
      {11, 13, 13, 15}}},
    {"yuan",
     {{2, 3, 2, 4},
      {2, 6, 2, 7},
      {2, 9, 2, 10},
      {5, 2, 14, 2},
      {5, 2, 5, 14},
      {7, 5, 11, 5},
      {7, 5, 7, 9},
      {11, 5, 11, 9},
      {7, 9, 11, 9},
      {9, 10, 9, 14},
      {7, 12, 11, 12},
      {7, 13, 5, 15},
      {11, 13, 13, 15}}},
}};

constexpr int glyphCell = 16;
constexpr int glyphSpacing = 2;

[[nodiscard]] auto asciiLines(std::string_view text) -> std::size_t {
    return 1 + static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
}

[[nodiscard]] auto sdlFailure(std::string_view operation) -> core::Error {
    return core::Error{"player.startup.shell_draw_failed",
                       std::string{"The startup window could not draw: "} + std::string{operation}}
        .withContext("sdl_error", SDL_GetError());
}

} // namespace

StartupShellRenderer::StartupShellRenderer(platform_sdl::SdlWindow& window,
                                           SDL_Renderer* renderer) noexcept
    : window_{&window}, renderer_{renderer} {}

auto StartupShellRenderer::create(platform_sdl::SdlWindow& window)
    -> core::Result<std::unique_ptr<StartupShellRenderer>> {
    auto lease = window.lease();
    auto* nativeWindow = static_cast<SDL_Window*>(lease.nativeHandle());
    // Software first: it also works under the SDL dummy driver used by the process tests, and the
    // shell only needs flat fills, lines and the 8x8 debug font. Fall back to the platform default
    // renderer when the software driver is unavailable.
    auto* renderer = SDL_CreateRenderer(nativeWindow, SDL_SOFTWARE_RENDERER);
    if (renderer == nullptr) {
        renderer = SDL_CreateRenderer(nativeWindow, nullptr);
    }
    if (renderer == nullptr) {
        return core::unexpected(core::Error{"player.startup.shell_renderer_unavailable",
                                            "The startup window could not create an SDL renderer"}
                                    .withContext("sdl_error", SDL_GetError()));
    }
    return std::unique_ptr<StartupShellRenderer>{new StartupShellRenderer{window, renderer}};
}

StartupShellRenderer::~StartupShellRenderer() {
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
    }
}

auto StartupShellRenderer::draw(const StartupShellText& text) -> core::Result<void> {
    auto lease = window_->lease();
    auto* nativeWindow = static_cast<SDL_Window*>(lease.nativeHandle());
    if (lastTitle_ != text.title && !SDL_SetWindowTitle(nativeWindow, text.title.c_str())) {
        return core::unexpected(sdlFailure("set window title"));
    }
    lastTitle_ = text.title;

    int windowWidth = 0;
    int windowHeight = 0;
    if (!SDL_GetWindowSizeInPixels(nativeWindow, &windowWidth, &windowHeight)) {
        return core::unexpected(sdlFailure("query window size"));
    }
    if (windowWidth <= 0 || windowHeight <= 0) {
        return core::unexpected(
            core::Error{"player.startup.shell_draw_failed", "The startup window has no pixels"});
    }
    const float scale = std::max(1.0F, std::min(static_cast<float>(windowWidth) / 480.0F,
                                                static_cast<float>(windowHeight) / 320.0F));
    if (!SDL_SetRenderScale(renderer_, scale, scale)) {
        return core::unexpected(sdlFailure("set render scale"));
    }
    const int logicalWidth = std::max(1, static_cast<int>(static_cast<float>(windowWidth) / scale));
    const int logicalHeight =
        std::max(1, static_cast<int>(static_cast<float>(windowHeight) / scale));

    if (!SDL_SetRenderDrawColor(renderer_, 18, 18, 24, 255) || !SDL_RenderClear(renderer_)) {
        return core::unexpected(sdlFailure("clear"));
    }

    constexpr int characterWidth = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    constexpr int lineHeight = characterWidth + 4;
    const int lineCount = static_cast<int>(asciiLines(text.ascii));
    const int glyphBlockHeight = text.noResources ? glyphCell + 12 : 0;
    int cursorY = std::max((logicalHeight - (lineCount * lineHeight + glyphBlockHeight)) / 2, 4);

    if (!SDL_SetRenderDrawColor(renderer_, 235, 235, 240, 255)) {
        return core::unexpected(sdlFailure("set text color"));
    }
    std::size_t lineStart = 0;
    for (int line = 0; line < lineCount; ++line) {
        const auto lineEnd = text.ascii.find('\n', lineStart);
        const auto lineText = text.ascii.substr(
            lineStart, lineEnd == std::string::npos ? std::string::npos : lineEnd - lineStart);
        const int lineWidth = static_cast<int>(lineText.size()) * characterWidth;
        const float x = static_cast<float>((logicalWidth - lineWidth) / 2);
        if (!SDL_RenderDebugText(renderer_, x, static_cast<float>(cursorY), lineText.c_str())) {
            return core::unexpected(sdlFailure("draw text"));
        }
        cursorY += lineHeight;
        if (lineEnd == std::string::npos) {
            lineStart = text.ascii.size();
        } else {
            lineStart = lineEnd + 1;
        }
    }

    if (text.noResources) {
        cursorY += 6;
        constexpr int glyphBlockWidth =
            static_cast<int>(noResourcesGlyphs.size()) * glyphCell +
            (static_cast<int>(noResourcesGlyphs.size()) - 1) * glyphSpacing;
        const int startX = (logicalWidth - glyphBlockWidth) / 2;
        for (std::size_t glyphIndex = 0; glyphIndex < noResourcesGlyphs.size(); ++glyphIndex) {
            const int glyphX = startX + static_cast<int>(glyphIndex) * (glyphCell + glyphSpacing);
            for (const auto& stroke : noResourcesGlyphs[glyphIndex].strokes) {
                if (!SDL_RenderLine(renderer_, static_cast<float>(glyphX + stroke.x1),
                                    static_cast<float>(cursorY + stroke.y1),
                                    static_cast<float>(glyphX + stroke.x2),
                                    static_cast<float>(cursorY + stroke.y2))) {
                    return core::unexpected(sdlFailure("draw no-resources glyph"));
                }
            }
        }
    }

    // Real pixels, not just submitted commands: read the first frame back and count pixels that
    // differ from the known background. This is the process-test evidence that text reached the
    // window. Later frames skip the readback because the content itself is what matters.
    if (drawCount_ == 0) {
        int outputWidth = 0;
        int outputHeight = 0;
        if (!SDL_GetRenderOutputSize(renderer_, &outputWidth, &outputHeight)) {
            return core::unexpected(sdlFailure("query render output size"));
        }
        if (outputWidth > 0 && outputHeight > 0) {
            SDL_Surface* readback = SDL_RenderReadPixels(renderer_, nullptr);
            if (readback == nullptr) {
                return core::unexpected(sdlFailure("read back pixels"));
            }
            std::uint64_t hash = 1469598103934665603ULL;
            std::size_t nonBackground = 0;
            // Sample every other pixel on both axes: enough to prove ink reached the window while
            // keeping the one-time readback cheap.
            for (int y = 0; y < readback->h; y += 2) {
                for (int x = 0; x < readback->w; x += 2) {
                    std::uint8_t red = 0;
                    std::uint8_t green = 0;
                    std::uint8_t blue = 0;
                    std::uint8_t alpha = 0;
                    if (!SDL_ReadSurfacePixel(readback, x, y, &red, &green, &blue, &alpha)) {
                        SDL_DestroySurface(readback);
                        return core::unexpected(sdlFailure("sample readback pixel"));
                    }
                    if (red != 18U || green != 18U || blue != 24U) {
                        ++nonBackground;
                    }
                    const std::uint32_t pixel = static_cast<std::uint32_t>(red) |
                                                (static_cast<std::uint32_t>(green) << 8U) |
                                                (static_cast<std::uint32_t>(blue) << 16U);
                    hash = (hash ^ pixel) * 1099511628211ULL;
                }
            }
            lastNonBackgroundPixels_ = nonBackground;
            lastPixelHash_ = hash;
            lastPixelWidth_ = readback->w;
            lastPixelHeight_ = readback->h;
            SDL_DestroySurface(readback);
        }
    }

    if (!SDL_RenderPresent(renderer_)) {
        return core::unexpected(sdlFailure("present"));
    }
    lastAsciiBytes_ = text.ascii.size();
    lastGlyphCount_ = text.noResources ? static_cast<int>(noResourcesGlyphs.size()) : 0;
    ++drawCount_;
    return {};
}

} // namespace cuexis::player
