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
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using cuexis::player::isPlayerQuitCancellation;
using cuexis::player::makePlayerSurface;
using cuexis::player::makeWindowWaitingAudioOpener;
using cuexis::player::PlayerAudioOpener;
using cuexis::player::PlayerAudioSeat;
using cuexis::player::PlayerCommand;
using cuexis::player::playerCommandForInput;
using cuexis::player::PlayerController;
using cuexis::player::PlayerControlPorts;
using cuexis::player::PlayerFrameLoop;
using cuexis::player::PlayerInputAction;
using cuexis::player::playerInputActionName;
using cuexis::player::PlayerLogger;
using cuexis::player::PlayerSurface;
using cuexis::player::PlayerWindowEventPump;
using cuexis::player::runPlayerFrameLoop;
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

    void pushWindowClose() const {
        SDL_Event event{};
        event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        event.window.windowID = windowId_;
        REQUIRE(SDL_PushEvent(&event));
    }

    void pushFocusLost() const {
        SDL_Event event{};
        event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
        event.window.windowID = windowId_;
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

// A transport decorator whose service/recheck wait can run the same main-thread pump a worker
// facade invokes. It lets the frame loop exercises observe Quit at the real wait return point.
class HookedWaitingTransport final : public cuexis::audio::IAudioTransport {
  public:
    HookedWaitingTransport(FakeAudioTransport& inner, std::function<void()> onService)
        : inner_(inner), onService_(std::move(onService)) {}

    [[nodiscard]] auto load(cuexis::audio::AudioClipHandle handle)
        -> cuexis::core::Result<void> override {
        return inner_.load(handle);
    }
    [[nodiscard]] auto play() -> cuexis::core::Result<void> override {
        return inner_.play();
    }
    [[nodiscard]] auto pause() -> cuexis::core::Result<void> override {
        return inner_.pause();
    }
    [[nodiscard]] auto stop() -> cuexis::core::Result<void> override {
        return inner_.stop();
    }
    [[nodiscard]] auto seekMs(double positionMs) -> cuexis::core::Result<void> override {
        return inner_.seekMs(positionMs);
    }
    [[nodiscard]] auto unload() -> cuexis::core::Result<void> override {
        return inner_.unload();
    }
    [[nodiscard]] auto service() -> cuexis::core::Result<void> override {
        if (onService_) {
            onService_();
        }
        return inner_.service();
    }
    [[nodiscard]] auto snapshot() const noexcept -> cuexis::audio::AudioClockSnapshot override {
        return inner_.snapshot();
    }
    [[nodiscard]] auto metrics() const noexcept -> cuexis::audio::AudioMetricsSnapshot override {
        return inner_.metrics();
    }
    [[nodiscard]] auto effectiveSettings() const noexcept
        -> cuexis::audio::EffectiveAudioSettings override {
        return inner_.effectiveSettings();
    }

  private:
    FakeAudioTransport& inner_;
    std::function<void()> onService_;
};

class HookedWaitingSeat final : public PlayerAudioSeat {
  public:
    HookedWaitingSeat(AudioClipStore& store, AudioProbe& probe, std::function<void()> onService,
                      std::function<void()> onRecheck)
        : transport_(store), exposed_(transport_, std::move(onService)), probe_(probe),
          onRecheck_(std::move(onRecheck)) {
        probe_.transport = &transport_;
    }

    [[nodiscard]] auto transport() -> cuexis::audio::IAudioTransport& override {
        return exposed_;
    }
    [[nodiscard]] auto recheckBoundDevice() -> cuexis::core::Result<void> override {
        if (onRecheck_) {
            onRecheck_();
        }
        return {};
    }
    [[nodiscard]] auto prepareReplacement(cuexis::audio::AudioClipHandle handle, double positionMs)
        -> cuexis::core::Result<void> override {
        ++probe_.prepareReplacementCalls;
        probe_.lastStagedPositionMs = positionMs;
        if (probe_.failPrepareReplacement) {
            return cuexis::core::unexpected(
                cuexis::core::Error{"test.audio.replacement_prepare_failed",
                                    "Injected replacement preparation failure"});
        }
        return transport_.prepareReplacement(handle, positionMs);
    }
    [[nodiscard]] auto activateReplacement() -> cuexis::core::Result<void> override {
        ++probe_.activateReplacementCalls;
        if (probe_.failActivateReplacement) {
            return cuexis::core::unexpected(
                cuexis::core::Error{"test.audio.replacement_activate_failed",
                                    "Injected replacement activation failure"});
        }
        return transport_.activateReplacement();
    }
    [[nodiscard]] auto applyGain(float requestedGain) -> cuexis::core::Result<void> override {
        probe_.lastGain = static_cast<double>(requestedGain);
        return {};
    }
    [[nodiscard]] auto unload() -> cuexis::core::Result<void> override {
        ++probe_.unloadCalls;
        return transport_.unload();
    }

  private:
    FakeAudioTransport transport_;
    HookedWaitingTransport exposed_;
    AudioProbe& probe_;
    std::function<void()> onRecheck_;
};

// A controller whose audio opener is wrapped by the production window-wait guard. The test drives
// the pump callback from inside the opener, exactly where the worker facade invokes it on the main
// thread while a device request is outstanding.
class WaitingAudioHarness final {
  public:
    explicit WaitingAudioHarness(PlayerWindowEventPump& pump) {
        auto created = PlayerLogger::create("cuexis_rr_player_commands_waiting");
        REQUIRE(created.has_value());
        logger = std::move(*created);

        PlayerControlPorts ports;
        ports.makeSource = []() -> cuexis::core::Result<cuexis::playback::PlaybackSource> {
            return projectSource(audioProject);
        };
        ports.sourceLocator = [](const cuexis::playback::PlaybackSource&) -> std::string {
            return std::string{audioProject};
        };
        ports.openLockedSource =
            [](std::string_view) -> cuexis::core::Result<cuexis::playback::PlaybackSource> {
            return projectSource(audioProject);
        };
        ports.prepareClip = [](cuexis::playback::PreparedPlayback&,
                               cuexis::audio::AudioClipStore& target)
            -> cuexis::core::Result<cuexis::audio::AudioClipHandle> {
            auto clip = silentClip();
            if (!clip) {
                return cuexis::core::unexpected(std::move(clip.error()));
            }
            return target.registerClip(std::move(*clip));
        };
        PlayerAudioOpener raw =
            [this](
                const std::optional<cuexis::audio::AudioClipHandle>& clip, double requestedGain,
                double startPositionMs) -> cuexis::core::Result<std::unique_ptr<PlayerAudioSeat>> {
            ++audio.openCalls;
            audio.lastGain = requestedGain;
            audio.lastStartPositionMs = startPositionMs;
            if (onOpenAudio) {
                onOpenAudio();
            }
            if (failNextOpen) {
                failNextOpen = false;
                return cuexis::core::unexpected(cuexis::core::Error{
                    "test.audio.waiting_open_failed", "Injected waiting audio open failure"});
            }
            if (!clip.has_value()) {
                return std::unique_ptr<PlayerAudioSeat>{};
            }
            std::unique_ptr<PlayerAudioSeat> seat;
            if (onService || onRecheck) {
                seat = std::make_unique<HookedWaitingSeat>(store, audio, onService, onRecheck);
            } else {
                seat = std::make_unique<FakeSeat>(store, audio);
            }
            if (auto loaded = audio.transport->load(*clip); !loaded) {
                return cuexis::core::unexpected(std::move(loaded.error()));
            }
            if (startPositionMs > 0.0) {
                if (auto sought = audio.transport->seekMs(startPositionMs); !sought) {
                    return cuexis::core::unexpected(std::move(sought.error()));
                }
            }
            return seat;
        };
        ports.openAudio = makeWindowWaitingAudioOpener(std::move(raw), pump);
        controller.emplace(renderer, store, 1.0, 0, std::move(ports), *logger);
        pump.bindController(*controller);
    }

    [[nodiscard]] auto loadAudio() -> cuexis::core::Result<void> {
        return controller->apply(PlayerCommand{
            .kind = PlayerCommandKind::Load, .mode = cuexis::playback::PlaybackMode::CuexisAudio});
    }

    [[nodiscard]] auto play() -> cuexis::core::Result<void> {
        return controller->apply(PlayerCommand{.kind = PlayerCommandKind::Play});
    }

    [[nodiscard]] auto failCurrentDeviceForRetry() -> cuexis::core::Result<void> {
        if (audio.transport == nullptr) {
            return cuexis::core::unexpected(cuexis::core::Error{"test.audio.missing_transport",
                                                                "No audio transport was opened"});
        }
        if (auto paused = audio.transport->pause(); !paused) {
            return cuexis::core::unexpected(std::move(paused.error()));
        }
        audio.transport->failNextService();
        if (auto played = audio.transport->play(); !played) {
            if (played.error().code() == "audio.fake.service_failed") {
                return {};
            }
            return cuexis::core::unexpected(std::move(played.error()));
        }
        return cuexis::core::unexpected(cuexis::core::Error{
            "test.audio.failure_not_observed", "Injected device failure did not surface"});
    }

    TestPresentationRenderer renderer;
    AudioClipStore store;
    AudioProbe audio;
    std::unique_ptr<PlayerLogger> logger;
    std::function<void()> onOpenAudio;
    std::function<void()> onService;
    std::function<void()> onRecheck;
    bool failNextOpen{};
    std::optional<PlayerController> controller;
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

    SECTION("quit in the same SDL batch as Retry prevents device reopen") {
        Fixture fixture;
        REQUIRE(fixture.loadAudio(audioProject));
        REQUIRE(fixture.play());
        REQUIRE(fixture.audio.transport != nullptr);
        REQUIRE(fixture.audio.transport->pause());
        fixture.audio.transport->failNextService();
        REQUIRE_FALSE(fixture.audio.transport->play());
        REQUIRE(fixture.audio.transport->snapshot().source.state ==
                cuexis::audio::PlaybackState::Error);
        const auto opensBefore = fixture.audio.openCalls;
        const auto runBefore = fixture.controller->runEpoch();

        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        harness.pushKey(SDL_SCANCODE_R, true);
        SECTION("Escape follows R") {
            harness.pushKey(SDL_SCANCODE_ESCAPE, true);
        }
        SECTION("window close follows R") {
            harness.pushWindowClose();
        }

        cuexis::player::PlayerFrameLoop loop{.controller = *fixture.controller,
                                             .renderer = fixture.renderer,
                                             .surface = *surface,
                                             .hooks = {},
                                             .logger = *fixture.logger};
        loop.hooks.beforeAudioService = [](std::uint32_t) -> cuexis::core::Result<void> {
            return cuexis::core::unexpected(cuexis::core::Error{
                "test.unexpected_frame", "Quit should exit before audio service"});
        };
        REQUIRE(runPlayerFrameLoop(loop));
        CHECK(fixture.audio.openCalls == opensBefore);
        CHECK(fixture.controller->runEpoch() == runBefore);
    }

    SECTION("waiting pump keeps focus, drops old edges behind Retry, and lets Quit win") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface({static_cast<std::uint32_t>(SDL_SCANCODE_H)});
        PlayerWindowEventPump pump(*surface);

        // Outside a transaction ordinary events and focus stay queued for the next frame poll.
        harness.pushKey(SDL_SCANCODE_H, true);
        harness.pushKey(SDL_SCANCODE_H, false);
        harness.pushFocusLost();
        pump.pumpWhileWaiting();
        auto buffered = pump.pollInput();
        REQUIRE(buffered.has_value());
        CHECK(buffered->focusLost);
        REQUIRE(buffered->keys.size() == 2);
        CHECK(buffered->keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_H));
        CHECK(buffered->keys[0].pressed);
        CHECK_FALSE(buffered->keys[1].pressed);
        CHECK(buffered->actions.empty());

        // Once the wait requests Retry, earlier Stop/F5/Space/key edges from the old run are
        // discarded; only focus remains queued for the existing focus policy. Repeated R presses
        // coalesce into one intent.
        harness.pushKey(SDL_SCANCODE_H, true);
        harness.pushKey(SDL_SCANCODE_S, true);
        harness.pushKey(SDL_SCANCODE_F5, true);
        harness.pushKey(SDL_SCANCODE_SPACE, true);
        harness.pushFocusLost();
        harness.pushKey(SDL_SCANCODE_R, true);
        harness.pushKey(SDL_SCANCODE_R, true);
        pump.pumpWhileWaiting();
        REQUIRE(pump.beginPendingRetry());
        CHECK_FALSE(pump.beginPendingRetry());
        auto afterRetry = pump.pollInput();
        REQUIRE(afterRetry.has_value());
        CHECK(afterRetry->focusLost);
        CHECK(afterRetry->actions.empty());
        CHECK(afterRetry->keys.empty());

        // A Retry observed while the first Retry is being handled is rejected, not queued.
        harness.pushKey(SDL_SCANCODE_R, true);
        pump.pumpWhileWaiting();
        CHECK(pump.takeRetryRejection());
        CHECK_FALSE(pump.beginPendingRetry());
        CHECK_FALSE(pump.takeRetryRejection());
        pump.endRetryHandling();

        harness.pushKey(SDL_SCANCODE_R, true);
        harness.pushKey(SDL_SCANCODE_ESCAPE, true);
        pump.pumpWhileWaiting();
        CHECK(pump.quitRequested());
        CHECK_FALSE(pump.beginPendingRetry());
    }

    SECTION("waiting Load coalesces repeated Retry into one post-wait Retry") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);

        bool injected = false;
        fixture.onOpenAudio = [&] {
            if (injected) {
                return;
            }
            injected = true;
            harness.pushKey(SDL_SCANCODE_R, true);
            harness.pushKey(SDL_SCANCODE_R, true);
            pump.pumpWhileWaiting();
        };
        REQUIRE(fixture.loadAudio());
        const auto opensAfterLoad = fixture.audio.openCalls;
        const auto epochAfterLoad = fixture.controller->runEpoch();
        // Leave Quit for the loop after the one coalesced Retry has been admitted.
        harness.pushKey(SDL_SCANCODE_ESCAPE, true);
        std::uint32_t rendered = 0;
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = *surface,
                             .hooks = {},
                             .logger = *fixture.logger};
        loop.inputPump = &pump;
        loop.hooks.beforeAudioService = [&](std::uint32_t) -> cuexis::core::Result<void> {
            ++rendered;
            return {};
        };
        REQUIRE(runPlayerFrameLoop(loop));
        CHECK(injected);
        CHECK(fixture.audio.openCalls == opensAfterLoad);
        CHECK(fixture.controller->runEpoch() == epochAfterLoad + 1U);
        CHECK(fixture.controller->state() == PlayerAppState::Playing);
        CHECK(rendered == 0);
        CHECK_FALSE(pump.takeRetryRejection());
        REQUIRE(fixture.controller->shutdown().has_value());
    }

    SECTION("Retry received while a Retry is being handled is rejected without a second reopen") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);
        REQUIRE(fixture.loadAudio());
        REQUIRE(fixture.play());
        REQUIRE(fixture.failCurrentDeviceForRetry());

        bool oldRetryFails = false;
        SECTION("old receipt succeeds") {
            oldRetryFails = false;
        }
        SECTION("old receipt fails") {
            oldRetryFails = true;
        }
        fixture.failNextOpen = oldRetryFails;
        const auto runBefore = fixture.controller->runEpoch();
        const auto opensBefore = fixture.audio.openCalls;

        bool injected = false;
        bool rejectedDuringRetry = false;
        fixture.onOpenAudio = [&] {
            if (injected) {
                return;
            }
            injected = true;
            harness.pushKey(SDL_SCANCODE_R, true);
            harness.pushKey(SDL_SCANCODE_R, true);
            pump.pumpWhileWaiting();
            rejectedDuringRetry = pump.takeRetryRejection();
            harness.pushKey(SDL_SCANCODE_ESCAPE, true);
        };
        harness.pushKey(SDL_SCANCODE_R, true);
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = *surface,
                             .hooks = {},
                             .logger = *fixture.logger};
        loop.inputPump = &pump;
        REQUIRE(runPlayerFrameLoop(loop));
        CHECK(injected);
        CHECK(rejectedDuringRetry);
        CHECK_FALSE(pump.quitRequested());
        CHECK(fixture.audio.openCalls == opensBefore + 1U);
        CHECK(fixture.controller->runEpoch() == runBefore + (oldRetryFails ? 0U : 1U));
        CHECK(fixture.controller->state() ==
              (oldRetryFails ? PlayerAppState::Failed : PlayerAppState::Playing));
        REQUIRE(fixture.controller->shutdown().has_value());
    }

    SECTION("waiting Retry does not replay keys, Stop, F5, or Space into the new run") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface({static_cast<std::uint32_t>(SDL_SCANCODE_H)});
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);
        REQUIRE(fixture.loadAudio());
        REQUIRE(fixture.play());
        REQUIRE(fixture.failCurrentDeviceForRetry());
        REQUIRE(fixture.controller->state() == PlayerAppState::Playing);

        const auto runBefore = fixture.controller->runEpoch();
        const auto opensBefore = fixture.audio.openCalls;
        bool injected = false;
        fixture.onOpenAudio = [&] {
            if (injected) {
                return;
            }
            injected = true;
            harness.pushKey(SDL_SCANCODE_H, true);
            harness.pushKey(SDL_SCANCODE_H, false);
            harness.pushKey(SDL_SCANCODE_S, true);
            harness.pushKey(SDL_SCANCODE_F5, true);
            harness.pushKey(SDL_SCANCODE_SPACE, true);
            harness.pushFocusLost();
            pump.pumpWhileWaiting();
        };
        pump.beginRetryHandling();
        auto retried = fixture.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
        pump.endRetryHandling();
        REQUIRE(retried.has_value());
        CHECK(injected);
        CHECK(fixture.audio.openCalls == opensBefore + 1U);
        CHECK(fixture.controller->runEpoch() == runBefore + 1U);
        // Space mapped to Pause in the old Playing state and was admitted by the existing
        // PendingNewRun table entry; no Play started before the pause and no Space edge is queued.
        CHECK(fixture.controller->state() == PlayerAppState::Paused);
        REQUIRE(fixture.audio.transport != nullptr);
        CHECK(fixture.audio.transport->snapshot().source.state ==
              cuexis::audio::PlaybackState::Stopped);
        auto remaining = pump.pollInput();
        REQUIRE(remaining.has_value());
        CHECK(remaining->focusLost);
        CHECK(remaining->actions.empty());
        CHECK(remaining->keys.empty());
        CHECK_FALSE(pump.quitRequested());
        CHECK_FALSE(pump.takeRetryRejection());
        REQUIRE(fixture.controller->shutdown().has_value());
    }

    SECTION("Quit returned from an audio wait stops timeline advance and presentation") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);
        bool quitFromRecheck = false;
        SECTION("service") {
            quitFromRecheck = false;
        }
        SECTION("recheckBoundDevice") {
            quitFromRecheck = true;
        }
        bool injected = false;
        std::uint32_t serviceCalls = 0;
        std::uint32_t recheckCalls = 0;
        fixture.onService = [&] {
            ++serviceCalls;
            if (!quitFromRecheck && !injected) {
                injected = true;
                harness.pushKey(SDL_SCANCODE_ESCAPE, true);
                pump.pumpWhileWaiting();
            }
        };
        fixture.onRecheck = [&] {
            ++recheckCalls;
            if (quitFromRecheck && !injected) {
                injected = true;
                harness.pushKey(SDL_SCANCODE_ESCAPE, true);
                pump.pumpWhileWaiting();
            }
        };
        REQUIRE(fixture.loadAudio());
        REQUIRE(fixture.play());

        std::uint32_t afterTimelineCalls = 0;
        std::uint32_t beforeSubmitCalls = 0;
        std::uint32_t presentedCalls = 0;
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = *surface,
                             .hooks = {},
                             .logger = *fixture.logger};
        loop.inputPump = &pump;
        loop.hooks.afterTimelineAdvance =
            [&](cuexis::player::PlayerClockContext&) -> cuexis::core::Result<void> {
            ++afterTimelineCalls;
            return {};
        };
        loop.hooks.beforeSubmit = [&](const cuexis::playback::FrameSnapshot&,
                                      std::uint32_t) -> cuexis::core::Result<void> {
            ++beforeSubmitCalls;
            return {};
        };
        loop.hooks.notePresented =
            [&](const cuexis::player::PlayerPresentedFrame&) -> cuexis::core::Result<void> {
            ++presentedCalls;
            return {};
        };
        REQUIRE(runPlayerFrameLoop(loop));
        CHECK(injected);
        CHECK(pump.quitRequested());
        CHECK(serviceCalls == 1U);
        CHECK(recheckCalls == (quitFromRecheck ? 1U : 0U));
        CHECK(afterTimelineCalls == 0U);
        CHECK(beforeSubmitCalls == 0U);
        CHECK(presentedCalls == 0U);
        REQUIRE(fixture.controller->shutdown().has_value());
    }

    SECTION("Quit during a waiting Retry cancels pending R without play, render, or state change") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);
        REQUIRE(fixture.loadAudio());
        REQUIRE(fixture.play());
        REQUIRE(fixture.failCurrentDeviceForRetry());
        fixture.controller->observeTransport(fixture.audio.transport->snapshot().source);
        REQUIRE(fixture.controller->state() == PlayerAppState::Failed);

        bool closeWindow = false;
        SECTION("Escape") {
            closeWindow = false;
        }
        SECTION("window close") {
            closeWindow = true;
        }
        const auto epochBefore = fixture.controller->runEpoch();
        const auto opensBefore = fixture.audio.openCalls;
        const auto unloadsBefore = fixture.audio.unloadCalls;

        bool injected = false;
        bool noOpenDuringPump = false;
        fixture.onOpenAudio = [&] {
            if (injected) {
                return;
            }
            injected = true;
            const auto opensAtPump = fixture.audio.openCalls;
            harness.pushKey(SDL_SCANCODE_R, true);
            harness.pushKey(SDL_SCANCODE_R, true);
            if (closeWindow) {
                harness.pushWindowClose();
            } else {
                harness.pushKey(SDL_SCANCODE_ESCAPE, true);
            }
            pump.pumpWhileWaiting();
            noOpenDuringPump = fixture.audio.openCalls == opensAtPump;
        };
        fixture.failNextOpen = false;
        harness.pushKey(SDL_SCANCODE_R, true);
        std::uint32_t rendered = 0;
        PlayerFrameLoop loop{.controller = *fixture.controller,
                             .renderer = fixture.renderer,
                             .surface = *surface,
                             .hooks = {},
                             .logger = *fixture.logger};
        loop.inputPump = &pump;
        loop.hooks.beforeAudioService = [&](std::uint32_t) -> cuexis::core::Result<void> {
            ++rendered;
            return {};
        };
        REQUIRE(runPlayerFrameLoop(loop));
        CHECK(injected);
        CHECK(noOpenDuringPump);
        CHECK(pump.quitRequested());
        CHECK_FALSE(pump.beginPendingRetry());
        CHECK(rendered == 0);
        CHECK(fixture.controller->state() == PlayerAppState::Failed);
        CHECK(fixture.controller->runEpoch() == epochBefore);
        CHECK(fixture.controller->audio() == nullptr);
        CHECK(fixture.audio.openCalls == opensBefore + 1U);
        CHECK(fixture.audio.unloadCalls == unloadsBefore + 2U);
        REQUIRE(fixture.controller->shutdown().has_value());
    }

    SECTION("Quit during startup device open leaves Empty and unloads the returned seat") {
        SdlSurfaceHarness harness;
        auto surface = harness.surface();
        PlayerWindowEventPump pump(*surface);
        WaitingAudioHarness fixture(pump);
        auto source = projectSource(audioProject);
        REQUIRE(source.has_value());
        auto bundle = cuexis::player::preparePlayerLoadBundle(
            std::move(*source), cuexis::playback::PlaybackMode::CuexisAudio, 0);
        REQUIRE(bundle.has_value());
        fixture.onOpenAudio = [&] {
            harness.pushWindowClose();
            pump.pumpWhileWaiting();
        };
        auto adopted = fixture.controller->adoptStartupLoad(std::move(*bundle));
        REQUIRE_FALSE(adopted.has_value());
        CHECK(isPlayerQuitCancellation(adopted.error()));
        CHECK(pump.quitRequested());
        CHECK(fixture.controller->state() == PlayerAppState::Empty);
        CHECK(fixture.controller->runEpoch() == 0);
        CHECK(fixture.controller->audio() == nullptr);
        CHECK(fixture.audio.openCalls == 1U);
        CHECK(fixture.audio.unloadCalls == 1U);
        REQUIRE(fixture.controller->shutdown().has_value());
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
