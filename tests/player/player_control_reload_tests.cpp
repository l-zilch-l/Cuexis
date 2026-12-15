#include "player_control_fixture.hpp"

// Reload must silence the outgoing stream before replacing it, and a failed replacement must not
// leave the new clip or device audible or reusable in a broken state.

namespace {

struct ActivationProbe final {
    std::optional<cuexis::audio::PlaybackState> beforeActivation;
};

class ActivationProbeSeat final : public PlayerAudioSeat {
  public:
    ActivationProbeSeat(AudioClipStore& store, ActivationProbe& probe) noexcept
        : transport_(store), probe_(probe) {}

    [[nodiscard]] auto transport() -> cuexis::audio::IAudioTransport& override {
        return transport_;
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
    FakeAudioTransport transport_;
    ActivationProbe& probe_;
};

} // namespace

TEST_CASE("PlayerController silences the outgoing stream before activating a Reload replacement",
          "[player][control][command][reload][audio]") {
    auto created = PlayerLogger::create("cuexis_player_control_reload");
    REQUIRE(created.has_value());
    auto logger = std::move(*created);
    REQUIRE(logger != nullptr);
    TestPresentationRenderer renderer;
    AudioClipStore store;
    ActivationProbe activation;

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
