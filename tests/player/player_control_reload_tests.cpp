#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#endif
#include "player_control_fixture.hpp"

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/content_provider.hpp>

#include <fstream>
#include <iterator>
#endif

// Reload must silence the outgoing stream before replacing it, and a failed replacement must not
// leave the new clip or device audible or reusable in a broken state.

namespace {

struct ActivationProbe final {
    std::optional<cuexis::audio::PlaybackState> beforeActivation;
    unsigned playCalls{};
    unsigned pauseCalls{};
    unsigned stopCalls{};
    bool rejectPause{};
};

class ActivationProbeSeat final : public PlayerAudioSeat, private cuexis::audio::IAudioTransport {
  public:
    ActivationProbeSeat(AudioClipStore& store, ActivationProbe& probe) noexcept
        : transport_(store), probe_(probe) {}

    [[nodiscard]] auto transport() -> cuexis::audio::IAudioTransport& override {
        return *this;
    }

    [[nodiscard]] auto recheckBoundDevice() -> Result<void> override {
        return {};
    }

    [[nodiscard]] auto prepareReplacement(AudioClipHandle handle, double positionMs)
        -> Result<void> override {
        return transport_.prepareReplacement(handle, positionMs);
    }

    [[nodiscard]] auto activateReplacement() -> Result<void> override {
        probe_.beforeActivation = transport_.snapshot().source.state;
        return transport_.activateReplacement();
    }

    [[nodiscard]] auto applyGain(float) -> Result<void> override {
        return {};
    }

    [[nodiscard]] auto unload() -> Result<void> override {
        return transport_.unload();
    }

  private:
    auto load(AudioClipHandle clip) -> Result<void> override {
        return transport_.load(clip);
    }
    auto play() -> Result<void> override {
        ++probe_.playCalls;
        return transport_.play();
    }
    auto pause() -> Result<void> override {
        ++probe_.pauseCalls;
        if (probe_.rejectPause) {
            return unexpected(Error{"test.audio.pause_failed", "Injected Pause failure"});
        }
        return transport_.pause();
    }
    auto stop() -> Result<void> override {
        ++probe_.stopCalls;
        return transport_.stop();
    }
    auto seekMs(double positionMs) -> Result<void> override {
        return transport_.seekMs(positionMs);
    }
    auto service() -> Result<void> override {
        return transport_.service();
    }
    auto snapshot() const noexcept -> cuexis::audio::AudioClockSnapshot override {
        return transport_.snapshot();
    }
    auto metrics() const noexcept -> cuexis::audio::AudioMetricsSnapshot override {
        return transport_.metrics();
    }
    auto effectiveSettings() const noexcept -> cuexis::audio::EffectiveAudioSettings override {
        return transport_.effectiveSettings();
    }

    FakeAudioTransport transport_;
    ActivationProbe& probe_;
};

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
[[nodiscard]] auto candidateGameplayProfile() -> cuexis::player::PlayerGameplayProfile {
    const auto root = std::filesystem::path{CUEXIS_BUILD_DIR} / "s7a78-public-fixture";
    cuexis::player::PlayerOptions options;
    options.gameplayConfiguration = root / "configuration.json";
    options.gameplayBudget = "131072,64,8192,16384,8192";
    options.gameplayHStep = "5";
    options.gameplayTStep = "7";
    options.gameplayKeys = {"4:lane.one:domain.binding.one"};
    auto profile = cuexis::player::readPlayerGameplay(options);
    REQUIRE(profile.has_value());
    return std::move(*profile);
}

[[nodiscard]] auto candidateGameplaySource(const cuexis::player::PlayerGameplayProfile& profile)
    -> Result<PlaybackSource> {
    const auto path =
        std::filesystem::path{CUEXIS_BUILD_DIR} / "s7a78-public-fixture" / "main.packed";
    std::ifstream stream{path, std::ios::binary};
    REQUIRE(stream);
    const std::string text{std::istreambuf_iterator<char>{stream}, {}};
    std::vector<std::byte> bytes(text.size());
    for (std::size_t index = 0; index < text.size(); ++index)
        bytes[index] = std::byte{static_cast<unsigned char>(text[index])};
    auto provider = cuexis::playback::MemoryContentProvider::create({});
    REQUIRE(provider.has_value());
    return cuexis::playback::experimental::fromGameplayPacked(
        "player-control-reload", "compiled/main.packed", std::move(bytes), profile.configuration,
        {}, std::move(*provider), cuexis::playback::GameplayPrepareIntent::Presentation);
}
#endif

[[nodiscard]] auto probeAudioPorts(AudioClipStore& store, ActivationProbe& activation)
    -> PlayerControlPorts {
    PlayerControlPorts ports;
    ports.makeSource = []() -> Result<PlaybackSource> { return projectSource(audioProject); };
    ports.sourceLocator = [](const PlaybackSource&) -> std::string {
        return std::string{audioProject};
    };
    ports.openLockedSource = [](std::string_view) -> Result<PlaybackSource> {
        return projectSource(audioProject);
    };
    ports.prepareClip = [](cuexis::playback::PreparedPlayback&,
                           AudioClipStore& target) -> Result<AudioClipHandle> {
        auto clip = silentClip();
        if (!clip) {
            return unexpected(std::move(clip.error()));
        }
        return target.registerClip(std::move(*clip));
    };
    ports.openAudio = [&activation,
                       &store](const std::optional<AudioClipHandle>& clip, double,
                               double startPositionMs) -> Result<std::unique_ptr<PlayerAudioSeat>> {
        if (!clip.has_value()) {
            return std::unique_ptr<PlayerAudioSeat>{};
        }
        auto seat = std::make_unique<ActivationProbeSeat>(store, activation);
        if (auto loaded = seat->transport().load(*clip); !loaded) {
            return unexpected(std::move(loaded.error()));
        }
        if (startPositionMs > 0.0) {
            if (auto sought = seat->transport().seekMs(startPositionMs); !sought) {
                return unexpected(std::move(sought.error()));
            }
        }
        return std::unique_ptr<PlayerAudioSeat>{std::move(seat)};
    };
    return ports;
}

} // namespace

