#include "player_control.hpp"
#include "player_log.hpp"
#include "player_source_read_probe.hpp"

#include "fake_audio_transport.hpp"

#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis/cxc/cxc_writer.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis_internal/sha256.hpp>
#endif
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using cuexis::audio::AudioClipStore;
using cuexis::playback::PlaybackMode;
using cuexis::player::configuredPlaybackSourceLocator;
using cuexis::player::lockedPlaybackSourceLocator;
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
    ports.sourceLocator = [&current](const cuexis::playback::PlaybackSource& source) {
        return lockedPlaybackSourceLocator(current, source);
    };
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

namespace {

// Copies a checked-in ProjectConfig v1 project whose content uses the ChartClock and adds a second
// parsed chart, so a bootstrap rewrite can point at a different entry.
class TemporaryProject final {
  public:
    explicit TemporaryProject(std::string_view name) {
        static unsigned int counter = 0;
        root_ = std::filesystem::temp_directory_path() /
                ("cuexis-player-" + std::string{name} + "-" + std::to_string(++counter));
        std::filesystem::remove_all(root_);
        std::filesystem::copy(std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" /
                                  "stage3_project",
                              root_, std::filesystem::copy_options::recursive);
        std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"),
                                   root_ / "assets" / "charts" / "other.cuexis.chart.json",
                                   std::filesystem::copy_options::overwrite_existing);
    }
    ~TemporaryProject() {
        std::filesystem::remove_all(root_);
    }
    TemporaryProject(const TemporaryProject&) = delete;
    auto operator=(const TemporaryProject&) -> TemporaryProject& = delete;
    [[nodiscard]] auto path() const -> const std::filesystem::path& {
        return root_;
    }

  private:
    std::filesystem::path root_;
};

void pointBootstrapAtOtherChart(const std::filesystem::path& project) {
    const auto file = project / "cuexis.project.json";
    std::ifstream input{file, std::ios::binary};
    REQUIRE(input.good());
    std::string text{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    const std::string from = "charts/stage3_example.cuexis.chart.json";
    const auto position = text.find(from);
    REQUIRE(position != std::string::npos);
    text.replace(position, from.size(), "charts/other.cuexis.chart.json");
    std::ofstream output{file, std::ios::binary | std::ios::trunc};
    REQUIRE(output.good());
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    REQUIRE(output.good());
}

[[nodiscard]] auto productionPorts(const PlayerOptions& options) -> PlayerControlPorts {
    PlayerControlPorts ports;
    ports.makeSource = [&options]() { return openConfiguredPlaybackSource(options); };
    ports.sourceLocator = [&options](const cuexis::playback::PlaybackSource& source) {
        return lockedPlaybackSourceLocator(options, source);
    };
    ports.openLockedSource = [&options](std::string_view locator) {
        return openConfiguredPlaybackSourceAt(options, locator);
    };
    return ports;
}

} // namespace

namespace {

// T-14 R16: the two ordinary file carriers of the same audio content. A ProjectConfig v1 directory
// and a plain CXC package are both built from the checked-in stage1d project so the Reopen/Retry
// cases compare equal content identity. The disk carrier can be rewritten between commands: the
// locked locator must keep the first resolved carrier and entry path while Reload reads the current
// bytes at that path.
using cuexis::cxc::CxcWriteEntry;
using cuexis::cxc::CxcWriter;
using cuexis::cxc::CxcWriteRequest;

constexpr std::string_view firstChartId = "019b0000-0000-7abc-8def-000000000401";
constexpr std::string_view secondChartId = "019b0000-0000-7abc-8def-000000000402";
constexpr std::string_view otherChartId = "019b0000-0000-7abc-8def-000000000403";
constexpr std::string_view lockedChartRel = "assets/charts/stage1d_example.cuexis.chart.json";
constexpr std::string_view bootstrapEntry = "charts/stage1d_example.cuexis.chart.json";
constexpr std::string_view otherBootstrapEntry = "charts/other.cuexis.chart.json";

[[nodiscard]] auto stage1dProject() -> const std::filesystem::path& {
    static const std::filesystem::path root =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" / "stage1d_project";
    return root;
}

[[nodiscard]] auto readBinaryText(const std::filesystem::path& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    REQUIRE(input.good());
    return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
}

void writeBinaryText(const std::filesystem::path& path, std::string_view text) {
    std::ofstream output{path, std::ios::binary | std::ios::trunc};
    REQUIRE(output.good());
    output.write(text.data(), static_cast<std::streamsize>(text.size()));
    REQUIRE(output.good());
}

void replaceTextInString(std::string& text, std::string_view from, std::string_view to) {
    const auto position = text.find(from);
    REQUIRE(position != std::string::npos);
    text.replace(position, from.size(), to);
}

void replaceTextInFile(const std::filesystem::path& path, std::string_view from,
                       std::string_view to) {
    auto text = readBinaryText(path);
    replaceTextInString(text, from, to);
    writeBinaryText(path, text);
}

[[nodiscard]] auto entryBytes(std::string_view text) -> std::vector<std::byte> {
    std::vector<std::byte> bytes(text.size());
    if (!text.empty()) {
        std::memcpy(bytes.data(), text.data(), text.size());
    }
    return bytes;
}

[[nodiscard]] auto projectEntries(const std::filesystem::path& project, std::string_view chartId)
    -> std::vector<CxcWriteEntry> {
    std::vector<CxcWriteEntry> entries;
    for (const auto& item : std::filesystem::recursive_directory_iterator(project)) {
        if (!item.is_regular_file()) {
            continue;
        }
        const auto relative = std::filesystem::relative(item.path(), project).generic_string();
        auto text = readBinaryText(item.path());
        if (relative == std::string{lockedChartRel}) {
            replaceTextInString(text, firstChartId, chartId);
        }
        entries.push_back(CxcWriteEntry{relative, entryBytes(text)});
    }
    std::ranges::sort(entries, {}, &CxcWriteEntry::path);
    return entries;
}

void writeCxcPackage(const std::filesystem::path& target, std::vector<CxcWriteEntry> entries) {
    CxcWriteRequest request;
    request.entries = std::move(entries);
    auto written = CxcWriter::write(std::move(request));
    if (!written.hasValue()) {
        for (const auto& diagnostic : written.diagnostics.items()) {
            UNSCOPED_INFO(diagnostic.code()
                          << " " << diagnostic.message() << " " << diagnostic.fieldPath());
        }
    }
    REQUIRE(written.hasValue());
    const auto& bytes = *written.bytes;
    std::ofstream output{target, std::ios::binary | std::ios::trunc};
    REQUIRE(output.good());
    output.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
    REQUIRE(output.good());
}

[[nodiscard]] auto otherChartEntry() -> CxcWriteEntry {
    auto text = readBinaryText(stage1dProject() / lockedChartRel);
    replaceTextInString(text, firstChartId, otherChartId);
    return CxcWriteEntry{"assets/charts/other.cuexis.chart.json", entryBytes(text)};
}

struct SourceReads final {
    std::size_t makeSource{};
    std::size_t openLocked{};
};

class ReopenCarrier final {
  public:
    enum class Kind { Project, Cxc };

