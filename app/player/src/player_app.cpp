#include "player_app.hpp"

#include "frame_diagnostics.hpp"
#include "player_assembly.hpp"
#include "player_control.hpp"
#include "player_execution.hpp"
#include "player_frame_selection.hpp"
#include "player_log.hpp"
#include "player_options.hpp"
#include "player_smoke.hpp"
#include "player_startup_shell.hpp"
#include "player_state_name.hpp"
#include "scripted_playback_trace.hpp"

#include <SDL3/SDL.h>

#include <cuexis/audio/audio_transport.hpp>
#include <cuexis/player_support/config_location.hpp>
#include <cuexis/render/render_scene.hpp>
#include <cuexis/version.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace cuexis::player {
namespace {

constexpr std::string_view defaultProjectDirectory = "stage1d_project";
constexpr std::string_view smokeTestProjectDirectory = "stage3_project";

// Startup is one long sequence that the user experiences as "nothing happens". The phases below
// are the units that already own the work, so a slow startup is attributable from the log alone:
// each mark reports the elapsed microseconds since the previous mark and the total since the
// first one. The clock starts when the Player has a logger, which is a few milliseconds after
// process start, so the totals are startup totals and not process-to-first-frame totals.
class StartupPhases final {
  public:
    explicit StartupPhases(PlayerLogger& logger) noexcept : logger_{logger}, last_{Clock::now()} {}

    void mark(std::string_view phase) {
        emit(phase, {});
    }

    // The first presented frame closes startup: it is the first moment content is on screen and the
    // first moment the frame loop can be compared with the frame budget. The draw summary is part
    // of the line because it names the size of the bundle that the timings above prepared.
    void markFirstFrame(const PlayerPresentedFrame& presented) {
        emit("first_frame_presented",
             " opaque " + std::to_string(presented.summary.opaque.size()) + " transparent " +
                 std::to_string(presented.summary.transparent.size()) + " render_us " +
                 std::to_string(static_cast<std::int64_t>(presented.renderMicroseconds)));
    }

  private:
    using Clock = std::chrono::steady_clock;

    [[nodiscard]] static auto microseconds(Clock::duration span) -> std::int64_t {
        return std::chrono::duration_cast<std::chrono::microseconds>(span).count();
    }

    void emit(std::string_view phase, const std::string& detail) {
        const auto now = Clock::now();
        logger_.info("player.startup_phase",
                     std::string{phase} + " elapsed_us " +
                         std::to_string(microseconds(now - last_)) + " total_us " +
                         std::to_string(microseconds(now - started_)) + detail);
        last_ = now;
    }

    PlayerLogger& logger_;
    Clock::time_point started_{Clock::now()};
    Clock::time_point last_;
};

// The still frame the window presents while the content prepares. It is deliberately dark: a
// bright flash would be more startling than the previous total absence of a window.
constexpr render::Color stillClearColor{0.06F, 0.06F, 0.08F, 1.0F};

// D-16: a normal launch without a source, and an explicit source that failed to load or prepare,
// both keep one closable window open until the user closes it (or F5 retries). Neither state needs
// a renderer: the visible state is the window title, so the shell creates the window without an
// OpenGL context and also works under the SDL dummy driver used by the process tests.
[[nodiscard]] auto playerWindowTitle(std::string_view suffix) -> std::string {
    std::string title{"Cuexis Player "};
    title += version::display;
    if (!suffix.empty()) {
        title += " - ";
        title += suffix;
    }
    return title;
}

// Keeps the title short enough for a window manager while still naming the real failure. The
// complete error keeps going to stderr and the structured log.
[[nodiscard]] auto shortStartupReason(const core::Error& error) -> std::string {
    std::string reason{error.message()};
    if (reason.empty())
        reason = std::string{error.code()};
    constexpr std::size_t limit = 96;
    if (reason.size() > limit) {
        std::size_t cut = limit;
        while (cut > 0 && (static_cast<unsigned char>(reason[cut]) & 0xC0U) == 0x80U)
            --cut;
        reason.resize(cut);
        reason += "...";
    }
    return reason;
}

[[nodiscard]] auto describeStartupError(const core::Error& error) -> std::string {
    std::string description{error.code()};
    description += ": ";
    description += error.message();
    for (const auto& context : error.context()) {
        description += " [";
        description += context.key;
        description += "=";
        description += context.value;
        description += "]";
    }
    if (const auto* cause = error.cause(); cause != nullptr) {
        description += "; caused by ";
        description += describeStartupError(*cause);
    }
    return description;
}

void reportStartupFailure(const core::Error& error, std::string_view phase, PlayerLogger& logger) {
    const auto detail = describeStartupError(error);
    logger.error("player.startup.failure", std::string{phase} + ": " + detail);
    std::cerr << "player.startup.failure: " << detail << '\n';
    std::cerr.flush();
}

// Test-only process automation for the startup shell. These variables exist only in Debug and
// candidate builds (CUEXIS_PLAYER_TEST_HOOKS); a Release production binary has the full D-16
// behavior but no automation input.
struct StartupTestHooks final {
    std::optional<std::uint32_t> autoCloseFrames;
    std::optional<std::uint32_t> autoReloadAfterFrames;
    std::uint32_t autoReloadCount{1};
    std::uint32_t failPrepareCount{0};
    std::optional<std::uint32_t> failRuntimeAfterFrames;
    std::optional<std::uint32_t> pressEscapeAfterFrames;
    std::optional<std::uint32_t> reloadAfterFrames;
    bool reloadRemoveSource{false};
    bool reloadInvalidCxc{false};
    bool quitAfterRecovery{false};
};

#if defined(CUEXIS_PLAYER_TEST_HOOKS)
[[nodiscard]] auto testEnvironmentValue(std::string_view name) -> std::optional<std::string> {
    const std::string key{name};
    std::vector<char> buffer(64);
    std::size_t length = 0;
    if (getenv_s(&length, buffer.data(), buffer.size(), key.c_str()) != 0 || length == 0)
        return std::nullopt;
    if (length > buffer.size()) {
        buffer.resize(length);
        if (getenv_s(&length, buffer.data(), buffer.size(), key.c_str()) != 0 || length == 0)
            return std::nullopt;
    }
    return std::string{buffer.data(), length - 1};
}

[[nodiscard]] auto testFrameLimit(std::string_view name) -> std::optional<std::uint32_t> {
    const auto text = testEnvironmentValue(name);
    if (!text)
        return std::nullopt;
    std::uint32_t value = 0;
    const auto parsed = std::from_chars(text->data(), text->data() + text->size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text->data() + text->size())
        return std::nullopt;
    return value;
}

[[nodiscard]] auto testFrameCount(std::string_view name, std::uint32_t fallback) -> std::uint32_t {
    return testFrameLimit(name).value_or(fallback);
}

[[nodiscard]] auto parseStartupTestHooks() -> StartupTestHooks {
    StartupTestHooks hooks;
    hooks.autoCloseFrames = testFrameLimit("CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES");
    hooks.autoReloadAfterFrames = testFrameLimit("CUEXIS_PLAYER_TEST_AUTORELOAD_FRAMES");
    hooks.autoReloadCount = testFrameCount("CUEXIS_PLAYER_TEST_AUTORELOAD_COUNT", 1);
    hooks.failPrepareCount = testFrameCount("CUEXIS_PLAYER_TEST_FAIL_PREPARE_COUNT", 0);
    hooks.failRuntimeAfterFrames = testFrameLimit("CUEXIS_PLAYER_TEST_FAIL_RUNTIME_AFTER_FRAMES");
    hooks.pressEscapeAfterFrames = testFrameLimit("CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES");
    hooks.reloadAfterFrames = testFrameLimit("CUEXIS_PLAYER_TEST_RELOAD_AFTER_FRAMES");
    hooks.reloadRemoveSource =
        testEnvironmentValue("CUEXIS_PLAYER_TEST_RELOAD_REMOVE_SOURCE").has_value();
    hooks.reloadInvalidCxc =
        testEnvironmentValue("CUEXIS_PLAYER_TEST_RELOAD_INVALID_CXC").has_value();
    hooks.quitAfterRecovery =
        testEnvironmentValue("CUEXIS_PLAYER_TEST_QUIT_AFTER_RECOVERY").has_value();
    return hooks;
}
#else
[[nodiscard]] auto parseStartupTestHooks() -> StartupTestHooks {
    return {};
}
#endif

// Renders a reason as ASCII for SDL_RenderDebugText: printable ASCII passes through, a multi-byte
// UTF-8 character collapses to one '?', a newline stays a line break.
[[nodiscard]] auto asciiStartupText(std::string_view text) -> std::string {
    std::string ascii;
    ascii.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        const auto character = static_cast<unsigned char>(text[index]);
        if (character == '\n') {
            ascii.push_back('\n');
        } else if (character >= 0x20 && character < 0x7F) {
            ascii.push_back(static_cast<char>(character));
        } else if (character >= 0xC0) {
            ascii.push_back('?');
            while (index + 1 < text.size() &&
                   (static_cast<unsigned char>(text[index + 1]) & 0xC0U) == 0x80U) {
                ++index;
            }
        }
    }
    return ascii;
}