TEST_CASE("PlayerController adopts a recovered startup at zero without starting audio",
          "[player][control][startup][reload][audio]") {
    auto logger = PlayerLogger::create("cuexis_player_control_reload");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    ActivationProbe probe;
    PlayerController controller{renderer, store, 1.0, 0, probeAudioPorts(store, probe), **logger};
    auto source = projectSource(audioProject);
    REQUIRE(source.has_value());
    auto bundle =
        cuexis::player::preparePlayerLoadBundle(std::move(*source), PlaybackMode::CuexisAudio, 0);
    REQUIRE(bundle.has_value());
    REQUIRE(controller.adoptStartupLoad(std::move(*bundle), true).has_value());
    CHECK(controller.state() == PlayerAppState::Paused);
    REQUIRE(controller.audio() != nullptr);
    const auto clock = controller.audio()->transport().snapshot();
    CHECK(clock.source.positionMs == 0.0);
    CHECK(clock.source.state == cuexis::audio::PlaybackState::Stopped);
    CHECK(probe.playCalls == 0);
    CHECK(probe.pauseCalls == 0);

    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());
    CHECK(controller.state() == PlayerAppState::Playing);
    CHECK(probe.playCalls == 1);
    CHECK(controller.audio()->transport().snapshot().source.state ==
          cuexis::audio::PlaybackState::Playing);
}

TEST_CASE("PlayerController cannot auto resume after the picture freeze failed to pause audio",
          "[player][control][rebuild][audio][failure][d14]") {
    auto logger = PlayerLogger::create("cuexis_player_control_reload");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    ActivationProbe probe;
    PlayerController controller{renderer, store, 1.0, 0, probeAudioPorts(store, probe), **logger};
    REQUIRE(controller
                .apply(PlayerCommand{.kind = PlayerCommandKind::Load,
                                     .mode = PlaybackMode::CuexisAudio})
                .has_value());
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());
    probe.rejectPause = true;
    controller.markFailed("present");
    REQUIRE(controller.state() == PlayerAppState::Failed);
    CHECK(probe.pauseCalls == 1);
    CHECK(probe.stopCalls == 1);
    REQUIRE(controller.audio() != nullptr);
    CHECK(controller.audio()->transport().snapshot().source.state ==
          cuexis::audio::PlaybackState::Stopped);

    probe.rejectPause = false;
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Rebuild}).has_value());
    CHECK(controller.state() == PlayerAppState::Failed);
    CHECK(probe.playCalls == 1);
    CHECK(controller.audio()->transport().snapshot().source.state ==
          cuexis::audio::PlaybackState::Stopped);
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
TEST_CASE("PlayerController silences audio and preserves the Gameplay Resume error",
          "[player][control][retry][gameplay][audio][failure]") {
    auto logger = PlayerLogger::create("cuexis_player_control_reload");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    ActivationProbe probe;
    auto ports = probeAudioPorts(store, probe);
    // An ordinary audio project has no Gameplay. The post-commit rejection leaves a real
    // prepared session and clip, so Retry reaches Resume after a successful transport Play.
    ports.gameplay = candidateGameplayProfile();
    PlayerController controller{renderer, store, 1.0, 0, std::move(ports), **logger};
    const auto installed = controller.apply(
        PlayerCommand{.kind = PlayerCommandKind::Load, .mode = PlaybackMode::CuexisAudio});
    REQUIRE_FALSE(installed.has_value());
    REQUIRE(contextValue(installed.error(), "stage") == "gameplay_control");
    REQUIRE(controller.audio() != nullptr);
    REQUIRE(probe.playCalls == 0);
    SECTION("Pause succeeds") {
        probe.rejectPause = false;
    }
    SECTION("Pause also fails") {
        probe.rejectPause = true;
    }
    const auto retried = controller.apply(PlayerCommand{.kind = PlayerCommandKind::Retry});
    REQUIRE_FALSE(retried.has_value());
    CHECK(retried.error().code() == installed.error().code());
    CHECK(retried.error().message() == installed.error().message());
    CHECK(controller.state() == PlayerAppState::Failed);
    CHECK(probe.playCalls == 1);
    CHECK(probe.pauseCalls == 1);
    REQUIRE(controller.audio() != nullptr);
    CHECK(controller.audio()->transport().snapshot().source.state ==
          (probe.rejectPause ? cuexis::audio::PlaybackState::Stopped
                             : cuexis::audio::PlaybackState::Paused));
}
#endif