    explicit ReopenCarrier(Kind kind) : kind_(kind) {
        static unsigned int counter = 0;
        root_ = std::filesystem::temp_directory_path() /
                ("cuexis-t14-r16-" +
                 std::to_string(static_cast<unsigned long long>(
                     std::chrono::steady_clock::now().time_since_epoch().count())) +
                 "-" + std::to_string(++counter));
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
        if (kind_ == Kind::Project) {
            std::filesystem::copy(stage1dProject(), projectRoot(),
                                  std::filesystem::copy_options::recursive);
            options_.projectPath = projectRoot();
        } else {
            writeCxc(projectEntries(stage1dProject(), firstChartId));
            options_.cxcPath = cxcPath();
        }
    }
    ~ReopenCarrier() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ReopenCarrier(const ReopenCarrier&) = delete;
    auto operator=(const ReopenCarrier&) -> ReopenCarrier& = delete;

    [[nodiscard]] auto options() -> PlayerOptions& {
        return options_;
    }
    [[nodiscard]] auto options() const -> const PlayerOptions& {
        return options_;
    }

    // Rewrites the locked entry bytes in place and, for a Project carrier, follows the changed
    // bootstrap to a second valid entry. The locked carrier path and entry path never move.
    void rewriteCarrier(std::string_view chartId) {
        if (kind_ == Kind::Project) {
            // Restore the locked entry from the checked-in source first: a previous failure case
            // may have removed it. The entry path itself never moves.
            const auto locked = projectRoot() / lockedChartRel;
            std::filesystem::copy_file(stage1dProject() / lockedChartRel, locked,
                                       std::filesystem::copy_options::overwrite_existing);
            replaceTextInFile(locked, firstChartId, chartId);
            const auto other = projectRoot() / "assets/charts/other.cuexis.chart.json";
            std::filesystem::copy_file(locked, other,
                                       std::filesystem::copy_options::overwrite_existing);
            replaceTextInFile(other, chartId, otherChartId);
            pointBootstrapAtOther();
            return;
        }
        // The plain CXC carrier stays on its first entry: only the entry bytes change, so the
        // archive closure is unchanged and the reopen still reads the recorded entry path.
        writeCxc(projectEntries(stage1dProject(), chartId));
    }

    // Removes the locked entry while the bootstrap stays valid, so the locked reopen fails while
    // the ordinary factory would still resolve.
    void removeLockedEntry() {
        if (kind_ == Kind::Project) {
            std::filesystem::remove(projectRoot() / lockedChartRel);
            return;
        }
        auto entries = projectEntries(stage1dProject(), otherChartId);
        for (auto& entry : entries) {
            if (entry.path == "cuexis.project.json") {
                auto text = std::string{reinterpret_cast<const char*>(entry.bytes.data()),
                                        entry.bytes.size()};
                replaceTextInString(text, bootstrapEntry, otherBootstrapEntry);
                entry.bytes = entryBytes(text);
            }
        }
        entries.erase(
            std::remove_if(entries.begin(), entries.end(),
                           [](const CxcWriteEntry& entry) { return entry.path == lockedChartRel; }),
            entries.end());
        entries.push_back(otherChartEntry());
        std::ranges::sort(entries, {}, &CxcWriteEntry::path);
        writeCxc(std::move(entries));
    }

  private:
    // Points the filesystem project bootstrap at the second valid chart without relying on the
    // current text: both a first rewrite and a restore after a failure case reach the same state.
    void pointBootstrapAtOther() {
        const auto file = projectRoot() / "cuexis.project.json";
        auto text = readBinaryText(file);
        if (text.find(otherBootstrapEntry) != std::string::npos) {
            return;
        }
        replaceTextInString(text, bootstrapEntry, otherBootstrapEntry);
        writeBinaryText(file, text);
    }
    [[nodiscard]] auto projectRoot() const -> std::filesystem::path {
        return root_ / "project";
    }
    [[nodiscard]] auto cxcPath() const -> std::filesystem::path {
        return root_ / "content.cxc";
    }
    void writeCxc(std::vector<CxcWriteEntry> entries) {
        writeCxcPackage(cxcPath(), std::move(entries));
    }

