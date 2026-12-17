#include "player_control.hpp"
#include "player_log.hpp"
#include "player_source_read_probe.hpp"

#include "fake_audio_transport.hpp"

#include "../support/subprocess_probe.hpp"

#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/cxc/cxc_writer.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/cxc/cxc_gameplay_package.hpp>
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
#include <system_error>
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

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
[[nodiscard]] auto chartFixturePath(std::string_view name) -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests" / "fixtures" / "chart_format_update" /
           "valid" / name;
}
#endif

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

[[nodiscard]] auto uniqueTemporaryPath(std::string_view label, std::string_view extension = {})
    -> std::filesystem::path {
    auto path = cuexis::test_support::uniqueMarkerPath(label);
    if (!extension.empty()) {
        path.replace_extension(extension);
    }
    return path;
}

// Claim a fresh directory atomically. A path observed before the successful create is never
// adopted or removed, and the destructor only reclaims the directory this object created.
class ExclusiveTemporaryDirectory final {
  public:
    explicit ExclusiveTemporaryDirectory(std::string_view label) {
        for (unsigned attempt = 0; attempt < 4096; ++attempt) {
            auto candidate = uniqueTemporaryPath(label);
            candidate.replace_extension();
            std::error_code error;
            if (std::filesystem::create_directory(candidate, error)) {
                path_ = std::move(candidate);
                return;
            }
            if (error && error != std::make_error_code(std::errc::file_exists)) {
                break;
            }
        }
        FAIL("Cannot reserve an isolated temporary directory");
    }

    ~ExclusiveTemporaryDirectory() {
        if (path_.empty()) {
            return;
        }
        std::error_code error;
        std::filesystem::remove_all(path_, error);
    }

    ExclusiveTemporaryDirectory(const ExclusiveTemporaryDirectory&) = delete;
    auto operator=(const ExclusiveTemporaryDirectory&) -> ExclusiveTemporaryDirectory& = delete;