TEST_CASE("PlayerController silences the outgoing stream before activating a Reload replacement",
          "[player][control][command][reload][audio]") {
    auto created = PlayerLogger::create("cuexis_player_control_reload");
    REQUIRE(created.has_value());
    auto logger = std::move(*created);
    REQUIRE(logger != nullptr);
    TestPresentationRenderer renderer;
    AudioClipStore store;
    ActivationProbe activation;

    auto ports = probeAudioPorts(store, activation);
    PlayerController controller{renderer, store, 1.0, 0, std::move(ports), *logger};
    REQUIRE(controller
                .apply(PlayerCommand{.kind = PlayerCommandKind::Load,
                                     .mode = PlaybackMode::CuexisAudio})
                .has_value());
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());
    REQUIRE(controller.audio() != nullptr);
    REQUIRE(controller.audio()->transport().snapshot().source.state ==
            cuexis::audio::PlaybackState::Playing);

    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());

    REQUIRE(activation.beforeActivation.has_value());
    CHECK(*activation.beforeActivation == cuexis::audio::PlaybackState::Paused);
    CHECK(controller.state() == PlayerAppState::Paused);
    REQUIRE(controller.audio() != nullptr);
    CHECK(controller.audio()->transport().snapshot().source.state ==
          cuexis::audio::PlaybackState::Paused);
}

TEST_CASE("PlayerController cleans an activated Reload replacement when commit fails",
          "[player][control][command][reload][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    const auto retainedHandle = fixture.controller->activeAudioHandle();
    REQUIRE(retainedHandle.has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);
    const auto opensBefore = fixture.audio.openCalls;

    fixture.stealPreparedCandidate = true;
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "playback.prepared.invalid");
    CHECK(contextValue(rejected.error(), "stage") == "commit");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->activeAudioHandle() == retainedHandle);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.store.metrics().registeredClips == 1);
    CHECK(fixture.audio.transport->snapshot().source.state == cuexis::audio::PlaybackState::Empty);

    // The failed seat is silent and marked Empty, so recovery opens a fresh device rather than
    // reusing a seat that still holds B.
    fixture.stealPreparedCandidate = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.audio.openCalls == opensBefore + 1);
    REQUIRE(fixture.audio.transport != nullptr);
    CHECK(fixture.audio.transport->snapshot().source.state ==
          cuexis::audio::PlaybackState::Stopped);
    CHECK(fixture.store.metrics().registeredClips == 1);
}

TEST_CASE("PlayerController leaves a failed same-device Reload silent",
          "[player][control][command][reload][failure]") {
    Fixture fixture;
    REQUIRE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.play().has_value());
    REQUIRE(fixture.audio.transport != nullptr);
    fixture.audio.failActivateReplacement = true;

    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "test.audio.replacement_activate_failed");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.audio.transport->snapshot().source.state == cuexis::audio::PlaybackState::Paused);
    CHECK(fixture.audio.unloadCalls == 0);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.store.metrics().registeredClips == 1);

    fixture.audio.failActivateReplacement = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.audio.transport->snapshot().source.state == cuexis::audio::PlaybackState::Paused);
}