    Kind kind_;
    std::filesystem::path root_;
    PlayerOptions options_;
};

[[nodiscard]] inline auto r16SilentClip() -> cuexis::core::Result<cuexis::audio::AudioClip> {
    constexpr std::uint32_t sampleRate = 48000;
    constexpr std::uint32_t channels = 2;
    std::vector<float> samples(static_cast<std::size_t>(sampleRate) * channels, 0.0F);
    return cuexis::audio::AudioClip::create(sampleRate, channels, std::move(samples));
}

// The backend-neutral seat the assembly layer normally implements over SDL. The R16 cases only need
// a healthy seat whose transport exposes the source position and can be paused.
class R16AudioSeat final : public cuexis::player::PlayerAudioSeat {
  public:
    explicit R16AudioSeat(cuexis::audio::AudioClipStore& store) : transport_{store} {}

    [[nodiscard]] auto transport() -> cuexis::audio::IAudioTransport& override {
        return transport_;
    }
    [[nodiscard]] auto recheckBoundDevice() -> cuexis::core::Result<void> override {
        return {};
    }
    [[nodiscard]] auto prepareReplacement(cuexis::audio::AudioClipHandle handle, double positionMs)
        -> cuexis::core::Result<void> override {
        return transport_.prepareReplacement(handle, positionMs);
    }
    [[nodiscard]] auto activateReplacement() -> cuexis::core::Result<void> override {
        return transport_.activateReplacement();
    }
    [[nodiscard]] auto applyGain(float) -> cuexis::core::Result<void> override {
        return {};
    }
    [[nodiscard]] auto unload() -> cuexis::core::Result<void> override {
        return transport_.unload();
    }

  private:
    cuexis::test_support::FakeAudioTransport transport_;
};

[[nodiscard]] auto countedPorts(const PlayerOptions& options, SourceReads& reads,
                                cuexis::audio::AudioClipStore& store) -> PlayerControlPorts {
    PlayerControlPorts ports;
    ports.makeSource = [&options,
                        &reads]() -> cuexis::core::Result<cuexis::playback::PlaybackSource> {
        ++reads.makeSource;
        return openConfiguredPlaybackSource(options);
    };
    ports.sourceLocator = [&options](const cuexis::playback::PlaybackSource& source) {
        return lockedPlaybackSourceLocator(options, source);
    };
    ports.openLockedSource =
        [&options, &reads](
            std::string_view locator) -> cuexis::core::Result<cuexis::playback::PlaybackSource> {
        ++reads.openLocked;
        return openConfiguredPlaybackSourceAt(options, locator);
    };
    ports.prepareClip = [](cuexis::playback::PreparedPlayback&,
                           cuexis::audio::AudioClipStore& target)
        -> cuexis::core::Result<cuexis::audio::AudioClipHandle> {
        auto clip = r16SilentClip();
        if (!clip) {
            return cuexis::core::unexpected(std::move(clip.error()));
        }
        return target.registerClip(std::move(*clip));
    };
    ports.openAudio = [&store](const std::optional<cuexis::audio::AudioClipHandle>& clip, double,
                               double startPositionMs)
        -> cuexis::core::Result<std::unique_ptr<cuexis::player::PlayerAudioSeat>> {
        if (!clip.has_value()) {
            return std::unique_ptr<cuexis::player::PlayerAudioSeat>{};
        }
        std::unique_ptr<cuexis::player::PlayerAudioSeat> seat =
            std::make_unique<R16AudioSeat>(store);
        if (auto loaded = seat->transport().load(*clip); !loaded) {
            return cuexis::core::unexpected(std::move(loaded.error()));
        }
        if (startPositionMs > 0.0) {
            if (auto sought = seat->transport().seekMs(startPositionMs); !sought) {
                return cuexis::core::unexpected(std::move(sought.error()));
            }
        }
        return seat;
    };
    return ports;
}

[[nodiscard]] auto errorContext(const cuexis::core::Error& error, std::string_view key)
    -> std::string {
    for (const auto& entry : error.context()) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return {};
}

} // namespace

TEST_CASE("Production locator records the resolved project entry and reopens it",
          "[player][control][source][locator][entry]") {
    TemporaryProject project{"locked-entry"};
    PlayerOptions options;
    options.projectPath = project.path();
    auto source = openConfiguredPlaybackSource(options);
    REQUIRE(source.has_value());
    const auto locator = lockedPlaybackSourceLocator(options, *source);
    CHECK(locator.starts_with("project:" + project.path().generic_string() + "|entry:"));
    CHECK(locator.ends_with("charts/stage3_example.cuexis.chart.json"));
    const auto lockedId = chartIdOf(makeBundle(options, locator));

    pointBootstrapAtOtherChart(project.path());

    // The ordinary factory follows the changed bootstrap; the locked locator still selects the
    // first resolved entry.
    auto changed = openConfiguredPlaybackSource(options);
    REQUIRE(changed.has_value());
    const auto changedLocator = lockedPlaybackSourceLocator(options, *changed);
    REQUIRE(changedLocator != locator);
    CHECK(chartIdOf(makeBundle(options, changedLocator)) != lockedId);
    CHECK(chartIdOf(makeBundle(options, locator)) == lockedId);
}