    [[nodiscard]] auto path() const noexcept -> const std::filesystem::path& {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

struct ScopedFileCleanup final {
    std::filesystem::path path;
    ~ScopedFileCleanup() {
        if (path.empty()) {
            return;
        }
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};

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
    const auto temporary = uniqueTemporaryPath("t23-locked-chart", ".json");
    std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"), temporary);
    ScopedFileCleanup cleanup{temporary};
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
    explicit TemporaryProject(std::string_view name)
        : root_(std::string{"player-"} + std::string{name}), project_(root_.path() / "project") {
        std::filesystem::copy(std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" /
                                  "stage3_project",
                              project_, std::filesystem::copy_options::recursive);
        std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"),
                                   project_ / "assets" / "charts" / "other.cuexis.chart.json",
                                   std::filesystem::copy_options::overwrite_existing);
    }
    TemporaryProject(const TemporaryProject&) = delete;
    auto operator=(const TemporaryProject&) -> TemporaryProject& = delete;
    [[nodiscard]] auto path() const -> const std::filesystem::path& {
        return project_;
    }

  private:
    ExclusiveTemporaryDirectory root_;
    std::filesystem::path project_;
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

    explicit ReopenCarrier(Kind kind) : kind_(kind), root_("t14-r16") {
        if (kind_ == Kind::Project) {
            std::filesystem::copy(stage1dProject(), projectRoot(),
                                  std::filesystem::copy_options::recursive);
            options_.projectPath = projectRoot();
        } else {
            writeCxc(projectEntries(stage1dProject(), firstChartId));
            options_.cxcPath = cxcPath();
        }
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
        return root_.path() / "project";
    }
    [[nodiscard]] auto cxcPath() const -> std::filesystem::path {
        return root_.path() / "content.cxc";
    }
    void writeCxc(std::vector<CxcWriteEntry> entries) {
        writeCxcPackage(cxcPath(), std::move(entries));
    }

    Kind kind_;
    ExclusiveTemporaryDirectory root_;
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
    const auto temporary = uniqueTemporaryPath("rr-f506-plain-chart", ".json");
    std::filesystem::copy_file(chartPath("stage1a_example.cuexis.chart.json"), temporary);
    ScopedFileCleanup cleanup{temporary};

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

TEST_CASE("t15_explicit_entry_reuses_the_old_project_bootstrap",
          "[player][control][source][entry][t15]") {
    TemporaryProject project{"t15-explicit-bootstrap"};
    PlayerOptions options;
    options.projectPath = project.path();
    options.entryPath = std::string{ordinaryEntryFile};

    auto source = openConfiguredPlaybackSource(options);
    REQUIRE(source.has_value());
    auto bundle = cuexis::player::preparePlayerLoadBundle(
        std::move(*source), cuexis::playback::PlaybackMode::ChartClock, 0);
    REQUIRE(bundle.has_value());
    REQUIRE(bundle->prepared.contentInfo() != nullptr);
    CHECK(bundle->prepared.contentInfo()->chartId == std::string{ordinaryFirstChartId});
}

TEST_CASE("t15_explicit_entry_undeclared_project_path_is_reported",
          "[player][control][source][entry][t15]") {
    TemporaryProject project{"t15-explicit-missing"};
    PlayerOptions options;
    options.projectPath = project.path();
    options.entryPath = "assets/charts/not-declared.cuexis.chart.json";

    const auto source = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.entry_not_found");
}

TEST_CASE("t15_configured_entry_reopens_only_the_requested_project_or_cxc_chart",
          "[player][control][source][entry][t15][locator]") {
    for (const auto kind : {ReopenCarrier::Kind::Project, ReopenCarrier::Kind::Cxc}) {
        ReopenCarrier carrier{kind};
        auto& options = carrier.options();
        options.entryPath = std::string{lockedChartRel};
        const auto valid = configuredPlaybackSourceLocator(options);
        options.entryPath = "assets/charts/not-declared.cuexis.chart.json";
        const auto missing = configuredPlaybackSourceLocator(options);
        REQUIRE(openConfiguredPlaybackSourceAt(options, valid));
        options.entryPath.reset();
        const auto rejected = openConfiguredPlaybackSourceAt(options, missing);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "player.source.entry_not_found");
    }
}

TEST_CASE("t15_explicit_entry_reload_stays_on_the_original_bootstrap",
          "[player][control][source][entry][t15][reload]") {
    for (const auto kind : {ReopenCarrier::Kind::Project, ReopenCarrier::Kind::Cxc}) {
        ReopenCarrier carrier{kind};
        carrier.options().entryPath = std::string{lockedChartRel};
        ReopenRun run{carrier.options()};
        REQUIRE(run.loadAudio());
        REQUIRE(run.chartId() == firstChartId);
        carrier.rewriteCarrier(secondChartId);
        REQUIRE(run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}));
        CHECK(run.chartId() == secondChartId);
        CHECK(run.controller->state() == PlayerAppState::Paused);
        carrier.removeLockedEntry();
        CHECK_FALSE(run.controller->apply(PlayerCommand{.kind = PlayerCommandKind::Reload}));
        CHECK(run.controller->state() == PlayerAppState::Failed);
    }
}

