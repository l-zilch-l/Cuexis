#include "player_control.hpp"
#include "player_log.hpp"

#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

using cuexis::audio::AudioClipStore;
using cuexis::playback::PlaybackMode;
using cuexis::player::configuredPlaybackSourceLocator;
using cuexis::player::openConfiguredPlaybackSource;
using cuexis::player::openConfiguredPlaybackSourceAt;
using cuexis::player::PlayerCommand;
using cuexis::player::PlayerController;
using cuexis::player::PlayerControlPorts;
using cuexis::player::PlayerLoadBundle;
using cuexis::player::PlayerLogger;
using cuexis::player::PlayerOptions;
using cuexis::player_support::PlayerAppState;
using cuexis::player_support::PlayerCommandKind;
using cuexis::presentation_renderer::TestPresentationRenderer;

[[nodiscard]] auto chartPath(std::string_view name) -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "charts" / name;
}

[[nodiscard]] auto makeBundle(const PlayerOptions& options, std::string locator)
    -> PlayerLoadBundle {
    auto source = openConfiguredPlaybackSourceAt(options, locator);
    REQUIRE(source.has_value());
    auto bundle =
        cuexis::player::preparePlayerLoadBundle(std::move(*source), PlaybackMode::ChartClock, 0);
    REQUIRE(bundle.has_value());
    return std::move(*bundle);
}

[[nodiscard]] auto chartIdOf(const PlayerLoadBundle& bundle) -> std::string {
    REQUIRE(bundle.prepared.contentInfo() != nullptr);
    return bundle.prepared.contentInfo()->chartId;
}

} // namespace

TEST_CASE("Production source locator opens the locked carrier after options change",
          "[player][control][source][locator]") {
    PlayerOptions locked;
    locked.chartPath = chartPath("stage1a_example.cuexis.chart.json");
    const auto locator = configuredPlaybackSourceLocator(locked);
    const auto lockedId = chartIdOf(makeBundle(locked, locator));

    PlayerOptions changed;
    changed.chartPath = chartPath("stage2_example.cuexis.chart.json");
    const auto changedId = chartIdOf(makeBundle(changed, configuredPlaybackSourceLocator(changed)));
    REQUIRE(changedId != lockedId);

    // The source selection comes from the locator, not from the current options.
    const auto reopened = chartIdOf(makeBundle(changed, locator));
    CHECK(reopened == lockedId);
}

TEST_CASE("Production source locator rejects a deleted locked source",
          "[player][control][source][locator]") {
    const auto temporary = std::filesystem::temp_directory_path() / "cuexis-t23-locked-chart.json";
    std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"), temporary,
                               std::filesystem::copy_options::overwrite_existing);
    PlayerOptions options;
    options.chartPath = temporary;
    const auto locator = configuredPlaybackSourceLocator(options);
    REQUIRE(makeBundle(options, locator).prepared.valid());
    std::filesystem::remove(temporary);

    const auto missing = openConfiguredPlaybackSourceAt(options, locator);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().code() == "player.chart.open_failed");
}

TEST_CASE("Production startup adoption locks its source for later Reload",
          "[player][control][source][locator][adopt]") {
    PlayerOptions current;
    current.chartPath = chartPath("stage1a_example.cuexis.chart.json");
    const auto lockedLocator = configuredPlaybackSourceLocator(current);
    const auto lockedId = chartIdOf(makeBundle(current, lockedLocator));

    auto bundle = makeBundle(current, lockedLocator);
    bundle.sourceLocator = lockedLocator;

    PlayerControlPorts ports;
    ports.makeSource = [&current]() { return openConfiguredPlaybackSource(current); };
    ports.sourceLocator = [&current]() { return configuredPlaybackSourceLocator(current); };
    ports.openLockedSource = [&current](std::string_view locator) {
        return openConfiguredPlaybackSourceAt(current, locator);
    };
    auto logger = PlayerLogger::create("player-production-source-test");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    PlayerController controller{renderer, store, 1.0, 0, std::move(ports), **logger};
    REQUIRE(controller.adoptStartupLoad(std::move(bundle)).has_value());
    CHECK(controller.state() == PlayerAppState::Loaded);
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());
    CHECK(controller.state() == PlayerAppState::Playing);
    controller.noteRuntimeFrame(
        cuexis::playback::RuntimeFrame{.chartTimeMs = 3000.0, .simulationDeltaTimeMs = 16.0});

    // The configured path changes, but Reload must reopen the source locked by adoption. It also
    // commits paused at zero rather than resuming from the Playing position.
    current.chartPath = chartPath("stage2_example.cuexis.chart.json");
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
    CHECK(controller.state() == PlayerAppState::Paused);
    const auto info = controller.session().contentInfo();
    REQUIRE(info.has_value());
    CHECK(info->chartId == lockedId);
    const auto target = controller.consumeChartSeekTarget();
    REQUIRE(target.has_value());
    CHECK(*target == Catch::Approx(0.0));
}

TEST_CASE("Production locator keeps the explicit candidate entry",
          "[player][control][source][locator][entry]") {
    PlayerOptions options;
    options.projectPath =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" / "stage3_project";
    options.candidateEntry = "charts/candidate.json";
    const auto locator = configuredPlaybackSourceLocator(options);
    CHECK(locator.find("|candidate:charts/candidate.json") != std::string::npos);
}