TEST_CASE("A failed first device install keeps the locked entry for the recovery Reload",
          "[player][control][source][locator][entry][recovery]") {
    TemporaryProject project{"locked-entry-recovery"};
    PlayerOptions current;
    current.projectPath = project.path();
    auto resolved = openConfiguredPlaybackSource(current);
    REQUIRE(resolved.has_value());
    const auto lockedLocator = lockedPlaybackSourceLocator(current, *resolved);
    const auto lockedId = chartIdOf(makeBundle(current, lockedLocator));

    auto logger = PlayerLogger::create("player-locked-entry-recovery-test");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    PlayerController controller{renderer, store, 1.0, 0, productionPorts(current), **logger};

    // The first Load resolves and locks the file source, then fails at the device/presentation
    // stage. The lock must survive that failure.
    renderer.markDeviceLost();
    const auto failed = controller.apply(PlayerCommand{.kind = PlayerCommandKind::Load});
    REQUIRE_FALSE(failed.has_value());
    CHECK(controller.state() == PlayerAppState::Failed);
    REQUIRE(renderer.rebuild().has_value());

    pointBootstrapAtOtherChart(project.path());

    // The recovery Reload reopens the locked carrier and entry, not the changed bootstrap.
    const auto recovered = controller.apply(PlayerCommand{.kind = PlayerCommandKind::Reload});
    REQUIRE(recovered.has_value());
    const auto info = controller.session().contentInfo();
    REQUIRE(info.has_value());
    CHECK(info->chartId == lockedId);
}

namespace {

class ReopenRun final {
  public:
    explicit ReopenRun(PlayerOptions& options) : options_(options) {
        auto created = PlayerLogger::create("t14-r16-reopen");
        REQUIRE(created.has_value());
        logger_ = std::move(*created);
        controller.emplace(renderer, store, 1.0, 0, countedPorts(options, reads, store), *logger_);
    }
    ReopenRun(const ReopenRun&) = delete;
    auto operator=(const ReopenRun&) -> ReopenRun& = delete;

    [[nodiscard]] auto loadAudio() -> bool {
        return controller
            ->apply(
                PlayerCommand{.kind = PlayerCommandKind::Load, .mode = PlaybackMode::CuexisAudio})
            .has_value();
    }
    [[nodiscard]] auto play() -> bool {
        return controller->apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value();
    }
    [[nodiscard]] auto retry() -> bool {
        return controller->apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value();
    }
    [[nodiscard]] auto chartId() -> std::string {
        if (!controller.has_value()) {
            return {};
        }
        const auto info = controller->session().contentInfo();
        if (!info.has_value()) {
            return {};
        }
        return info->chartId;
    }
    [[nodiscard]] auto audioPlaying() -> bool {
        if (controller->audio() == nullptr) {
            return false;
        }
        return controller->audio()->transport().snapshot().source.state ==
               cuexis::audio::PlaybackState::Playing;
    }
    [[nodiscard]] auto audioPausedAtZero() -> bool {
        if (controller->audio() == nullptr) {
            return false;
        }
        const auto sample = controller->audio()->transport().snapshot();
        return sample.source.state == cuexis::audio::PlaybackState::Paused &&
               sample.source.positionMs == Catch::Approx(0.0);
    }

    PlayerOptions& options_;
    SourceReads reads;
    TestPresentationRenderer renderer;
    AudioClipStore store;
    std::unique_ptr<PlayerLogger> logger_;
    std::optional<PlayerController> controller;
};

} // namespace

TEST_CASE("t14_r16_project_v1_retry_reuses_a_and_reload_reads_the_changed_entry",
          "[player][control][source][reopen][retry][reload][r16]") {
    ReopenCarrier carrier{ReopenCarrier::Kind::Project};
    ReopenRun run{carrier.options()};
    cuexis::player::resetPlayerSourceReadCounts();
    REQUIRE(run.loadAudio());
    const auto readsAfterLoad = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterLoad.carrierReads == 1);
    CHECK(run.chartId() == std::string{firstChartId});
    REQUIRE(run.play());
    const auto loadedClip = run.controller->activeAudioHandle();
    REQUIRE(loadedClip.has_value());
    const auto readsBefore = run.reads;

    // The disk source changes after the first resolution: the locked entry keeps its path but its
    // bytes now name B, and the bootstrap follows a third entry.
    carrier.rewriteCarrier(secondChartId);

    // D-13: Retry reuses A's parsed content and the healthy audio device without reading the
    // source.
    REQUIRE(run.retry());
    CHECK(run.chartId() == std::string{firstChartId});
    CHECK(run.controller->runEpoch() == 1);
    CHECK(run.controller->state() == PlayerAppState::Playing);
    CHECK(run.reads.makeSource == readsBefore.makeSource);
    CHECK(run.reads.openLocked == readsBefore.openLocked);
    CHECK(run.controller->activeAudioHandle() == loadedClip);
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == readsAfterLoad.carrierReads);

    // D-13: Reload keeps the first actual carrier and entry path, reads the current bytes there,
    // establishes a new run epoch and stays silently paused at zero.
    REQUIRE(run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
    CHECK(run.chartId() == std::string{secondChartId});
    CHECK(run.controller->runEpoch() == 2);
    CHECK(run.controller->state() == PlayerAppState::Paused);
    CHECK(run.reads.makeSource == readsBefore.makeSource);
    CHECK(run.reads.openLocked == readsBefore.openLocked + 1);
    const auto readsAfterReload = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterReload.carrierReads == readsAfterLoad.carrierReads + 1);
    CHECK(readsAfterReload.lockedReopens == readsAfterLoad.lockedReopens + 1);
    CHECK(run.audioPausedAtZero());
}