TEST_CASE("t15_explicit_entry_keeps_the_old_cxc_bootstrap",
          "[player][control][source][entry][t15][cxc]") {
    ReopenCarrier carrier{ReopenCarrier::Kind::Cxc};
    carrier.options().entryPath = std::string{lockedChartRel};

    auto source = openConfiguredPlaybackSource(carrier.options());
    if (!source)
        UNSCOPED_INFO(source.error().code() << " " << source.error().message());
    REQUIRE(source.has_value());
    auto bundle = cuexis::player::preparePlayerLoadBundle(
        std::move(*source), cuexis::playback::PlaybackMode::CuexisAudio, 0);
    if (!bundle) {
        std::size_t depth = 0;
        for (const auto* error = &bundle.error(); error != nullptr; error = error->cause()) {
            UNSCOPED_INFO("bundle.error[" << depth << "]: " << error->code() << " "
                                          << error->message());
            for (const auto& item : error->context()) {
                UNSCOPED_INFO("bundle.error[" << depth << "].context: " << item.key << "="
                                              << item.value);
            }
            ++depth;
        }
    }
    REQUIRE(bundle.has_value());
    REQUIRE(bundle->prepared.contentInfo() != nullptr);
    CHECK(bundle->prepared.contentInfo()->chartId == std::string{firstChartId});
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

[[nodiscard]] auto formalCarrierOptions(const PlayerOptions& sourceOptions) -> PlayerOptions {
    auto options = sourceOptions;
    options.candidateEntry.reset();
    options.entryPath.reset();
    options.gameplayConfiguration.reset();
    options.gameplayBudget.reset();
    options.gameplayPacked.reset();
    options.executionTestOnly = false;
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

struct PreparedCandidateSnapshot final {
    std::string chartId;
    cuexis::playback::PreparedSemanticIdentity semanticIdentity;
};

[[nodiscard]] auto inspectPreparedCandidate(cuexis::playback::PlaybackSource source)
    -> PreparedCandidateSnapshot {
    cuexis::playback::PlaybackSession session{candidateGameplayCapabilities()};
    auto prepared = session.prepareLoad(std::move(source), PlaybackMode::ChartClock);
    if (!prepared) {
        UNSCOPED_INFO(prepared.error().code() << " " << prepared.error().message());
    }
    REQUIRE(prepared.has_value());
    REQUIRE(prepared->contentInfo() != nullptr);
    const auto identity = prepared->semanticIdentity();
    REQUIRE(identity.has_value());
    return {prepared->contentInfo()->chartId, *identity};
}

[[nodiscard]] auto fixtureCandidateSnapshot(const std::filesystem::path& fixturePackage)
    -> PreparedCandidateSnapshot {
    auto options = compiledCarrierOptions(realtimeCarrierRoot());
    options.cxcPath = fixturePackage;
    auto opened = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    if (!opened) {
        UNSCOPED_INFO(opened.error().code() << " " << opened.error().message());
    }
    REQUIRE(opened.has_value());
    CHECK(opened->compiledGameplayEntry);
    return inspectPreparedCandidate(std::move(opened->source));
}

// A copy of the compiled carrier in a directory the test may rewrite. The observer runs after the
// one candidate package read and after the source has been constructed from that snapshot.
class TemporaryCompiledCarrier final {
  public:
    TemporaryCompiledCarrier() : root_("rr-f506-carrier") {
        std::filesystem::copy_file(realtimeCarrierRoot() / "candidate.cxc", package(),
                                   std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(realtimeCarrierRoot() / "gameplay-configuration.json",
                                   configuration(),
                                   std::filesystem::copy_options::overwrite_existing);
    }
    TemporaryCompiledCarrier(const TemporaryCompiledCarrier&) = delete;
    auto operator=(const TemporaryCompiledCarrier&) -> TemporaryCompiledCarrier& = delete;

    [[nodiscard]] auto options() const -> PlayerOptions {
        return compiledCarrierOptions(root_.path());
    }
    [[nodiscard]] auto package() const -> std::filesystem::path {
        return root_.path() / "candidate.cxc";
    }
    [[nodiscard]] auto directory() const -> const std::filesystem::path& {
        return root_.path();
    }
    [[nodiscard]] auto hiddenPackage() const -> std::filesystem::path {
        return root_.path() / "candidate.hidden.cxc";
    }
    [[nodiscard]] auto configuration() const -> std::filesystem::path {
        return root_.path() / "gameplay-configuration.json";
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
    ExclusiveTemporaryDirectory root_;
    bool renamed_{};
};

void hidePackageAfterResolutionRead(void* context) noexcept {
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

void swapCarrierAfterResolutionRead(void* context) noexcept {
    auto* swap = static_cast<CarrierSwap*>(context);
    std::error_code error;
    std::filesystem::remove(swap->target, error);
    error.clear();
    std::filesystem::rename(swap->replacement, swap->target, error);
    swap->swapped = !error;
}

} // namespace

TEST_CASE("rr_f506_candidate_compiled_gameplay_entry_reads_the_package_once",
          "[player][control][source][rr][f506][candidate][gameplay]") {
    const auto options = compiledCarrierOptions(realtimeCarrierRoot());
    cuexis::player::resetPlayerSourceReadCounts();
    auto first = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    REQUIRE(first.has_value());
    CHECK(first->compiledGameplayEntry);
    const auto counts = cuexis::player::playerSourceReadCounts();
    // Selection and source construction consume the same loaded package snapshot.
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
    CHECK(counts.lockedReopens == 0);

    const auto firstId = preparedChartId(std::move(first->source));

    // Each independent startup operation reads the unchanged carrier once.
    cuexis::player::resetPlayerSourceReadCounts();
    auto second = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    REQUIRE(second.has_value());
    CHECK(second->compiledGameplayEntry);
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 1);
    CHECK(cuexis::player::playerSourceReadCounts().gameplayPackageLoads == 1);
    CHECK(preparedChartId(std::move(second->source)) == firstId);
}

TEST_CASE("rr_f506_candidate_source_keeps_the_first_snapshot_after_the_carrier_moves",
          "[player][control][source][rr][f506][candidate][gameplay][residual]") {
    TemporaryCompiledCarrier carrier;
    const auto options = carrier.options();
    cuexis::player::resetPlayerSourceReadCounts();
    cuexis::player::setPlayerSourceReadObserver(&hidePackageAfterResolutionRead, &carrier);
    auto opened = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    cuexis::player::setPlayerSourceReadObserver(nullptr, nullptr);

    // Source construction completed from the one package read before the mutation probe moved the
    // carrier away. No lazy second open may be required to prepare the returned source.
    REQUIRE(carrier.renamed());
    REQUIRE(opened.has_value());
    CHECK(opened->compiledGameplayEntry);
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
    const auto locator = lockedPlaybackSourceLocator(options, opened->source);
    CHECK_FALSE(preparedChartId(std::move(opened->source)).empty());

    // Reload is a separate operation: it reopens the locked configured carrier and observes the
    // current disk state, which is missing after the move.
    const auto beforeReload = cuexis::player::playerSourceReadCounts();
    const auto reloaded = openConfiguredPlaybackSourceAt(options, locator);
    REQUIRE_FALSE(reloaded.has_value());
    CHECK(reloaded.error().code() == "playback.source.cxc_invalid");
    const auto afterReload = cuexis::player::playerSourceReadCounts();
    CHECK(afterReload.carrierReads == beforeReload.carrierReads + 1);
    CHECK(afterReload.gameplayPackageLoads == beforeReload.gameplayPackageLoads + 1);
}

TEST_CASE("rr_f506_candidate_source_uses_the_first_snapshot_when_the_carrier_swaps",
          "[player][control][source][rr][f506][candidate][gameplay][residual]") {
    TemporaryCompiledCarrier carrier;
    const auto options = carrier.options();
    const auto alternate = carrier.directory() / "alternate-source-json.cxc";
    writeSourceOnlyGameplayCarrier(alternate, realtimeCarrierEntry);

    CarrierSwap swap{alternate, carrier.package()};
    cuexis::player::resetPlayerSourceReadCounts();
    cuexis::player::setPlayerSourceReadObserver(&swapCarrierAfterResolutionRead, &swap);
    auto swapped = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    cuexis::player::setPlayerSourceReadObserver(nullptr, nullptr);

    REQUIRE(swap.swapped);
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
    // Resolution stays bound to the compiled capsule selected by the first snapshot even though the
    // same path now names a valid source-json carrier.
    REQUIRE(swapped.has_value());
    CHECK(swapped->compiledGameplayEntry);
    const auto locator = lockedPlaybackSourceLocator(options, swapped->source);
    CHECK_FALSE(preparedChartId(std::move(swapped->source)).empty());

    // A later Reload reads the replacement from disk and applies the unchanged source-only
    // rejection policy.
    const auto beforeReload = cuexis::player::playerSourceReadCounts();
    const auto reloaded = openConfiguredPlaybackSourceAt(options, locator);
    REQUIRE_FALSE(reloaded.has_value());
    CHECK(reloaded.error().code() == "player.source.encoding_unsupported");
    const auto afterReload = cuexis::player::playerSourceReadCounts();
    CHECK(afterReload.carrierReads == beforeReload.carrierReads + 1);
    CHECK(afterReload.gameplayPackageLoads == beforeReload.gameplayPackageLoads + 1);
}

TEST_CASE("rr_f506_candidate_source_reopens_the_valid_compiled_replacement",
          "[player][control][source][rr][f506][candidate][gameplay][replacement]") {
    const auto fixtureA = realtimeCarrierRoot() / "candidate.cxc";
    const auto fixtureB = realtimeCarrierRoot() / "candidate-b.cxc";
    REQUIRE(std::filesystem::is_regular_file(fixtureB));
    const auto expectedA = fixtureCandidateSnapshot(fixtureA);
    const auto expectedB = fixtureCandidateSnapshot(fixtureB);
    CHECK(expectedA.chartId == expectedB.chartId);
    CHECK_FALSE(expectedA.semanticIdentity == expectedB.semanticIdentity);

    TemporaryCompiledCarrier carrier;
    const auto options = carrier.options();
    const auto replacement = carrier.directory() / "candidate-b.cxc";
    std::filesystem::copy_file(fixtureB, replacement,
                               std::filesystem::copy_options::overwrite_existing);
    CarrierSwap swap{replacement, carrier.package()};

    cuexis::player::resetPlayerSourceReadCounts();
    cuexis::player::setPlayerSourceReadObserver(&swapCarrierAfterResolutionRead, &swap);
    auto first = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    cuexis::player::setPlayerSourceReadObserver(nullptr, nullptr);

    REQUIRE(swap.swapped);
    REQUIRE(first.has_value());
    CHECK(first->compiledGameplayEntry);
    const auto afterFirstRead = cuexis::player::playerSourceReadCounts();
    CHECK(afterFirstRead.carrierReads == 1);
    CHECK(afterFirstRead.gameplayPackageLoads == 1);
    CHECK(afterFirstRead.sourceFactoryCalls == 0);
    CHECK(afterFirstRead.lockedReopens == 0);

    const auto locator = lockedPlaybackSourceLocator(options, first->source);
    const auto preparedA = inspectPreparedCandidate(std::move(first->source));
    CHECK(preparedA.chartId == expectedA.chartId);
    CHECK(preparedA.semanticIdentity == expectedA.semanticIdentity);
    CHECK_FALSE(preparedA.semanticIdentity == expectedB.semanticIdentity);
    const auto afterPrepareA = cuexis::player::playerSourceReadCounts();
    CHECK(afterPrepareA.carrierReads == afterFirstRead.carrierReads);
    CHECK(afterPrepareA.gameplayPackageLoads == afterFirstRead.gameplayPackageLoads);
    CHECK(afterPrepareA.sourceFactoryCalls == afterFirstRead.sourceFactoryCalls);
    CHECK(afterPrepareA.lockedReopens == afterFirstRead.lockedReopens);

    const auto beforeReload = cuexis::player::playerSourceReadCounts();
    auto reloaded = openConfiguredPlaybackSourceAt(options, locator);
    const auto afterReload = cuexis::player::playerSourceReadCounts();
    REQUIRE(reloaded.has_value());
    CHECK(afterReload.carrierReads == beforeReload.carrierReads + 1);
    CHECK(afterReload.gameplayPackageLoads == beforeReload.gameplayPackageLoads + 1);
    CHECK(afterReload.sourceFactoryCalls == beforeReload.sourceFactoryCalls);
    CHECK(afterReload.lockedReopens == beforeReload.lockedReopens);

    const auto preparedB = inspectPreparedCandidate(std::move(*reloaded));
    CHECK(preparedB.chartId == expectedB.chartId);
    CHECK(preparedB.semanticIdentity == expectedB.semanticIdentity);
    CHECK_FALSE(preparedB.semanticIdentity == preparedA.semanticIdentity);
    const auto afterPrepareB = cuexis::player::playerSourceReadCounts();
    CHECK(afterPrepareB.carrierReads == afterReload.carrierReads);
    CHECK(afterPrepareB.gameplayPackageLoads == afterReload.gameplayPackageLoads);
    CHECK(afterPrepareB.sourceFactoryCalls == afterReload.sourceFactoryCalls);
    CHECK(afterPrepareB.lockedReopens == afterReload.lockedReopens);
}

TEST_CASE("rr_f506_source_only_candidate_is_rejected_after_one_read",
          "[player][control][source][rr][f506][candidate][gameplay][rejection]") {
    TemporaryCompiledCarrier carrier;
    writeSourceOnlyGameplayCarrier(carrier.package(), realtimeCarrierEntry);
    const auto options = carrier.options();

    cuexis::player::resetPlayerSourceReadCounts();
    const auto source = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.encoding_unsupported");
    CHECK(errorContext(source.error(), "entryPath") == std::string{realtimeCarrierEntry});
    CHECK(errorContext(source.error(), "encoding") == "source-json");
    CHECK(errorContext(source.error(), "releaseId") == "reference-player");
    const auto counts = cuexis::player::playerSourceReadCounts();
    // The stable rejection uses the selected entry from the one package snapshot.
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
}

TEST_CASE("t15_formal_v2_cxc_requires_an_explicit_entry",
          "[player][control][source][entry][t15][candidate][v2]") {
    TemporaryCompiledCarrier carrier;
    const auto options = formalCarrierOptions(carrier.options());

    cuexis::player::resetPlayerSourceReadCounts();
    const auto source = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.entry_required");
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
}

TEST_CASE("t15_formal_v2_cxc_rejects_an_undeclared_entry",
          "[player][control][source][entry][t15][candidate][v2]") {
    TemporaryCompiledCarrier carrier;
    auto options = formalCarrierOptions(carrier.options());
    options.entryPath = "assets/charts/not-declared.cuexis.chart.json";

    cuexis::player::resetPlayerSourceReadCounts();
    const auto source = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.entry_not_found");
    CHECK(errorContext(source.error(), "entryPath") == *options.entryPath);
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
}

TEST_CASE("t15_formal_v2_source_json_is_rejected_without_dev_configuration",
          "[player][control][source][entry][t15][candidate][v2][rejection]") {
    TemporaryCompiledCarrier carrier;
    const auto sourceOnlyPackage = carrier.directory() / "source-only.cxc";
    writeSourceOnlyGameplayCarrier(sourceOnlyPackage, realtimeCarrierEntry);
    auto options = formalCarrierOptions(carrier.options());
    options.cxcPath = sourceOnlyPackage;
    options.entryPath = std::string{realtimeCarrierEntry};

    cuexis::player::resetPlayerSourceReadCounts();
    const auto source = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.encoding_unsupported");
    CHECK(errorContext(source.error(), "entryPath") == std::string{realtimeCarrierEntry});
    CHECK(errorContext(source.error(), "encoding") == "source-json");
    CHECK(errorContext(source.error(), "releaseId") == "reference-player");
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
}

TEST_CASE("rr_f506_gameplay_packed_source_only_is_rejected_after_one_read",
          "[player][control][source][rr][f506][candidate][gameplay][packed][rejection]") {
    TemporaryCompiledCarrier carrier;
    writeSourceOnlyGameplayCarrier(carrier.package(), realtimeCarrierEntry);
    auto options = carrier.options();
    options.gameplayPacked = carrier.directory() / "separate-gameplay.packed";

    cuexis::player::resetPlayerSourceReadCounts();
    const auto source = openConfiguredPlaybackSource(options);
    // --gameplay-packed does not turn a selected source-json successor into an ordinary candidate
    // fallback. The stable rejection still comes from the one selected package snapshot.
    REQUIRE_FALSE(source.has_value());
    CHECK(source.error().code() == "player.source.encoding_unsupported");
    CHECK(errorContext(source.error(), "entryPath") == std::string{realtimeCarrierEntry});
    CHECK(errorContext(source.error(), "encoding") == "source-json");
    CHECK(errorContext(source.error(), "releaseId") == "reference-player");
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
}

TEST_CASE("rr_f506_gameplay_packed_compiled_candidate_resolves_once",
          "[player][control][source][rr][f506][candidate][gameplay][packed][execution]") {
    TemporaryCompiledCarrier carrier;
    auto options = carrier.options();
    // The execution line supplies this path only for a non-compiled fallback source. Opening the
    // compiled candidate must resolve from the one CXC snapshot without touching this file here.
    options.gameplayPacked = carrier.directory() / "not-read-for-compiled-entry.packed";

    cuexis::player::resetPlayerSourceReadCounts();
    auto opened = cuexis::player::openConfiguredPlaybackSourceForLoad(options);
    REQUIRE(opened.has_value());
    CHECK(opened->compiledGameplayEntry);
    const auto counts = cuexis::player::playerSourceReadCounts();
    CHECK(counts.carrierReads == 1);
    CHECK(counts.gameplayPackageLoads == 1);
    CHECK(counts.sourceFactoryCalls == 0);
    CHECK_FALSE(preparedChartId(std::move(opened->source)).empty());
}

TEST_CASE("t15_judge_without_a_release_row_rejects_instead_of_loading",
          "[player][control][source][judge][t15]") {
    const auto options = [] {
        auto value = compiledCarrierOptions(realtimeCarrierRoot());
        value.judge = true;
        return value;
    }();
    const auto opened = openConfiguredPlaybackSourceForLoad(options);
    REQUIRE_FALSE(opened.has_value());
    CHECK(opened.error().code() == "player.judge.profile_unsupported");
}

TEST_CASE("t15_judge_keymap_read_error_is_not_silently_dropped",
          "[player][control][source][judge][t15]") {
    auto options = compiledCarrierOptions(realtimeCarrierRoot());
    options.judge = true;
    options.keymapPath = uniqueTemporaryPath("t15-missing-keymap", ".json");
    REQUIRE_FALSE(std::filesystem::exists(*options.keymapPath));
    const auto opened = openConfiguredPlaybackSourceForLoad(options);
    REQUIRE_FALSE(opened.has_value());
    CHECK(opened.error().code() == "player.judge.keymap_unreadable");
}

TEST_CASE("t15_judge_validates_opened_chart_before_formal_admission",
          "[player][control][source][judge][t15]") {
    PlayerOptions validOptions;
    validOptions.chartPath = chartPath("stage1a_example.cuexis.chart.json");
    validOptions.judge = true;

    cuexis::player::resetPlayerSourceReadCounts();
    const auto valid = openConfiguredPlaybackSource(validOptions);
    REQUIRE_FALSE(valid.has_value());
    CHECK(valid.error().code() == "player.judge.profile_unsupported");
    const auto validReads = cuexis::player::playerSourceReadCounts();
    CHECK(validReads.chartTextReads == 1);
    CHECK(validReads.carrierReads == 1);
    CHECK(validReads.gameplayPackageLoads == 0);
    CHECK(validReads.sourceFactoryCalls == 0);
    CHECK(validReads.lockedReopens == 0);

    const auto malformedPath = uniqueTemporaryPath("t15-judge-malformed-chart", ".json");
    {
        std::ofstream output{malformedPath, std::ios::binary | std::ios::trunc};
        REQUIRE(output);
        output << R"({"format":)";
        REQUIRE(output.good());
    }
    ScopedFileCleanup cleanup{malformedPath};
    PlayerOptions malformedOptions;
    malformedOptions.chartPath = malformedPath;
    malformedOptions.judge = true;

    cuexis::player::resetPlayerSourceReadCounts();
    const auto malformed = openConfiguredPlaybackSource(malformedOptions);
    REQUIRE_FALSE(malformed.has_value());
    CHECK(malformed.error().code() == "playback.chart.load_failed");
    CHECK(errorContext(malformed.error(), "diagnostic_code") == "json.parse.syntax_error");
    const auto malformedReads = cuexis::player::playerSourceReadCounts();
    CHECK(malformedReads.chartTextReads == 1);
    CHECK(malformedReads.carrierReads == 1);
    CHECK(malformedReads.gameplayPackageLoads == 0);
    CHECK(malformedReads.sourceFactoryCalls == 0);
    CHECK(malformedReads.lockedReopens == 0);
}

TEST_CASE("t15_judge_main_music_project_uses_auto_mode_and_empty_support_table",
          "[player][control][source][judge][t15][music]") {
    PlayerOptions audioProject;
    audioProject.projectPath = stage1dProject();
    audioProject.judge = true;

    cuexis::player::resetPlayerSourceReadCounts();
    const auto positive = openConfiguredPlaybackSource(audioProject);
    REQUIRE_FALSE(positive.has_value());
    CHECK(positive.error().code() == "player.judge.profile_unsupported");
    CHECK(errorContext(positive.error(), "source_kind") == "project");
    CHECK(errorContext(positive.error(), "clock") == "audio");
    const auto projectReads = cuexis::player::playerSourceReadCounts();
    CHECK(projectReads.carrierReads == 1);
    CHECK(projectReads.sourceFactoryCalls == 1);
    CHECK(projectReads.chartTextReads == 0);
    CHECK(projectReads.gameplayPackageLoads == 0);
    CHECK(projectReads.lockedReopens == 0);

    // An explicit ChartClock request is a real mode mismatch; automatic mode detection must not
    // collapse every content_mismatch into the empty formal support table's unsupported result.
    auto explicitChart = audioProject;
    explicitChart.clock = cuexis::player::PlayerClockOption::Chart;
    cuexis::player::resetPlayerSourceReadCounts();
    const auto mismatch = openConfiguredPlaybackSource(explicitChart);
    REQUIRE_FALSE(mismatch.has_value());
    CHECK(mismatch.error().code() == "playback.mode.content_mismatch");
    CHECK(cuexis::player::playerSourceReadCounts().carrierReads == 1);

    // A real main-music project with a broken Reader input keeps the Reader diagnostic.
    ReopenCarrier carrier{ReopenCarrier::Kind::Project};
    const auto brokenChart = carrier.options().projectPath.value() / lockedChartRel;
    {
        std::ofstream output{brokenChart, std::ios::binary | std::ios::trunc};
        REQUIRE(output);
        output << R"({"format":)";
        REQUIRE(output.good());
    }
    auto brokenOptions = carrier.options();
    brokenOptions.judge = true;
    cuexis::player::resetPlayerSourceReadCounts();
    const auto broken = openConfiguredPlaybackSource(brokenOptions);
    REQUIRE_FALSE(broken.has_value());
    CHECK(broken.error().code() == "playback.chart.load_failed");
    CHECK(errorContext(broken.error(), "diagnostic_code") == "json.parse.syntax_error");
    const auto brokenReads = cuexis::player::playerSourceReadCounts();
    CHECK(brokenReads.carrierReads == 1);
    CHECK(brokenReads.sourceFactoryCalls == 1);
    CHECK(brokenReads.chartTextReads == 0);
    CHECK(brokenReads.gameplayPackageLoads == 0);
    CHECK(brokenReads.lockedReopens == 0);
}

TEST_CASE("t15_judge_auto_mode_validates_required_main_music_assets",
          "[player][control][source][judge][t15][music]") {
    // The same valid Chart has main music when opened on its own, but has no project asset index.
    PlayerOptions options;
    options.chartPath = stage1dProject() / lockedChartRel;
    options.judge = true;

    cuexis::player::resetPlayerSourceReadCounts();
    const auto result = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code() == "playback.content.asset_database_missing");
    const auto reads = cuexis::player::playerSourceReadCounts();
    CHECK(reads.chartTextReads == 1);
    CHECK(reads.carrierReads == 1);
    CHECK(reads.gameplayPackageLoads == 0);
    CHECK(reads.sourceFactoryCalls == 0);
    CHECK(reads.lockedReopens == 0);
}

TEST_CASE("t15_judge_auto_mode_keeps_v3_capabilities_before_admission",
          "[player][control][source][judge][t15][v3]") {
    PlayerOptions options;
    options.chartPath = chartPath("stage2_example.cuexis.chart.json");
    options.judge = true;

    const auto result = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code() == "player.judge.profile_unsupported");
}

TEST_CASE("t15_judge_auto_mode_keeps_v4_capabilities_before_admission",
          "[player][control][source][judge][t15][v4]") {
    PlayerOptions options;
    options.chartPath = chartFixturePath("chart_v4_static_migration.json");
    options.judge = true;

    const auto result = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code() == "player.judge.profile_unsupported");
}

TEST_CASE("t15_judge_candidate_v5_uses_candidate_capabilities",
          "[player][control][source][judge][t15][candidate][v5]") {
    TemporaryCompiledCarrier carrier;
    auto options = carrier.options();
    options.judge = true;

    cuexis::player::resetPlayerSourceReadCounts();
    const auto result = openConfiguredPlaybackSource(options);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code() == "player.judge.profile_unsupported");
    const auto reads = cuexis::player::playerSourceReadCounts();
    CHECK(reads.carrierReads == 1);
    CHECK(reads.gameplayPackageLoads == 1);
    CHECK(reads.sourceFactoryCalls == 0);
    CHECK(reads.lockedReopens == 0);
}
#endif