// Draws at most this many ASCII lines in the shell; the full diagnostic stays on stderr.
[[nodiscard]] auto shellAsciiReason(std::string_view reason) -> std::string {
    auto ascii = asciiStartupText(reason);
    constexpr std::size_t limit = 120;
    if (ascii.size() > limit) {
        ascii.resize(limit);
        ascii += "...";
    }
    return ascii;
}

struct StartupShellResult final {
    enum class Kind : std::uint8_t { Quit, Reload };
    Kind kind{Kind::Quit};
};

// Survives the retry rounds of one error window: each shell run is a fresh loop, but the test
// automation budget and the frame counter are per window.
struct StartupShellBudget final {
    std::uint32_t reloadsLeft{1};
    std::uint32_t frames{0};
    bool escapeSent{false};
};

// Drains the shell window until the user closes it or asks for a retry. `empty` is the no-source
// window: F5 must not read or report anything there, so it only logs and keeps waiting.
[[nodiscard]] auto runStartupShell(PlayerSurface& surface, StartupShellRenderer* renderer,
                                   const StartupShellText& text, const StartupTestHooks& hooks,
                                   StartupShellBudget& budget, bool empty, SDL_WindowID keyWindowId,
                                   std::string_view logTag, PlayerLogger& logger)
    -> core::Result<StartupShellResult> {
    for (;;) {
        if (renderer != nullptr) {
            if (auto drawn = renderer->draw(text); !drawn) {
                return core::unexpected(std::move(drawn.error()));
            }
        }
        if (hooks.pressEscapeAfterFrames && !budget.escapeSent &&
            budget.frames + 1 >= *hooks.pressEscapeAfterFrames) {
            // A real SDL key-down: the surface maps it to Quit exactly like a user pressing Escape.
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.windowID = keyWindowId;
            event.key.scancode = SDL_SCANCODE_ESCAPE;
            event.key.key = SDLK_ESCAPE;
            event.key.down = true;
            if (!SDL_PushEvent(&event)) {
                logger.warn("player.startup.test_key",
                            std::string{"Could not push the Escape test event: "} + SDL_GetError());
            }
            budget.escapeSent = true;
        }
        auto input = surface.pollInput();
        if (!input) {
            return core::unexpected(std::move(input.error()));
        }
        if (input->quitRequested) {
            return StartupShellResult{};
        }
        bool reloadRequested = false;
        for (const auto action : input->actions) {
            if (action == PlayerInputAction::Quit) {
                return StartupShellResult{};
            }
            if (action != PlayerInputAction::Reload) {
                continue;
            }
            if (empty) {
                logger.info("player.startup.empty_reload_ignored",
                            "F5 in the no-source window keeps the session Empty");
            } else {
                reloadRequested = true;
            }
        }
        if (reloadRequested) {
            logger.info(std::string{logTag}, "Reload requested from the startup shell");
            return StartupShellResult{.kind = StartupShellResult::Kind::Reload};
        }
        ++budget.frames;
        if (hooks.autoReloadAfterFrames && budget.reloadsLeft > 0 &&
            budget.frames >= *hooks.autoReloadAfterFrames) {
            --budget.reloadsLeft;
            budget.frames = 0;
            if (empty) {
                logger.info("player.startup.empty_reload_ignored",
                            "Test automation sent F5 in the no-source window; the session stays "
                            "Empty");
            } else {
                logger.info(std::string{logTag}, "Test automation requested Reload");
                return StartupShellResult{.kind = StartupShellResult::Kind::Reload};
            }
        }
        if (hooks.autoCloseFrames && budget.frames >= *hooks.autoCloseFrames) {
            return StartupShellResult{};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
}

// Opt-in start-up order: create the window before the content is prepared. Off by default, because
// a recorded startup measurement describes the historical order and the two orders are not
// interchangeable evidence.
[[nodiscard]] auto windowFirstStartupRequested() -> bool {
    static const bool requested = [] {
        char buffer[2]{};
        std::size_t length = 0;
        if (getenv_s(&length, buffer, sizeof buffer, "CUEXIS_PLAYER_WINDOW_FIRST") != 0 ||
            length != 2) {
            return false;
        }
        return buffer[0] == '1';
    }();
    return requested;
}

} // namespace

auto run(int argumentCount, char** arguments, PlayerLogger& logger) -> core::Result<void> {
    auto optionsResult = parsePlayerOptions(argumentCount, arguments);
    if (!optionsResult) {
        return core::unexpected(std::move(optionsResult.error()));
    }
    auto options = std::move(*optionsResult);

    auto executableBase = playerExecutableBase();
    if (!executableBase) {
        return core::unexpected(std::move(executableBase.error()));
    }

    logger.info("player.startup",
                std::string{"Starting Cuexis Player "} + std::string{version::display});
#ifdef CUEXIS_EXPERIMENTAL_BUILD
    logger.info("player.build_flavor", "experimental");
#else
    logger.info("player.build_flavor", "production");
#endif

    const auto preferencesSchema =
        *executableBase / "assets" / "schemas" / "cuexis.player-preferences.v1.schema.json";
    const auto profileSchema =
        *executableBase / "assets" / "schemas" / "cuexis.audio-device-profile.v1.schema.json";
    std::filesystem::path configDirectory;
    if (options.smokeTest || options.audioSmokeTest) {
        configDirectory = std::filesystem::temp_directory_path() / "cuexis-player-smoke-config";
        std::error_code createError;
        std::filesystem::create_directories(configDirectory, createError);
        if (createError) {
            return core::unexpected(core::Error{"player.preferences.directory_unavailable",
                                                "The smoke config directory could not be created"});
        }
        std::filesystem::remove(player_support::preferencesFilePath(configDirectory), createError);
        auto profilePath = player_support::audioProfileFilePath(configDirectory, "system-default");
        if (profilePath) {
            std::filesystem::remove(*profilePath, createError);
        }
    } else {
        auto userDirectory = player_support::userConfigDirectory(
            player_support::captureConfigDirectoryEnvironment());
        if (!userDirectory) {
            return core::unexpected(std::move(userDirectory.error()));
        }
        configDirectory = std::move(*userDirectory);
    }
    auto appConfig =
        player_support::loadAppConfig(configDirectory, preferencesSchema, profileSchema);
    if (!appConfig) {
        return core::unexpected(std::move(appConfig.error()));
    }
    logger.info("player.config", std::string{"Profile "} + appConfig->profile.id + ", gain " +
                                     std::to_string(appConfig->app.requested.gain));

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (options.executionTestOnly) {
        // Realtime is the only legal candidate entry and it selects its own stack: the same
        // production window/runtime/surface/backend factories as the legacy path, then the
        // app-internal PlayerRealtimeOwner inside runRealtimePlayer. There is exactly one frame
        // loop for this run and exactly one owner; no device or loop is created twice.
        auto profile = readPlayerGameplay(options);
        if (!profile) {
            return core::unexpected(std::move(profile.error()));
        }
        std::vector<std::uint32_t> gameplayKeys;
        for (const auto& key : profile->keys) {
            gameplayKeys.push_back(key.scanCode);
        }

        auto runtime = createPlayerRuntime(logger);
        if (!runtime) {
            return core::unexpected(std::move(runtime.error()));
        }
        auto window = createPlayerWindow(*runtime, appConfig->app.requested);
        if (!window) {
            return core::unexpected(std::move(window.error()));
        }
        auto surface = makePlayerSurface(*window, std::move(gameplayKeys));
        auto backend = createPlayerBackend(*runtime, *window, appConfig->app.requested.vsync,
                                           options.shaderCacheDirectory, logger);
        if (!backend) {
            return core::unexpected(std::move(backend.error()));
        }
        std::optional<render_opengl::OpenGlBackend> backendHolder{std::move(*backend)};
        auto realtimeResult = runRealtimePlayer(
            options, *appConfig, logger,
            RealtimePlayerDevices{*runtime, *window, backendHolder, std::move(surface)});
        // Close order: the owner was closed inside runRealtimePlayer (including on errors); the
        // remaining backend closes before the window/runtime destructors. The worker may have
        // released it while waiting for the drawable to recover.
        if (backendHolder) {
            if (auto backendClosed = backendHolder->close(); !backendClosed) {
                if (realtimeResult) {
                    return core::unexpected(std::move(backendClosed.error()));
                }
                logger.warn("player.realtime.close",
                            std::string{"The backend close also failed: "} +
                                std::string{backendClosed.error().message()});
            }
        }
        return realtimeResult;
    }
#endif

    StartupTestHooks testHooks = parseStartupTestHooks();
    [[maybe_unused]] const auto pushPlayerKey = [](SDL_Scancode scanCode,
                                                   SDL_WindowID windowId) -> bool {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = windowId;
        event.key.scancode = scanCode;
        event.key.key = SDL_GetKeyFromScancode(scanCode, SDL_KMOD_NONE, false);
        event.key.down = true;
        return SDL_PushEvent(&event);
    };
    bool shellEvidenceLogged = false;
    const auto drawStartupShell = [&](StartupShellRenderer* renderer,
                                      const StartupShellText& text) -> core::Result<void> {
        if (renderer == nullptr) {
            return {};
        }
        if (auto drawn = renderer->draw(text); !drawn) {
            return drawn;
        }
        if (!shellEvidenceLogged) {
            shellEvidenceLogged = true;
            logger.info("player.startup.shell_drawn",
                        std::string{"ascii_bytes="} + std::to_string(renderer->lastAsciiBytes()) +
                            " draws=" + std::to_string(renderer->drawCount()));
            logger.info("player.startup.shell_pixels",
                        std::string{"non_background_pixels="} +
                            std::to_string(renderer->lastNonBackgroundPixels()) +
                            " hash=" + std::to_string(renderer->lastPixelHash()) +
                            " size=" + std::to_string(renderer->lastPixelWidth()) + "x" +
                            std::to_string(renderer->lastPixelHeight()));
        }
        return {};
    };

    const bool hasConfiguredSource = options.chartPath.has_value() ||
                                     options.projectPath.has_value() || options.cxcPath.has_value();
    if (!hasConfiguredSource) {
        if (options.smokeTest || options.audioSmokeTest) {
            // Smoke entry points keep their historical default sample; only a normal launch
            // without a source becomes Empty.
            auto pathResult = playerProjectDirectory(options.smokeTest ? smokeTestProjectDirectory
                                                                       : defaultProjectDirectory);
            if (!pathResult) {
                return core::unexpected(std::move(pathResult.error()));
            }
            options.projectPath = std::move(*pathResult);
        } else {
            // D-16: a normal launch without a source loads no content, starts no playback and
            // judges nothing. The shell draws the English "No source" state inside a closable
            // window; F5 keeps it Empty instead of reading a file or reporting an error.
            auto runtimeResult = createPlayerRuntime(logger);
            if (!runtimeResult) {
                return core::unexpected(std::move(runtimeResult.error()));
            }
            auto shellRuntime = std::move(*runtimeResult);
            StartupShellText shellText;
            shellText.title = playerWindowTitle("No source");
            shellText.ascii = "No source requested\nF5: stay empty    Esc: close";
            auto windowResult =
                createPlayerShellWindow(shellRuntime, appConfig->app.requested, shellText.title);
            if (!windowResult) {
                return core::unexpected(std::move(windowResult.error()));
            }
            auto shellWindow = std::move(*windowResult);
            auto shellRenderer = StartupShellRenderer::create(shellWindow);
            StartupShellRenderer* shellRendererPtr = nullptr;
            if (shellRenderer) {
                shellRendererPtr = shellRenderer->get();
            } else {
                logger.warn("player.startup.shell_renderer",
                            std::string{"The startup window renderer is unavailable: "} +
                                std::string{shellRenderer.error().message()});
            }
            auto shellSurface = makePlayerSurface(shellWindow);
            logger.info("player.startup.empty",
                        std::string{"No source requested; window title: "} + shellText.title);
            if (auto drawn = drawStartupShell(shellRendererPtr, shellText); !drawn) {
                return core::unexpected(std::move(drawn.error()));
            }
            StartupShellBudget emptyBudget{.reloadsLeft = testHooks.autoReloadCount, .frames = 0};
            const auto keyWindowId =
                SDL_GetWindowID(static_cast<SDL_Window*>(shellWindow.lease().nativeHandle()));
            auto closed =
                runStartupShell(*shellSurface, shellRendererPtr, shellText, testHooks, emptyBudget,
                                true, keyWindowId, "player.startup.empty_input", logger);
            if (!closed) {
                return core::unexpected(std::move(closed.error()));
            }
            logger.info("player.startup.empty_closed", "Empty window closed; nothing was loaded");
            return {};
        }
    }

    StartupPhases startup{logger};

    // The startup Load names its clock. The audio smoke test is defined against the audio clock, so
    // it selects CuexisAudio; otherwise an explicit --mode wins, and the default is the ChartClock
    // the controller would use anyway. Nothing is probed from a failed load.
    auto startupMode = playback::PlaybackMode::ChartClock;
    if (options.clock.has_value()) {
        switch (*options.clock) {
        case PlayerClockOption::Host:
            startupMode = playback::PlaybackMode::HostClock;
            break;
        case PlayerClockOption::Audio:
            startupMode = playback::PlaybackMode::CuexisAudio;
            break;
        case PlayerClockOption::Chart:
            startupMode = playback::PlaybackMode::ChartClock;
            break;
        }
    } else if (options.audioSmokeTest) {
        startupMode = playback::PlaybackMode::CuexisAudio;
    }

    // The CPU half of the startup Load normally runs before any device exists: no window, no GL
    // context, no audio device. Preparing there means a large bundle never holds a message-free
    // window on the desktop, and content that cannot be prepared fails before the first device is
    // created. The controller adopts the finished bundle once the presentation backend can accept
    // it.
    //
    // That order hides the whole cost inside one silent phase. Preparing the 40 000 entity chart
    // spends about two seconds of CPU before the process owns a window, so there is nothing on the
    // desktop to look at and nothing to close, and a user who started the wrong file can only kill
    // the process. The opt-in order below reverses the two steps: the runtime, the window, the
    // surface and the GL backend exist first and one still frame is presented, so the application
    // is visible from about 0.4 s. Prepare itself stays on this thread: a PlaybackSession owns the
    // thread that constructed it and terminates if a prepared bundle is destroyed anywhere else,
    // so the window cannot repaint while prepare runs. Reversing the order is still worth it, since
    // a visible loading window that honours a close request beats a process that owns no window at
    // all. The default order is unchanged, because every recorded startup number describes it.
    bool deviceFirst = windowFirstStartupRequested();
    std::optional<platform_sdl::SdlRuntime> runtimeHolder;
    std::optional<platform_sdl::SdlWindow> windowHolder;
    std::optional<render_opengl::OpenGlBackend> backendHolder;
    std::unique_ptr<PlayerSurface> surfaceHolder;
    std::vector<std::uint32_t> gameplayKeys;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<PlayerGameplayProfile> gameplayProfile;
#endif
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
    ScriptedPlaybackTrace measurementTrace;
#endif

    auto openDevices = [&]() -> core::Result<void> {
        auto runtimeResult = createPlayerRuntime(logger);
        if (!runtimeResult) {
            return core::unexpected(std::move(runtimeResult.error()));
        }
        runtimeHolder.emplace(std::move(*runtimeResult));
        auto windowResult = createPlayerWindow(*runtimeHolder, appConfig->app.requested);
        if (!windowResult) {
            return core::unexpected(std::move(windowResult.error()));
        }
        windowHolder.emplace(std::move(*windowResult));
        startup.mark("window_created");
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        if (options.gameplayConfiguration) {
            auto profile = readPlayerGameplay(options);
            if (!profile) {
                return core::unexpected(std::move(profile.error()));
            }
            for (const auto& key : profile->keys) {
                gameplayKeys.push_back(key.scanCode);
            }
            gameplayProfile = std::move(*profile);
        }
#endif
        surfaceHolder = makePlayerSurface(*windowHolder, std::move(gameplayKeys));
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
        if (measurementTrace.active()) {
            surfaceHolder = std::make_unique<ScriptedPlaybackSurface>(
                std::move(surfaceHolder),
                static_cast<SDL_Window*>(windowHolder->lease().nativeHandle()), measurementTrace);
        }
#endif
        auto backendResult =
            createPlayerBackend(*runtimeHolder, *windowHolder, appConfig->app.requested.vsync,
                                options.shaderCacheDirectory, logger);
        if (!backendResult) {
            return core::unexpected(std::move(backendResult.error()));
        }
        backendHolder.emplace(std::move(*backendResult));
        startup.mark("backend_created");
        return {};
    };

    if (deviceFirst) {
        if (auto opened = openDevices(); !opened) {
            return core::unexpected(std::move(opened.error()));
        }
        const auto size = surfaceHolder->drawableSize();
        const auto width = size ? static_cast<std::uint32_t>(std::max(size->width, 0)) : 0U;
        const auto height = size ? static_cast<std::uint32_t>(std::max(size->height, 0)) : 0U;
        if (auto presented = backendHolder->presentStartupClear(stillClearColor, width, height);
            !presented) {
            logger.warn("player.startup_still_frame",
                        std::string{"The startup still frame failed: "} +
                            std::string{presented.error().message()});
        }
        if (auto input = surfaceHolder->pollInput(); input && input->quitRequested) {
            logger.info("player.startup_close_requested",
                        "The window closed before the content began to prepare");
            return {};
        }
    }

    // The startup load resolves this exact source once. The locator keeps the first actually
    // resolved carrier and entry, so every later Reload reopens the same source instead of
    // re-resolving the configured path or the bootstrap.
    std::uint32_t prepareAttempts = 0;
    const auto prepareStartupContent = [&]() -> core::Result<PlayerLoadBundle> {
        ++prepareAttempts;
        if (testHooks.failPrepareCount > 0) {
            // Debug/candidate test-only failures: each attempt fails with its real attempt number,
            // so the error window text can be checked to show the current reason, not the first.
            --testHooks.failPrepareCount;
            return core::unexpected(
                core::Error{"player.test.injected_startup_failure",
                            std::string{"Injected startup prepare failure attempt "} +
                                std::to_string(prepareAttempts)});
        }
        auto resolved = openConfiguredPlaybackSource(options);
        if (!resolved) {
            return core::unexpected(std::move(resolved.error()));
        }
        auto locator = lockedPlaybackSourceLocator(options, *resolved);
        auto prepared = preparePlayerLoadBundle(std::move(*resolved), startupMode,
                                                appConfig->profile.outputCorrectionUs);
        if (!prepared) {
            return core::unexpected(std::move(prepared.error()).withContext("command", "load"));
        }
        // The startup aspect request is validated at the content stage, before any device exists:
        // an undeclared Exact ratio enters the same D-16 error window path as a failed Load, and a
        // later F5 retries against the reloaded content. Default/BestFit keep accepting the legacy
        // no-framing contents.
        if (auto selected = validateStartupFrameSelection(prepared->prepared, options); !selected) {
            return core::unexpected(std::move(selected.error()).withContext("command", "load"));
        }
        prepared->sourceLocator = std::move(locator);
        return std::move(*prepared);
    };

    auto startupLoad = prepareStartupContent();
    bool recoveredAtStartup = false;
    if (!startupLoad) {
        auto failure = std::move(startupLoad.error());
        reportStartupFailure(failure, "startup", logger);
        // D-16: an explicit source that fails to load or prepare keeps a closable window instead of
        // exiting before any state is visible. The window draws the short real reason, stderr and
        // the structured log carry the complete diagnostic. F5 retries the original startup
        // arguments and closing while the failure is unresolved exits non-zero.
        if (windowHolder) {
            // The opt-in window-first order already owns the only window this process may show.
            // Tear it down before the shell creates the error window.
            if (backendHolder) {
                if (auto closed = backendHolder->close(); !closed) {
                    logger.warn("player.startup.close_previous",
                                std::string{"The previous window backend did not close: "} +
                                    std::string{closed.error().message()});
                }
                backendHolder.reset();
            }
            windowHolder.reset();
            runtimeHolder.reset();
            deviceFirst = false;
        }
        {
            auto runtimeResult = createPlayerRuntime(logger);
            if (!runtimeResult) {
                return core::unexpected(std::move(runtimeResult.error()));
            }
            auto shellRuntime = std::move(*runtimeResult);
            StartupShellText shellText;
            shellText.title = playerWindowTitle(shortStartupReason(failure));
            shellText.ascii = "Startup failed\n" + shellAsciiReason(failure.message()) +
                              "\nF5: retry    Esc: close";
            auto windowResult =
                createPlayerShellWindow(shellRuntime, appConfig->app.requested, shellText.title);
            if (!windowResult) {
                return core::unexpected(std::move(windowResult.error()));
            }
            auto shellWindow = std::move(*windowResult);
            auto shellRenderer = StartupShellRenderer::create(shellWindow);
            StartupShellRenderer* shellRendererPtr = nullptr;
            if (shellRenderer) {
                shellRendererPtr = shellRenderer->get();
            } else {
                logger.warn("player.startup.shell_renderer",
                            std::string{"The startup window renderer is unavailable: "} +
                                std::string{shellRenderer.error().message()});
            }
            auto shellSurface = makePlayerSurface(shellWindow);
            logger.info("player.startup.failure_window",
                        std::string{"Window title: "} + shellText.title);
            if (auto drawn = drawStartupShell(shellRendererPtr, shellText); !drawn) {
                return core::unexpected(std::move(drawn.error()));
            }
            const auto keyWindowId =
                SDL_GetWindowID(static_cast<SDL_Window*>(shellWindow.lease().nativeHandle()));
            StartupShellBudget retryBudget{.reloadsLeft = testHooks.autoReloadCount, .frames = 0};
            for (;;) {
                auto decision = runStartupShell(*shellSurface, shellRendererPtr, shellText,
                                                testHooks, retryBudget, false, keyWindowId,
                                                "player.startup.failure_input", logger);
                if (!decision) {
                    return core::unexpected(std::move(decision.error()));
                }
                if (decision->kind == StartupShellResult::Kind::Quit) {
                    logger.info("player.startup.unrecovered_close",
                                "Window closed while the startup failure is still unresolved");
                    return core::unexpected(std::move(failure));
                }
                logger.info("player.startup.reload", "Retrying the startup source after F5");
                auto retried = prepareStartupContent();
                if (retried) {
                    startupLoad = std::move(*retried);
                    recoveredAtStartup = true;
                    logger.info("player.startup.recovered",
                                "Startup source recovered; entering the normal paused startup");
                    break;
                }
                failure = std::move(retried.error());
                reportStartupFailure(failure, "reload", logger);
                const auto reason = shellAsciiReason(failure.message());
                shellText.title = playerWindowTitle(shortStartupReason(failure));
                shellText.ascii = "Startup failed (" + std::to_string(prepareAttempts) +
                                  " attempts)\n" + reason + "\nF5: retry    Esc: close";
                if (auto drawn = drawStartupShell(shellRendererPtr, shellText); !drawn) {
                    return core::unexpected(std::move(drawn.error()));
                }
                logger.info("player.startup.shell_text_updated",
                            std::string{"attempt="} + std::to_string(prepareAttempts) +
                                " ascii_bytes=" + std::to_string(shellText.ascii.size()) +
                                " reason=" + reason);
            }
        }
    }
    startup.mark("content_resolved");
    startup.mark("content_prepared");

    if (!deviceFirst) {
        if (auto opened = openDevices(); !opened) {
            return core::unexpected(std::move(opened.error()));
        }
    } else if (auto input = surfaceHolder->pollInput(); input && input->quitRequested) {
        logger.info("player.startup_close_requested",
                    "The window closed while the content was preparing");
        return {};
    }

    audio::AudioClipStore audioStore;
    auto& window = *windowHolder;
    auto& backend = *backendHolder;
    // The backend has completed its last move, so the private laid-out bridge can bind this exact
    // instance for the ordinary frame loop.
    const auto layoutBinding = makePlayerFrameLayoutBinding(backend);
    auto surface = std::move(surfaceHolder);
    // The ordinary window waits through the worker-owned audio lifecycle and keeps draining real
    // window events on this thread. Smoke scripts retain the synchronous opener below.
    const bool synchronousAudio = options.smokeTest || options.audioSmokeTest;
    std::unique_ptr<PlayerWindowEventPump> waitingInput;
    if (!synchronousAudio) {
        waitingInput = std::make_unique<PlayerWindowEventPump>(*surface);
    }

    // The control layer owns the active bundle and drives every transaction. The assembly layer
    // only supplies the source, clip decoding, and the audio device opener.
    PlayerControlPorts ports;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    ports.gameplay = std::move(gameplayProfile);
#endif
    ports.makeSource = [&options]() { return openConfiguredPlaybackSource(options); };
    ports.sourceLocator = [&options](const playback::PlaybackSource& source) {
        return lockedPlaybackSourceLocator(options, source);
    };
    ports.openLockedSource = [&options](std::string_view locator) {
        return openConfiguredPlaybackSourceAt(options, locator);
    };
    ports.prepareClip = [](playback::PreparedPlayback& prepared, audio::AudioClipStore& store) {
        return preparePlayerAudioClip(prepared, store);
    };
    if (waitingInput) {
        ports.openAudio = makeWindowWaitingAudioOpener(
            makeWorkerAudioOpener(appConfig->profile, audioStore, logger,
                                  [&pump = *waitingInput] { pump.pumpWhileWaiting(); }),
            *waitingInput);
    } else {
        ports.openAudio = makePlayerAudioOpener(appConfig->profile, audioStore, logger);
    }
    PlayerController controller{backend,
                                audioStore,
                                appConfig->app.requested.gain,
                                appConfig->profile.outputCorrectionUs,
                                std::move(ports),
                                logger};
    if (waitingInput) {
        waitingInput->bindController(controller);
    }

    // The bundle prepared before the device existed becomes the active bundle. Only the part of the
    // Load transaction that needs a renderer, an audio device, and a published state runs here.
    bool quitBeforeFrameLoop = false;
    auto adopted = controller.adoptStartupLoad(std::move(*startupLoad), recoveredAtStartup);
    if (!adopted) {
        if (waitingInput && waitingInput->quitRequested()) {
            quitBeforeFrameLoop = true;
            logger.info("player.startup.quit_during_wait",
                        "Quit observed while opening the startup audio device");
        } else {
            return core::unexpected(std::move(adopted.error()));
        }
    } else if (waitingInput && waitingInput->quitRequested()) {
        quitBeforeFrameLoop = true;
    }
    if (!quitBeforeFrameLoop) {
        startup.mark("content_committed");
        if (auto recorded = logEffectiveWindow(
                window, appConfig->app.requested, appConfig->app.requested.vsync, controller.gain(),
                controller.audio() != nullptr, appConfig->profile.id, logger);
            !recorded) {
            return core::unexpected(std::move(recorded.error()));
        }
    }
    if (!quitBeforeFrameLoop) {
        if (recoveredAtStartup) {
            // An explicit Retry collected during F5 adoption stays with the normal window pump.
            logger.info("player.startup.recovered_paused",
                        std::string{"State id: "} +
                            std::to_string(static_cast<std::uint32_t>(controller.state())) +
                            ", chart time: 0");
            if (testHooks.quitAfterRecovery) {
                if (auto closed = backend.close(); !closed) {
                    return core::unexpected(std::move(closed.error()));
                }
                if (auto shut = controller.shutdown(); !shut) {
                    return core::unexpected(std::move(shut.error()));
                }
                logger.info("player.startup.recovered_closed",
                            "Test automation closed the recovered window");
                return {};
            }
        } else {
            // A Retry observed while the startup device waited becomes one ordinary Retry after the
            // adoption transaction has settled; it replaces the initial Play instead of
            // double-starting.
            const bool pendingRetry = waitingInput && waitingInput->beginPendingRetry();
            auto started = controller.apply(
                PlayerCommand{.kind = pendingRetry ? player_support::PlayerCommandKind::Retry
                                                   : player_support::PlayerCommandKind::Play});
            if (waitingInput && pendingRetry) {
                waitingInput->endRetryHandling();
                if (waitingInput->takeRetryRejection()) {
                    logger.warn("player.command",
                                "Input action rejected: player.command.transaction_in_progress");
                }
            }
            if (waitingInput && waitingInput->quitRequested()) {
                quitBeforeFrameLoop = true;
            } else if (!started) {
                return core::unexpected(std::move(started.error()));
            } else {
                startup.mark("transport_playing");
            }
        }
    }

    std::optional<PlayerSmokeBinding> smokeBinding;
    PlayerHooks hooks;
    if (options.smokeTest || options.audioSmokeTest) {
        smokeBinding.emplace(
            window, backend, logger, options.smokeTest, options.audioSmokeTest, controller,
            [&options]() { return openConfiguredPlaybackSource(options); },
            [](std::string_view directory) { return playerProjectDirectory(directory); });
        hooks = smokeBinding->hooks();
    }
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
    if (testHooks.failRuntimeAfterFrames) {
        auto inner = std::move(hooks.validatePresented);
        hooks.validatePresented =
            [inner = std::move(inner), limit = *testHooks.failRuntimeAfterFrames](
                const PlayerPresentedFrame& presented) mutable -> core::Result<void> {
            if (presented.renderedFrames >= limit) {
                return core::unexpected(
                    core::Error{"player.test.injected_runtime_failure",
                                "Injected runtime failure after a successful startup"});
            }
            if (inner) {
                return inner(presented);
            }
            return {};
        };
    }
    unsigned failurePages = 0;
    unsigned failureFrames = 0;
    if (testHooks.reloadAfterFrames) {
        const auto scenarioWindowId =
            SDL_GetWindowID(static_cast<SDL_Window*>(window.lease().nativeHandle()));
        const auto sourcePath = options.chartPath     ? *options.chartPath
                                : options.projectPath ? *options.projectPath
                                                      : *options.cxcPath;
        auto inner = std::move(hooks.validatePresented);
        hooks.validatePresented =
            [inner = std::move(inner), limit = *testHooks.reloadAfterFrames,
             removeSource = testHooks.reloadRemoveSource, sourcePath, primaryPushed = false,
             invalidCxc = testHooks.reloadInvalidCxc, &failurePages, pushPlayerKey,
             scenarioWindowId,
             &logger](const PlayerPresentedFrame& presented) mutable -> core::Result<void> {
            if (!primaryPushed && presented.renderedFrames >= limit) {
                primaryPushed = true;
                if (removeSource || invalidCxc) {
                    if (invalidCxc &&
                        (sourcePath.filename() != "rr-reload-test.cxc" ||
                         !std::filesystem::is_regular_file(sourcePath.string() + ".invalid")))
                        return core::unexpected(core::Error{"player.test.reload_scenario_failed",
                                                            "Expected the disposable test CXC"});
                    std::error_code renameError;
                    auto hidden = std::filesystem::path{sourcePath};
                    hidden += ".t15-hidden";
                    std::filesystem::rename(sourcePath, hidden, renameError);
                    if (!renameError && invalidCxc) {
                        auto invalid = sourcePath;
                        invalid += ".invalid";
                        std::filesystem::rename(invalid, sourcePath, renameError);
                    }
                    if (renameError) {
                        return core::unexpected(
                            core::Error{"player.test.reload_scenario_failed",
                                        "The test scenario could not hide the source"}
                                .withContext("detail", renameError.message()));
                    }
                }
                if (!pushPlayerKey(SDL_SCANCODE_F5, scenarioWindowId))
                    return core::unexpected(
                        core::Error{"player.test.reload_scenario_failed", SDL_GetError()});
            }
            if (invalidCxc && failurePages > 0) {
                if (failurePages != 2 ||
                    presented.controller.state() != player_support::PlayerAppState::Paused ||
                    presented.controller.lastRuntimeFrame().chartTimeMs != 0.0) {
                    return core::unexpected(core::Error{
                        "player.test.reload_scenario_failed",
                        "Expected two failed reloads and a paused first frame at zero"});
                }
                logger.info("player.reload.recovered", "state=paused positionMs=0");
                if (!pushPlayerKey(SDL_SCANCODE_ESCAPE, scenarioWindowId))
                    return core::unexpected(
                        core::Error{"player.test.reload_scenario_failed", SDL_GetError()});
            }
            if (inner) {
                return inner(presented);
            }
            return {};
        };
    }
#endif

    std::optional<FrameDiagnostics> frameDiagnostics;
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
    std::int64_t measuredRequest{}, measuredReady{};
    if (measurementTrace.active()) {
        const auto stamp = [] {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now().time_since_epoch())
                .count();
        };
        if (options.smokeTest || options.audioSmokeTest)
            return core::unexpected(
                core::Error{"player.measurement.mode", "Script and smoke cannot share a run"});
        hooks.beforeAudioService = [&, stamp](std::uint32_t) -> core::Result<void> {
            measuredRequest = stamp();
            return {};
        };
        hooks.beforeSubmit = [&, stamp](const playback::FrameSnapshot&,
                                        std::uint32_t) -> core::Result<void> {
            measuredReady = stamp();
            return {};
        };
        hooks.notePresented = [&](const PlayerPresentedFrame&) -> core::Result<void> {
            measurementTrace.firstPresent(controller.audio() != nullptr);
            measurementTrace.present(measuredRequest, measuredReady);
            if (auto* audio = controller.audio()) {
                const auto clock = audio->transport().snapshot();
                if (clock.sampleRate)
                    measurementTrace.audio(0, audio->transport().metrics().underrunCount);
                measurementTrace.transport(clock.source.positionMs,
                                           clock.source.state == audio::PlaybackState::Ended);
            }
            return {};
        };
    }
    const bool measuredHasAudio = controller.audio() != nullptr;
#endif
    // The first presented frame ends startup, and both the smoke binding and the measurement trace
    // already own notePresented, so the probe chains instead of replacing them.
    {
        std::function<core::Result<void>(const PlayerPresentedFrame&)> innerPresented;
        if (hooks.notePresented) {
            innerPresented = std::move(hooks.notePresented);
        }
        hooks.notePresented =
            [&startup, firstFrameSeen = false, innerPresented = std::move(innerPresented)](
                const PlayerPresentedFrame& presented) mutable -> core::Result<void> {
            if (!firstFrameSeen) {
                firstFrameSeen = true;
                startup.markFirstFrame(presented);
            }
            if (innerPresented) {
                return innerPresented(presented);
            }
            return {};
        };
    }
    if (options.frameStatsPrefix) {
        frameDiagnostics.emplace(*options.frameStatsPrefix);
    }

    PlayerFrameLoop loop{.controller = controller,
                         .renderer = backend,
                         .surface = *surface,
                         .smokeTest = options.smokeTest,
                         .audioSmokeTest = options.audioSmokeTest,
                         .debugAxes = options.debugAxes,
                         .showFps = options.showFps,
                         .diagnostics = frameDiagnostics ? &*frameDiagnostics : nullptr,
                         .layoutBinding = &layoutBinding,
                         .rotation = startupFrameRotation(options),
                         .framingRequest = startupFramingRequest(options),
                         .hooks = std::move(hooks),
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
                         .measurementTrace = &measurementTrace,
#endif
                         .logger = logger};
    ReloadFailurePage failurePage;
    loop.presentReloadFailure = [&](std::string_view code, PlayerDrawableSize size,
                                    bool first) -> core::Result<void> {
        if (auto drawn = failurePage.draw(backend, code, size, first, logger); !drawn)
            return drawn;
#if defined(CUEXIS_PLAYER_TEST_HOOKS)
        if (testHooks.reloadAfterFrames &&
            (testHooks.reloadRemoveSource || testHooks.reloadInvalidCxc)) {
            if (first) {
                ++failurePages;
                failureFrames = 0;
            }
            // Give the failed loop time to redraw. An ordinary frame here would expose the old
            // chart.
            if (++failureFrames != testHooks.autoReloadAfterFrames.value_or(3))
                return {};
            if (testHooks.reloadInvalidCxc && failurePages == 2 && options.cxcPath) {
                auto hidden = *options.cxcPath;
                hidden += ".t15-hidden";
                auto invalid = *options.cxcPath;
                invalid += ".invalid";
                std::error_code error;
                std::filesystem::rename(*options.cxcPath, invalid, error);
                if (!error)
                    std::filesystem::rename(hidden, *options.cxcPath, error);
                if (error)
                    return core::unexpected(
                        core::Error{"player.test.reload_scenario_failed", error.message()});
            }
            const auto key = testHooks.reloadInvalidCxc && failurePages <= 2 ? SDL_SCANCODE_F5
                                                                             : SDL_SCANCODE_ESCAPE;
            if (!pushPlayerKey(
                    key, SDL_GetWindowID(static_cast<SDL_Window*>(window.lease().nativeHandle()))))
                return core::unexpected(
                    core::Error{"player.test.reload_scenario_failed", SDL_GetError()});
        }
#endif
        return {};
    };
    loop.inputPump = waitingInput.get();
    if (!quitBeforeFrameLoop) {
        if (auto ran = runPlayerFrameLoop(loop); !ran) {
            return core::unexpected(std::move(ran.error()));
        }
    }
    // Shutdown resets the controller to Empty. Preserve the actual exit predicate across cleanup.
    const bool unresolvedFailure = controller.state() == player_support::PlayerAppState::Failed;

    if (auto* audio = controller.audio(); audio != nullptr) {
        const auto finalClock = audio->transport().snapshot();
        const auto finalMetrics = audio->transport().metrics();
        logger.info(
            "player.audio",
            std::string{"Final state: "} + std::string{playbackStateName(finalClock.source.state)} +
                ", queue: " + std::to_string(finalMetrics.queuedFrames) +
                " frames, discontinuity: " + std::to_string(finalClock.source.discontinuityId) +
                ", underruns: " + std::to_string(finalMetrics.underrunCount));
    }
    if (frameDiagnostics) {
        if (auto exported = frameDiagnostics->exportArtifacts(controller.mode()); !exported) {
            return core::unexpected(std::move(exported.error()));
        }
        logger.info("player.frame_stats",
                    std::string{"Exported frame rows: "} +
                        std::to_string(frameDiagnostics->capturedFrameRows()) + ", audio rows: " +
                        std::to_string(frameDiagnostics->capturedAudioRows()) + ", dropped: " +
                        std::to_string(frameDiagnostics->droppedFrameRows() +
                                       frameDiagnostics->droppedAudioRows()));
    }

    if (auto closed = backend.close(); !closed) {
        return core::unexpected(std::move(closed.error()));
    }
    if (auto shut = controller.shutdown(); !shut) {
        return core::unexpected(std::move(shut.error()));
    }
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
    measurementTrace.finish(measuredHasAudio, true, false);
#endif
    if (unresolvedFailure) {
        return core::unexpected(core::Error{"player.session.failure_unresolved",
                                            "Closing with an unresolved playback failure"});
    }
    return {};
}

} // namespace cuexis::player