TEST_CASE("t14_r16_cxc_carrier_retry_reuses_a_and_reload_reads_the_changed_entry",
          "[player][control][source][reopen][retry][reload][r16][cxc]") {
    ReopenCarrier carrier{ReopenCarrier::Kind::Cxc};
    ReopenRun run{carrier.options()};
    cuexis::player::resetPlayerSourceReadCounts();
    REQUIRE(run.loadAudio());
    const auto readsAfterLoad = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterLoad.carrierReads == 1);
    CHECK(run.chartId() == std::string{firstChartId});
    REQUIRE(run.play());
    const auto loadedClip = run.controller->activeAudioHandle();
    REQUIRE(loadedClip.has_value());
    const auto readsBefore = run.reads;

    carrier.rewriteCarrier(secondChartId);

    REQUIRE(run.retry());
    CHECK(run.chartId() == std::string{firstChartId});
    CHECK(run.controller->runEpoch() == 1);
    CHECK(run.controller->state() == PlayerAppState::Playing);
    CHECK(run.reads.makeSource == readsBefore.makeSource);
    CHECK(run.reads.openLocked == readsBefore.openLocked);
    CHECK(run.controller->activeAudioHandle() == loadedClip);
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == readsAfterLoad.carrierReads);

    REQUIRE(run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
    CHECK(run.chartId() == std::string{secondChartId});
    CHECK(run.controller->runEpoch() == 2);
    CHECK(run.controller->state() == PlayerAppState::Paused);
    CHECK(run.reads.makeSource == readsBefore.makeSource);
    CHECK(run.reads.openLocked == readsBefore.openLocked + 1);
    const auto readsAfterReload = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterReload.carrierReads == readsAfterLoad.carrierReads + 1);
    CHECK(readsAfterReload.lockedReopens == readsAfterLoad.lockedReopens + 1);
    CHECK(run.audioPausedAtZero());
}

TEST_CASE("t14_r16_reload_failure_keeps_a_and_the_locked_carrier",
          "[player][control][source][reopen][reload][failure][r16]") {
    for (const auto kind : {ReopenCarrier::Kind::Project, ReopenCarrier::Kind::Cxc}) {
        CAPTURE(kind == ReopenCarrier::Kind::Project ? "project" : "cxc");
        ReopenCarrier carrier{kind};
        ReopenRun run{carrier.options()};
        cuexis::player::resetPlayerSourceReadCounts();
        REQUIRE(run.loadAudio());
        const auto readsAfterLoad = cuexis::player::playerSourceReadCounts();
        CHECK(readsAfterLoad.carrierReads == 1);
        CHECK(run.chartId() == std::string{firstChartId});
        REQUIRE(run.play());

        // B replaces the locked entry bytes; then the locked entry itself disappears while the
        // ordinary bootstrap keeps resolving to a third valid entry.
        carrier.rewriteCarrier(secondChartId);
        carrier.removeLockedEntry();

        const auto reloaded =
            run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload});
        REQUIRE_FALSE(reloaded.has_value());
        CHECK(errorContext(reloaded.error(), "command") == "reload");
        // A stays published, its output stops and no new run epoch is committed.
        CHECK(run.chartId() == std::string{firstChartId});
        CHECK(run.controller->state() == PlayerAppState::Failed);
        CHECK(run.controller->runEpoch() == 0);
        CHECK_FALSE(run.audioPlaying());
        // The failed Reload attempted exactly one reopen, not a second resolution.
        const auto readsAfterFailure = cuexis::player::playerSourceReadCounts();
        CHECK(readsAfterFailure.carrierReads == readsAfterLoad.carrierReads + 1);
        CHECK(readsAfterFailure.lockedReopens == readsAfterLoad.lockedReopens + 1);

        // Restoring bytes at the locked entry proves the lock: the next Reload reads B at the first
        // resolved entry path instead of following the changed bootstrap to the third entry.
        carrier.rewriteCarrier(secondChartId);
        REQUIRE(
            run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
        CHECK(run.chartId() == std::string{secondChartId});
        CHECK(run.controller->runEpoch() == 1);
        CHECK(run.controller->state() == PlayerAppState::Paused);
        CHECK(cuexis::player::playerSourceReadCounts().carrierReads ==
              readsAfterFailure.carrierReads + 1);
        CHECK(run.audioPausedAtZero());
    }
}

TEST_CASE("t14_r16_first_device_failure_keeps_the_cxc_identity_for_the_recovery_reload",
          "[player][control][source][reopen][entry][recovery][r16][cxc]") {
    ReopenCarrier carrier{ReopenCarrier::Kind::Cxc};
    ReopenRun run{carrier.options()};
    cuexis::player::resetPlayerSourceReadCounts();
    run.renderer.markDeviceLost();
    const auto failed = run.controller->apply(
        PlayerCommand{.kind = PlayerCommandKind::Load, .mode = PlaybackMode::CuexisAudio});
    REQUIRE_FALSE(failed.has_value());
    CHECK(run.controller->state() == PlayerAppState::Failed);
    const auto readsAfterLoad = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterLoad.carrierReads == 1);
    REQUIRE(run.renderer.rebuild().has_value());

    // The disk carrier changes after the failed first install. Reload must reopen the entry the
    // locked locator recorded: a fresh factory resolution (makeSource) would not have to happen at
    // all, so the read counters distinguish the locked reopen from re-resolving the configured
    // path.
    carrier.rewriteCarrier(secondChartId);
    const auto readsBefore = run.reads;
    REQUIRE(run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
    CHECK(run.chartId() == std::string{secondChartId});
    CHECK(run.controller->state() == PlayerAppState::Paused);
    CHECK(run.reads.makeSource == readsBefore.makeSource);
    CHECK(run.reads.openLocked == readsBefore.openLocked + 1);
    const auto readsAfterReload = cuexis::player::playerSourceReadCounts();
    CHECK(readsAfterReload.carrierReads == readsAfterLoad.carrierReads + 1);
    CHECK(readsAfterReload.lockedReopens == readsAfterLoad.lockedReopens + 1);
}

