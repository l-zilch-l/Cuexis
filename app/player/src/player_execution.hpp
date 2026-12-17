#pragma once
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include "../../execution_host/audio_worker.hpp"
#include "player_assembly.hpp"
#include "player_log.hpp"
#include "player_options.hpp"
#include <cuexis/player_support/resolved_config.hpp>

#include <memory>
#include <optional>

namespace cuexis::player {
[[nodiscard]] auto makeExecutionAudioFactory(const player_support::AudioDeviceProfile&, float gain)
    -> playback::detail::AudioWorker::DeviceFactory;

// Devices already opened by the production window path (player_app.cpp): runtime, window,
// backend and surface are supplied by T-15 so the realtime owner and the legacy controller share
// one window/device stack and one input loop. The backend stays open on return; the caller closes
// it after this function returns, i.e. after the owner's close.
struct RealtimePlayerDevices final {
    platform_sdl::SdlRuntime& runtime;
    platform_sdl::SdlWindow& window;
    std::optional<render_opengl::OpenGlBackend>& backend;
    std::unique_ptr<PlayerSurface> surface;
};

// Runs the candidate-only realtime session: owner start, frame loop, Stop/Quit routing,
// owner close. Requires --execution-test-only and the explicit testOnly rpa.v1 gameplay config.
[[nodiscard]] auto runRealtimePlayer(const PlayerOptions&, const player_support::AppConfigLoad&,
                                     PlayerLogger&, RealtimePlayerDevices) -> core::Result<void>;
} // namespace cuexis::player

#endif
