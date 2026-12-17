#pragma once

// SDL, OpenGL, and AudioSDL factories for the reference Player.

#include "../../execution_host/frame_layout_binding.hpp"
#include "player_audio_seat.hpp"
#include "player_log.hpp"
#include "player_surface.hpp"

#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/audio_sdl/sdl_audio.hpp>
#include <cuexis/platform_sdl/sdl_runtime.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/player_support/resolved_config.hpp>
#include <cuexis/render_opengl/open_gl_backend.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>

namespace cuexis::player {

[[nodiscard]] auto playerExecutableBase() -> core::Result<std::filesystem::path>;

[[nodiscard]] auto playerProjectDirectory(std::string_view directory)
    -> core::Result<std::filesystem::path>;

[[nodiscard]] auto preparePlayerAudioClip(playback::PreparedPlayback& prepared,
                                          audio::AudioClipStore& store)
    -> core::Result<audio::AudioClipHandle>;

// Builds the device opener the control layer uses while activating a content transaction. The
// returned closure owns device creation; the seat it returns owns the SDL subsystem and transport.
[[nodiscard]] auto makePlayerAudioOpener(const player_support::AudioDeviceProfile& profile,
                                         audio::AudioClipStore& store, PlayerLogger& logger)
    -> PlayerAudioOpener;

// Builds an opener whose seats run device creation, transport operations, and release on a
// dedicated AudioWorker. The clip is leased from `store` on the caller thread and copied into the
// worker's own store. pumpWhileWaiting is called on the caller thread roughly every 1-5 ms while a
// worker command is pending; it must not re-enter the controller.
[[nodiscard]] auto makeWorkerAudioOpener(const player_support::AudioDeviceProfile& profile,
                                         audio::AudioClipStore& store, PlayerLogger& logger,
                                         std::function<void()> pumpWhileWaiting)
    -> PlayerAudioOpener;

[[nodiscard]] auto createPlayerRuntime(PlayerLogger& logger)
    -> core::Result<platform_sdl::SdlRuntime>;

[[nodiscard]] auto createPlayerWindow(platform_sdl::SdlRuntime& runtime,
                                      const player_support::UserPreferences& requested)
    -> core::Result<platform_sdl::SdlWindow>;

// Creates the closable D-16 state window: no source, or a startup failure that can still retry.
// It has no OpenGL context and no renderer, because the visible state is its title; this also lets
// the process tests drive it under the SDL dummy video driver.
[[nodiscard]] auto createPlayerShellWindow(platform_sdl::SdlRuntime& runtime,
                                           const player_support::UserPreferences& requested,
                                           std::string_view title)
    -> core::Result<platform_sdl::SdlWindow>;

[[nodiscard]] auto
createPlayerBackend(platform_sdl::SdlRuntime& runtime, platform_sdl::SdlWindow& window, bool vsync,
                    const std::optional<std::filesystem::path>& shaderCache, PlayerLogger& logger)
    -> core::Result<render_opengl::OpenGlBackend>;

// Creates the private frame-layout bridge on the final backend instance. The returned binding
// stores the same renderer and an opaque pointer to that backend; it must not outlive it.
[[nodiscard]] auto makePlayerFrameLayoutBinding(render_opengl::OpenGlBackend& backend)
    -> playback::detail::FrameLayoutRendererBinding;

// Records the settings the subsystems actually reached. `requestedVsync` is named as a request
// because the swap interval cannot be read back; every other field is read from live state.
[[nodiscard]] auto logEffectiveWindow(platform_sdl::SdlWindow& window,
                                      const player_support::UserPreferences& requested,
                                      bool requestedVsync, double appliedGain, bool audioDeviceOpen,
                                      std::string_view profileId, PlayerLogger& logger)
    -> core::Result<void>;

[[nodiscard]] auto makePlayerSurface(platform_sdl::SdlWindow& window,
                                     std::vector<std::uint32_t> gameplayKeys = {})
    -> std::unique_ptr<PlayerSurface>;

} // namespace cuexis::player