namespace {

// The stage3_project resolution used by the ordinary-startup probe cases. The bootstrap and the
// locked entry path are stable; only the chart bytes at the recorded entry path change.
constexpr std::string_view ordinaryProjectEntry = "charts/stage3_example.cuexis.chart.json";
constexpr std::string_view ordinaryEntryFile = "assets/charts/stage3_example.cuexis.chart.json";
constexpr std::string_view ordinaryFirstChartId = "019f0000-0000-7abc-8def-000000000301";
constexpr std::string_view ordinaryRewrittenChartId = "019f0000-0000-7abc-8def-000000000302";

void rewriteOrdinaryEntryChartId(const std::filesystem::path& project) {
    const auto entry = project / ordinaryEntryFile;
    auto text = readBinaryText(entry);
    replaceTextInString(text, ordinaryFirstChartId, ordinaryRewrittenChartId);
    writeBinaryText(entry, text);
}

} // namespace

TEST_CASE("rr_f506_ordinary_project_startup_resolves_once_and_uses_the_first_read",
          "[player][control][source][rr][f506][startup][project]") {
    TemporaryProject project{"rr-f506-ordinary"};
    PlayerOptions options;
    options.projectPath = project.path();

    cuexis::player::resetPlayerSourceReadCounts();
    auto source = openConfiguredPlaybackSource(options);
    REQUIRE(source.has_value());
    const auto afterResolution = cuexis::player::playerSourceReadCounts();
    // One startup resolution is one ordinary ProjectConfig parse.
    CHECK(afterResolution.carrierReads == 1);
    CHECK(afterResolution.sourceFactoryCalls == 1);
    CHECK(afterResolution.gameplayPackageLoads == 0);
    CHECK(afterResolution.chartTextReads == 0);
    const auto locator = lockedPlaybackSourceLocator(options, *source);
    CHECK(locator.ends_with(std::string{ordinaryProjectEntry}));

    // The bytes on disk change after the single resolution. The startup bundle must prepare from
    // the text that resolution already read: a lazy second read would publish the rewritten chart.
    rewriteOrdinaryEntryChartId(project.path());
    auto bundle =
        cuexis::player::preparePlayerLoadBundle(std::move(*source), PlaybackMode::ChartClock, 0);
    REQUIRE(bundle.has_value());
    REQUIRE(bundle->prepared.contentInfo() != nullptr);
    CHECK(bundle->prepared.contentInfo()->chartId == std::string{ordinaryFirstChartId});
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 1);

    bundle->sourceLocator = locator;
    auto logger = PlayerLogger::create("rr-f506-ordinary-startup");
    REQUIRE(logger.has_value());
    TestPresentationRenderer renderer;
    AudioClipStore store;
    PlayerController controller{renderer, store, 1.0, 0, productionPorts(options), **logger};
    REQUIRE(controller.adoptStartupLoad(std::move(*bundle)).has_value());
    const auto adopted = controller.session().contentInfo();
    REQUIRE(adopted.has_value());
    CHECK(adopted->chartId == std::string{ordinaryFirstChartId});
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 1);
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Play}).has_value());

    // Retry reuses A's prepared content: it does not resolve or read the carrier again.
    const auto beforeRetry = cuexis::player::playerSourceReadCounts();
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Retry}).has_value());
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == beforeRetry.carrierReads);

    // Reload reopens the recorded carrier and entry exactly once, from the current bytes.
    const auto beforeReload = cuexis::player::playerSourceReadCounts();
    REQUIRE(controller.apply(PlayerCommand{.kind = PlayerCommandKind::Reload}).has_value());
    const auto afterReload = cuexis::player::playerSourceReadCounts();
    CHECK(afterReload.carrierReads == beforeReload.carrierReads + 1);
    CHECK(afterReload.lockedReopens == beforeReload.lockedReopens + 1);
    const auto reloaded = controller.session().contentInfo();
    REQUIRE(reloaded.has_value());
    CHECK(reloaded->chartId == std::string{ordinaryRewrittenChartId});
}