TEST_CASE("PlayerController unloads a newly opened Reload seat when commit fails",
          "[player][control][command][reload][failure]") {
    Fixture fixture;
    fixture.failSourceMake = true;
    REQUIRE_FALSE(fixture.loadAudio(audioProject).has_value());
    REQUIRE(fixture.controller->state() == PlayerAppState::Failed);
    REQUIRE(fixture.controller->audio() == nullptr);

    fixture.failSourceMake = false;
    fixture.stealPreparedCandidate = true;
    const auto rejected = fixture.reload();
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "playback.prepared.invalid");
    CHECK(contextValue(rejected.error(), "stage") == "commit");
    CHECK(fixture.controller->state() == PlayerAppState::Failed);
    CHECK(fixture.controller->audio() == nullptr);
    CHECK(fixture.audio.openCalls == 1);
    CHECK(fixture.audio.unloadCalls == 1);
    CHECK(fixture.store.metrics().registeredClips == 0);

    fixture.stealPreparedCandidate = false;
    REQUIRE(fixture.reload().has_value());
    CHECK(fixture.controller->state() == PlayerAppState::Paused);
    CHECK(fixture.controller->audio() != nullptr);
    CHECK(fixture.audio.openCalls == 2);
    CHECK(fixture.store.metrics().registeredClips == 1);
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
TEST_CASE("PlayerController publishes B before reporting a post-commit gameplay control failure",
          "[player][control][command][reload][gameplay][failure]") {
    SECTION("initial install") {
        auto profile = candidateGameplayProfile();
        PlayerControlPorts ports;
        ports.gameplay = profile;
        ports.makeSource = []() -> Result<PlaybackSource> {
            return projectSource(chartClockProject);
        };

        TestPresentationRenderer renderer;
        AudioClipStore store;
        auto created = PlayerLogger::create("cuexis_player_control_reload");
        REQUIRE(created.has_value());
        auto logger = std::move(*created);
        PlayerController controller{renderer, store, 1.0, 0, std::move(ports), *logger};

        const auto rejected = controller.apply(PlayerCommand{.kind = PlayerCommandKind::Load});
        REQUIRE_FALSE(rejected.has_value());
        CHECK(contextValue(rejected.error(), "stage") == "gameplay_control");
        CHECK(controller.state() == PlayerAppState::Failed);
        CHECK(controller.mode() == PlaybackMode::ChartClock);
        CHECK(controller.runEndReason() == cuexis::player::PlayerRunEndReason::None);
        CHECK(controller.activeAudioHandle() == std::nullopt);
        CHECK(controller.consumeBundleReplaced());
        const auto info = controller.session().contentInfo();
        REQUIRE(info.has_value());
        CHECK(info->mode == PlaybackMode::ChartClock);
    }

    SECTION("reload") {
        auto profile = candidateGameplayProfile();
        bool firstSource = true;
        PlayerControlPorts ports;
        ports.gameplay = profile;
        ports.makeSource = [&]() -> Result<PlaybackSource> {
            if (firstSource) {
                firstSource = false;
                return candidateGameplaySource(profile);
            }
            return projectSource(chartClockProject);
        };
        ports.sourceLocator = [](const PlaybackSource&) -> std::string { return "candidate"; };
        ports.openLockedSource = [](std::string_view) -> Result<PlaybackSource> {
            return projectSource(chartClockProject);
        };

        TestPresentationRenderer renderer;
        AudioClipStore store;
        auto created = PlayerLogger::create("cuexis_player_control_reload");
        REQUIRE(created.has_value());
        auto logger = std::move(*created);
        PlayerController controller{renderer, store, 1.0, 0, std::move(ports), *logger};

        REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Load}).has_value());
        const auto epochBeforeReload = controller.runEpoch();
        const auto rejected = controller.apply(PlayerCommand{.kind = PlayerCommandKind::Reload});
        REQUIRE_FALSE(rejected.has_value());
        CHECK(contextValue(rejected.error(), "stage") == "gameplay_control");
        CHECK(controller.state() == PlayerAppState::Failed);
        CHECK(controller.mode() == PlaybackMode::ChartClock);
        CHECK(controller.runEpoch() == epochBeforeReload + 1U);
        CHECK(controller.runEndReason() == cuexis::player::PlayerRunEndReason::None);
        CHECK(controller.activeAudioHandle() == std::nullopt);
        CHECK(controller.consumeBundleReplaced());
        const auto info = controller.session().contentInfo();
        REQUIRE(info.has_value());
        CHECK(info->mode == PlaybackMode::ChartClock);
    }
}
#endif
