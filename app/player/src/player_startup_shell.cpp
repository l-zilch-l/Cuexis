#include "player_startup_shell.hpp"

#include "player_log.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace cuexis::player {
namespace {

[[nodiscard]] auto asciiLines(std::string_view text) -> std::size_t {
    return 1 + static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
}

[[nodiscard]] auto sdlFailure(std::string_view operation) -> core::Error {
    return core::Error{"player.startup.shell_draw_failed",
                       std::string{"The startup window could not draw: "} + std::string{operation}}
        .withContext("sdl_error", SDL_GetError());
}

constexpr char reloadKeys[] = "F5: retry    Esc: close";

auto makeReloadFailureScene(std::string_view message, int width, int height)
    -> core::Result<render::RenderScene> {
    constexpr int cell = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
    constexpr int columns = 32;
    constexpr int rows = 9;
    constexpr int w = columns * cell;
    constexpr int h = rows * cell;
    const auto failure = [] {
        return core::Error{"player.reload.text_failed", "Could not draw the reload error page"}
            .withContext("sdl_error", SDL_GetError());
    };
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> mask{
        SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface};
    if (!mask)
        return core::unexpected(failure());
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> painter{
        SDL_CreateSoftwareRenderer(mask.get()), SDL_DestroyRenderer};
    if (!painter || !SDL_SetRenderDrawColor(painter.get(), 0, 0, 0, 255) ||
        !SDL_RenderClear(painter.get()) ||
        !SDL_SetRenderDrawColor(painter.get(), 255, 255, 255, 255))
        return core::unexpected(failure());
    const auto line = [&](int row, const std::string& text) {
        const int left = (w - static_cast<int>(text.size()) * cell) / 2;
        return SDL_RenderDebugText(painter.get(), static_cast<float>(left),
                                   static_cast<float>(row * cell), text.c_str());
    };
    if (!line(0, std::string{message}) || !line(3, "Check the file and try again.") ||
        !line(6, reloadKeys) || !SDL_RenderPresent(painter.get()))
        return core::unexpected(failure());

    render::RenderScene scene;
    const int scale = std::clamp(std::min(width / (w + 32), height / (h + 32)), 1, 6);
    const int left = (width - w * scale) / 2;
    const int top = (height - 7 * cell * scale) / 2;
    const auto point = [&](int x, int y) {
        return core::Vec3{
            2.0F * static_cast<float>(left + x * scale) / static_cast<float>(width) - 1.0F,
            1.0F - 2.0F * (static_cast<float>(top + y) + 0.5F) / static_cast<float>(height), 0.0F};
    };
    for (int y = 0; y < h; ++y) {
        const auto color = y < cell       ? render::Color{1.0F, 0.53F, 0.42F, 1.0F}
                           : y < 6 * cell ? render::Color{0.9F, 0.91F, 0.96F, 1.0F}
                                          : render::Color{0.44F, 0.87F, 1.0F, 1.0F};
        int start = -1;
        for (int x = 0; x <= w; ++x) {
            Uint8 ink = 0;
            if (x < w && !SDL_ReadSurfacePixel(mask.get(), x, y, &ink, nullptr, nullptr, nullptr))
                return core::unexpected(failure());
            if (ink && start < 0)
                start = x;
            if (!ink && start >= 0) {
                for (int stroke = 0; stroke < scale; ++stroke) {
                    const int row = y * scale + stroke;
                    if (auto added = scene.addDebugLine(point(start, row), point(x, row), color);
                        !added)
                        return core::unexpected(std::move(added.error()));
                }
                start = -1;
            }
        }
    }
    return scene;
}

} // namespace

// Preserve the active cache for recovery, but never submit any of its chart objects here.
auto ReloadFailurePage::draw(presentation_renderer::IPresentationRenderer& renderer,
                             std::string_view code, PlayerDrawableSize size, bool first,
                             PlayerLogger& logger) -> core::Result<void> {
    const auto width = static_cast<std::uint32_t>(size.width);
    const auto height = static_cast<std::uint32_t>(size.height);
    const std::string_view message =
        code == "playback.source.cxc_invalid" ? "Invalid CXC package" : "Reload failed";
    if (first || width != frame_.viewportWidth || height != frame_.viewportHeight) {
        auto scene = makeReloadFailureScene(message, size.width, size.height);
        if (!scene)
            return core::unexpected(std::move(scene.error()));
        scene_ = std::move(*scene);
        frame_.viewportWidth = width;
        frame_.viewportHeight = height;
        frame_.camera.active = true;
        for (const int i : {0, 5, 10, 15}) {
            frame_.camera.viewMatrix[i] = 1.0F;
            frame_.camera.projectionMatrix[i] = 1.0F;
        }
        if (auto resized = renderer.resize(width, height); !resized)
            return resized;
    }
    auto submitted = renderer.submit(frame_, &scene_);
    if (!submitted)
        return core::unexpected(std::move(submitted.error()));
    if (auto shown = renderer.present(); !shown)
        return shown;
    if (first) {
        logger.info("player.reload.error_page",
                    std::string{"message="} + std::string{message} + " " + reloadKeys +
                        " commands=" + std::to_string(submitted->debugCommandCount));
    }
    return {};
}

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
    int cursorY = std::max((logicalHeight - (lineCount * lineHeight)) / 2, 4);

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
    ++drawCount_;
    return {};
}

} // namespace cuexis::player