TEST_CASE("rr_f506_plain_chart_startup_resolves_once_and_uses_the_first_read",
          "[player][control][source][rr][f506][startup][chart]") {
    const auto temporary =
        std::filesystem::temp_directory_path() / "cuexis-rr-f506-plain-chart.json";
    std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"), temporary,
                               std::filesystem::copy_options::overwrite_existing);
    struct Cleanup final {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code error;
            std::filesystem::remove(path, error);
        }
    } cleanup{temporary};

    PlayerOptions options;
    options.chartPath = temporary;
    cuexis::player::resetPlayerSourceReadCounts();
    auto source = openConfiguredPlaybackSource(options);
    REQUIRE(source.has_value());
    const auto afterResolution = cuexis::player::playerSourceReadCounts();
    CHECK(afterResolution.carrierReads == 1);
    CHECK(afterResolution.chartTextReads == 1);
    CHECK(afterResolution.sourceFactoryCalls == 0);

    // Replace the chart after the one read; preparation must keep the read chart.
    std::filesystem::copy_file(chartPath("stage2_example.cuexis.chart.json"), temporary,
                               std::filesystem::copy_options::overwrite_existing);
    auto bundle =
        cuexis::player::preparePlayerLoadBundle(std::move(*source), PlaybackMode::ChartClock, 0);
    REQUIRE(bundle.has_value());
    REQUIRE(bundle->prepared.contentInfo() != nullptr);
    CHECK(bundle->prepared.contentInfo()->chartId ==
          std::string{"019b0000-0000-7abc-8def-000000000001"});
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 1);
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
namespace {

constexpr std::string_view realtimeCarrierEntry =
    "assets/charts/aa-main.cuexis.chart.json.capsule.5";

[[nodiscard]] auto realtimeCarrierRoot() -> const std::filesystem::path& {
    static const std::filesystem::path root =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests/player/fixtures/realtime-carrier";
    return root;
}

[[nodiscard]] auto compiledCarrierOptions(const std::filesystem::path& carrierRoot)
    -> PlayerOptions {
    PlayerOptions options;
    options.cxcPath = carrierRoot / "candidate.cxc";
    options.candidateEntry = std::string{realtimeCarrierEntry};
    options.gameplayConfiguration = carrierRoot / "gameplay-configuration.json";
    options.gameplayBudget = "131072,64,8192,16384,8192";
    options.executionTestOnly = true;
    return options;
}

// The compiled carrier is prepared by the execution host, whose candidate session advertises the
// v5/gameplay capabilities. The ordinary bundle helper uses the stable capability set, so the probe
// cases prepare the gameplay source with the same candidate set.
[[nodiscard]] auto candidateGameplayCapabilities() -> cuexis::playback::PlaybackCapabilitySet {
    return {.version = 1,
            .ids = {"cuexis.behavior.event.v2", "cuexis.chart.v5", "cuexis.animation.clip.v2",
                    "cuexis.animation.layers.v1", "cuexis.material.snapshot.v1",
                    "cuexis.render.visibility.v1", "cuexis.source.cxt.v2", "cuexis.source.cxc.v1",
                    "cuexis.gameplay.rpa.v1"}};
}

[[nodiscard]] auto preparedChartId(cuexis::playback::PlaybackSource source) -> std::string {
    cuexis::playback::PlaybackSession session{candidateGameplayCapabilities()};
    auto prepared = session.prepareLoad(std::move(source), PlaybackMode::ChartClock);
    if (!prepared) {
        UNSCOPED_INFO(prepared.error().code() << " " << prepared.error().message());
    }
    REQUIRE(prepared.has_value());
    REQUIRE(prepared->contentInfo() != nullptr);
    return prepared->contentInfo()->chartId;
}

// A copy of the compiled carrier in a directory the test may rewrite. RW-F506's candidate branch
// reads the package once to choose the branch and once more to build the source; the observer below
// proves the second read is the one whose result is used.
class TemporaryCompiledCarrier final {
  public:
    TemporaryCompiledCarrier() {
        static unsigned int counter = 0;
        root_ = std::filesystem::temp_directory_path() /
                ("cuexis-rr-f506-carrier-" + std::to_string(++counter));
        std::filesystem::remove_all(root_);
        std::filesystem::create_directories(root_);
        std::filesystem::copy_file(realtimeCarrierRoot() / "candidate.cxc", package(),
                                   std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(realtimeCarrierRoot() / "gameplay-configuration.json",
                                   configuration(),
                                   std::filesystem::copy_options::overwrite_existing);
    }
    ~TemporaryCompiledCarrier() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    TemporaryCompiledCarrier(const TemporaryCompiledCarrier&) = delete;
    auto operator=(const TemporaryCompiledCarrier&) -> TemporaryCompiledCarrier& = delete;

    [[nodiscard]] auto options() const -> PlayerOptions {
        return compiledCarrierOptions(root_);
    }
    [[nodiscard]] auto package() const -> std::filesystem::path {
        return root_ / "candidate.cxc";
    }
    [[nodiscard]] auto directory() const -> const std::filesystem::path& {
        return root_;
    }
    [[nodiscard]] auto hiddenPackage() const -> std::filesystem::path {
        return root_ / "candidate.hidden.cxc";
    }
    [[nodiscard]] auto configuration() const -> std::filesystem::path {
        return root_ / "gameplay-configuration.json";
    }

    void hidePackage() noexcept {
        std::error_code error;
        std::filesystem::rename(package(), hiddenPackage(), error);
        renamed_ = !error;
    }
    [[nodiscard]] auto renamed() const noexcept -> bool {
        return renamed_;
    }

  private:
    std::filesystem::path root_;
    bool renamed_{};
};

void hidePackageAfterSelectionRead(void* context) noexcept {
    static_cast<TemporaryCompiledCarrier*>(context)->hidePackage();
}

// Writes a valid successor CXC that declares the same entry path as the compiled carrier but with
// source-json encoding. Swapping it in after the selection read makes the two reads disagree about
// the branch while both carriers are individually valid.
void writeSourceOnlyGameplayCarrier(const std::filesystem::path& target,
                                    std::string_view entryPath) {
    const auto source = readBinaryText(std::filesystem::path{CUEXIS_SOURCE_DIR} /
                                       "tests/fixtures/gameplay_author/compiled_source.json");
    const auto sourceBytes = entryBytes(source);
    const auto identity = cuexis::core::detail::sha256Hex(sourceBytes);
    std::string project = "{\"format\":\"cuexis.project\",\"version\":1,";
    project += "\"projectId\":\"019f0000-0000-7abc-8def-000000000d90\",";
    project += "\"assetRoots\":[{\"id\":\"main\",\"path\":\"assets\"}],";
    project += "\"entry\":{\"chart\":{\"root\":\"main\",\"path\":\"";
    project += std::string{entryPath}.substr(std::string{"assets/"}.size());
    project += "\"}},";
    project += "\"extensions\":{\"cuexis.gameplay-entry.v2\":{\"entries\":[{";
    project += "\"format\":\"cuexis.gameplay-entry\",\"version\":2,\"path\":\"";
    project += std::string{entryPath};
    project += "\",\"playback\":true,\"entryKind\":\"chart\",\"encoding\":\"source-json\",";
    project += "\"compilerProfile\":\"gameplay.author.beat-us.v1\",\"artifactIdentity\":\"";
    project += identity;
    project += "\"}]}}}";
    const auto emptyIndex = std::string{"{\"format\":\"cuexis.asset-index\",\"version\":1,"
                                        "\"assets\":[],\"extensions\":{}}"};
    CxcWriteRequest request;
    request.entries = {
        CxcWriteEntry{std::string{entryPath}, sourceBytes},
        CxcWriteEntry{"assets/cuexis.asset-index.json", entryBytes(emptyIndex)},
        CxcWriteEntry{"cuexis.project.json", entryBytes(project)},
    };
    request.requiredExtensions.push_back({"cuexis.gameplay-entry.v2", 2});
    auto written = cuexis::cxc::writeGameplayPackage(std::move(request));
    if (!written.hasValue()) {
        for (const auto& diagnostic : written.diagnostics.items()) {
            UNSCOPED_INFO(diagnostic.code()
                          << " " << diagnostic.message() << " " << diagnostic.fieldPath());
        }
    }
    REQUIRE(written.hasValue());
    writeBinaryText(target, std::string{reinterpret_cast<const char*>(written.bytes->data()),
                                        written.bytes->size()});
}

struct CarrierSwap final {
    std::filesystem::path replacement;
    std::filesystem::path target;
    bool swapped{};
};

void swapCarrierAfterSelectionRead(void* context) noexcept {
    auto* swap = static_cast<CarrierSwap*>(context);
    std::error_code error;
    std::filesystem::remove(swap->target, error);
    error.clear();
    std::filesystem::rename(swap->replacement, swap->target, error);
    swap->swapped = !error;
}

} // namespace

TEST_CASE("rr_f506_candidate_compiled_gameplay_entry_reads_the_package_twice",
          "[player][control][source][rr][f506][candidate][gameplay]") {
    const auto options = compiledCarrierOptions(realtimeCarrierRoot());
    cuexis::player::resetPlayerSourceReadCounts();
    auto first = openConfiguredPlaybackSource(options);
    REQUIRE(first.has_value());
    const auto counts = cuexis::player::playerSourceReadCounts();
    // The selection read plus the source-construction read. The second read is the only one whose
    // package content reaches the returned source.
    CHECK(counts.carrierReads == 2);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 1);
    CHECK(counts.lockedReopens == 0);

    const auto firstId = preparedChartId(std::move(*first));

    // The unchanged carrier resolves to the same content identity: the redundant second read does
    // not change the result when the bytes do not change.
    cuexis::player::resetPlayerSourceReadCounts();
    auto second = openConfiguredPlaybackSource(options);
    REQUIRE(second.has_value());
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 2);
    CHECK(preparedChartId(std::move(*second)) == firstId);
}

TEST_CASE("rr_f506_candidate_selection_result_is_not_reused_by_the_source_read",
          "[player][control][source][rr][f506][candidate][gameplay][residual]") {
    TemporaryCompiledCarrier carrier;
    const auto options = carrier.options();
    cuexis::player::resetPlayerSourceReadCounts();
    cuexis::player::setPlayerSourceReadObserver(&hidePackageAfterSelectionRead, &carrier);
    const auto source = openConfiguredPlaybackSource(options);
    cuexis::player::setPlayerSourceReadObserver(nullptr, nullptr);

    // The first package read completed and selected a compiled entry, then the carrier disappeared.
    // A resolver that reused the first result would still return a source; this one fails because
    // the source-construction read is authoritative. This documents the RR-F506 residual (the
    // selection result's package payload is discarded) until a playback factory can consume an
    // already-loaded GameplayPackage.
    REQUIRE(carrier.renamed());
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "playback.source.cxc_invalid");
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 2);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 1);
}

TEST_CASE("rr_f506_candidate_selection_result_is_discarded_when_a_valid_carrier_swaps_encoding",
          "[player][control][source][rr][f506][candidate][gameplay][residual]") {
    TemporaryCompiledCarrier carrier;
    const auto options = carrier.options();
    const auto alternate = carrier.directory() / "alternate-source-json.cxc";
    writeSourceOnlyGameplayCarrier(alternate, realtimeCarrierEntry);

    CarrierSwap swap{alternate, carrier.package()};
    cuexis::player::resetPlayerSourceReadCounts();
    cuexis::player::setPlayerSourceReadObserver(&swapCarrierAfterSelectionRead, &swap);
    auto swapped = openConfiguredPlaybackSource(options);
    cuexis::player::setPlayerSourceReadObserver(nullptr, nullptr);

    REQUIRE(swap.swapped);
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 2);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 1);
    // The first read selected the compiled capsule entry; the second read sees a valid carrier
    // whose same entry path is source-json. Resolution follows the second read and fails the
    // configuration relation instead of decoding the capsule selected by the first read.
    REQUIRE_FALSE(swapped.has_value());
    CHECK(swapped.error().code() == "judgement.execution.relation_invalid");
}
#endif
