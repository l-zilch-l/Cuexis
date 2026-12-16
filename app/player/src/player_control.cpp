#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#endif
#include "player_control.hpp"

#include "player_control_internal.hpp"
#include "player_keymap.hpp"
#include "player_log.hpp"
#if defined(CUEXIS_PLAYER_SOURCE_READ_PROBE)
#include "player_source_read_probe.hpp"
#endif

#include <cuexis/filesystem/secure_file.hpp>
#include <cuexis/playback/frame_layout_access.hpp>
#include <cuexis/playback/source_credential_access.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#if defined(CUEXIS_PLAYER_TEST_HOOKS) && !defined(NDEBUG) &&                                       \
    defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#define CUEXIS_PLAYER_PROCESS_SOURCE_PROBE 1
#include <atomic>
#endif

#if defined(CUEXIS_PLAYER_SOURCE_READ_PROBE)
#define CUEXIS_PLAYER_NOTE_SOURCE_READ(kind)                                                       \
    ::cuexis::player::notePlayerSourceRead(::cuexis::player::PlayerSourceReadKind::kind)
#elif defined(CUEXIS_PLAYER_PROCESS_SOURCE_PROBE)
#define CUEXIS_PLAYER_NOTE_SOURCE_READ(kind) ::cuexis::player::notePlayerTestHookSourceRead()
#else
#define CUEXIS_PLAYER_NOTE_SOURCE_READ(kind) static_cast<void>(0)
#endif

namespace cuexis::player {

#if defined(CUEXIS_PLAYER_SOURCE_READ_PROBE)
namespace {
PlayerSourceReadCounts sourceReadCounts;
PlayerSourceReadObserver sourceReadObserver = nullptr;
void* sourceReadObserverContext = nullptr;
} // namespace

void notePlayerSourceRead(PlayerSourceReadKind kind) noexcept {
    ++sourceReadCounts.carrierReads;
    switch (kind) {
    case PlayerSourceReadKind::Carrier:
        break;
    case PlayerSourceReadKind::GameplayPackage:
        ++sourceReadCounts.gameplayPackageLoads;
        if (sourceReadObserver != nullptr) {
            sourceReadObserver(sourceReadObserverContext);
        }
        break;
    case PlayerSourceReadKind::SourceFactory:
        ++sourceReadCounts.sourceFactoryCalls;
        break;
    case PlayerSourceReadKind::ChartText:
        ++sourceReadCounts.chartTextReads;
        break;
    case PlayerSourceReadKind::LockedReopen:
        ++sourceReadCounts.lockedReopens;
        break;
    }
}

void setPlayerSourceReadObserver(PlayerSourceReadObserver observer, void* context) noexcept {
    sourceReadObserver = observer;
    sourceReadObserverContext = context;
}

void resetPlayerSourceReadCounts() noexcept {
    sourceReadCounts = {};
}

auto playerSourceReadCounts() noexcept -> PlayerSourceReadCounts {
    return sourceReadCounts;
}
#endif

#if defined(CUEXIS_PLAYER_PROCESS_SOURCE_PROBE)
namespace {
std::atomic<std::uint64_t> testHookSourceReads{};
} // namespace

// Candidate Debug process observation at the same source-resolution events used by the
// control-test probe. Release builds compile this counter and its call sites out.
void notePlayerTestHookSourceRead() noexcept {
    testHookSourceReads.fetch_add(1, std::memory_order_relaxed);
}

[[nodiscard]] auto playerTestHookSourceReadCount() noexcept -> std::uint64_t {
    return testHookSourceReads.load(std::memory_order_relaxed);
}
#endif

namespace {

using control_internal::TransactionGuard;

constexpr std::size_t chartInputMaxBytes = 16U * 1024U * 1024U;

[[nodiscard]] auto configuredEntry(const PlayerOptions& options)
    -> const std::optional<std::string>* {
    if (options.candidateEntry)
        return &options.candidateEntry;
    if (options.entryPath)
        return &options.entryPath;
    return nullptr;
}

[[nodiscard]] auto judgementIdentity(const PlayerOptions& options) -> PlayerContentIdentity {
    PlayerContentIdentity identity;
    if (options.chartPath)
        identity.sourceKind = "chart";
    else if (options.projectPath)
        identity.sourceKind = "project";
    else if (options.cxcPath)
        identity.sourceKind = "cxc";
    if (options.clock) {
        switch (*options.clock) {
        case PlayerClockOption::Chart:
            identity.clock = "chart";
            break;
        case PlayerClockOption::Host:
            identity.clock = "host";
            break;
        case PlayerClockOption::Audio:
            identity.clock = "audio";
            break;
        }
    }
    return identity;
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
[[nodiscard]] auto explicitJudgementValidationMode(const PlayerOptions& options) noexcept
    -> std::optional<playback::PlaybackMode> {
    if (options.clock) {
        switch (*options.clock) {
        case PlayerClockOption::Host:
            return playback::PlaybackMode::HostClock;
        case PlayerClockOption::Audio:
            return playback::PlaybackMode::CuexisAudio;
        case PlayerClockOption::Chart:
            return playback::PlaybackMode::ChartClock;
        }
    }
    if (options.audioSmokeTest)
        return playback::PlaybackMode::CuexisAudio;
    return std::nullopt;
}

[[nodiscard]] auto judgementValidationCapabilities() -> playback::PlaybackCapabilitySet {
    // Candidate builds validate the already-opened source with the same candidate capabilities as
    // the realtime player. The stable default session would reject valid v5/compiled content.
    return {.version = 1,
            .ids = {std::string{playback::capabilityAnimationClipV1},
                    std::string{playback::capabilityAnimationLayersV1},
                    std::string{playback::capabilityBehaviorEventV1},
                    std::string{playback::capabilityChartV3},
                    std::string{playback::capabilityChartV4},
                    std::string{playback::capabilityMaterialSnapshotV1},
                    std::string{playback::capabilityRenderVisibilityV1},
                    std::string{playback::capabilitySourceCxcV1},
                    std::string{playback::capabilitySourceCxtV1},
                    std::string{playback::capabilityShaderAssetV1},
                    std::string{playback::capabilityMaterialParameterizedV1},
                    std::string{playback::capabilityBehaviorEventV2}, "cuexis.chart.v5",
                    "cuexis.animation.clip.v2", "cuexis.source.cxt.v2", "cuexis.gameplay.rpa.v1"}};
}

[[nodiscard]] auto formalJudgementRejection(const PlayerOptions& options,
                                            std::optional<playback::PlaybackMode> preparedMode = {})
    -> core::Error {
    // The release support table is deliberately empty until a measured row is registered. The
    // keymap is still parsed here so an explicitly requested file cannot be silently ignored.
    auto identity = judgementIdentity(options);
    if (!options.clock && preparedMode) {
        switch (*preparedMode) {
        case playback::PlaybackMode::ChartClock:
            identity.clock = "chart";
            break;
        case playback::PlaybackMode::HostClock:
            identity.clock = "host";
            break;
        case playback::PlaybackMode::CuexisAudio:
            identity.clock = "audio";
            break;
        }
    }
    auto admitted = admitPlayerJudgement(std::move(identity), {}, options.keymapPath,
                                         formalPlayerSupportRows());
    if (!admitted)
        return std::move(admitted.error());
    // No formal gameplay host has been wired for a table row yet. Do not turn an admitted request
    // into ordinary playback; retain the explicit unsupported result until that host exists.
    return core::Error{"player.judge.profile_unsupported",
                       "Formal judgement execution is not available"};
}
#endif

[[nodiscard]] auto rejectUnsupportedJudgement(const PlayerOptions& options) -> core::Result<void> {
    if (!options.judge)
        return {};
#if !defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    return core::unexpected(core::Error{"player.candidate.disabled",
                                        "Formal judgement is not compiled into this Player"});
#else
    return core::unexpected(formalJudgementRejection(options));
#endif
}

[[nodiscard]] auto finishOpenedSource(const PlayerOptions& options, PlayerOpenedSource opened,
                                      bool checkJudgement) -> core::Result<PlayerOpenedSource> {
#if !defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (options.entryPath && (options.projectPath || options.cxcPath)) {
        auto resolved = playback::detail::SourceCredentialAccess::credential(opened.source);
        if (!resolved)
            return core::unexpected(std::move(resolved.error()));
        if (resolved->entryPath != *options.entryPath)
            return core::unexpected(core::Error{"player.source.entry_not_found",
                                                "The requested entry is not declared by the source"}
                                        .withContext("entryPath", *options.entryPath));
    }
#endif
    if (checkJudgement) {
        if (auto accepted = rejectUnsupportedJudgement(options); !accepted)
            return core::unexpected(std::move(accepted.error()));
    }
    return opened;
}

[[nodiscard]] auto errorContext(const core::Error& error, std::string_view key)
    -> std::string_view {
    for (const auto& item : error.context()) {
        if (item.key == key)
            return item.value;
    }
    return {};
}

[[nodiscard]] auto entryNotFound(core::Error cause, std::string_view entryPath) -> core::Error {
    return core::Error{"player.source.entry_not_found",
                       "The requested entry is not declared by the source"}
        .withContext("entryPath", std::string{entryPath})
        .withCause(std::move(cause));
}

[[nodiscard]] auto mapMissingEntry(core::Error error, std::string_view entryPath) -> core::Error {
    const auto reason = errorContext(error, "reason");
    if (reason == "entry_not_declared")
        return entryNotFound(std::move(error), entryPath);
    if (reason == "entry_required") {
        return core::Error{"player.source.entry_required",
                           "The source requires an explicit entry path"}
            .withCause(std::move(error));
    }
    // Only a pure missing-entry diagnostic is a selection miss. A malformed extension, an invalid
    // identity or another Reader failure keeps its original code and details.
    bool missingEntry = error.code() == "playback.source.entry_document_missing";
    bool readerFailure = false;
    for (const auto& item : error.context()) {
        if (item.key != "diagnostic_code")
            continue;
        if (item.value == "cxc.chart_entry.entry_missing" ||
            item.value == "cxc.candidate.entry_missing" ||
            item.value == "cxc.chart_entry.extension_missing") {
            missingEntry = true;
        } else if (!item.value.empty()) {
            readerFailure = true;
        }
    }
    return missingEntry && !readerFailure ? entryNotFound(std::move(error), entryPath) : error;
}

[[nodiscard]] auto clockModeFor(playback::PlaybackMode mode) -> player_support::PlaybackClockMode {
    switch (mode) {
    case playback::PlaybackMode::CuexisAudio:
        return player_support::PlaybackClockMode::CuexisAudio;
    case playback::PlaybackMode::HostClock:
        return player_support::PlaybackClockMode::HostClock;
    case playback::PlaybackMode::ChartClock:
        return player_support::PlaybackClockMode::ChartClock;
    }
    return player_support::PlaybackClockMode::ChartClock;
}

[[nodiscard]] auto readBoundedFile(const std::filesystem::path& path,
                                   const std::filesystem::path& root, std::size_t maxBytes,
                                   std::string_view errorPrefix, std::string_view description)
    -> core::Result<std::string> {
    const auto prefix = std::string{errorPrefix};
    auto contents = filesystem::readBoundedTextFile(
        path, {.root = root,
               .maxBytes = maxBytes,
               .errors = {.rootUnavailable = prefix + ".open_failed",
                          .rootChanged = prefix + ".root_changed",
                          .openFailed = prefix + ".open_failed",
                          .outsideRoot = prefix + ".outside_root",
                          .notRegular = prefix + ".open_failed",
                          .tooLarge = prefix + ".file_too_large",
                          .readFailed = prefix + ".read_failed",
                          .changedDuringRead = prefix + ".changed_during_read"}});
    if (!contents) {
        return core::unexpected(
            std::move(contents.error()).withContext("description", std::string{description}));
    }
    return std::move(contents->text);
}
} // namespace

auto unsupportedSourceEncodingError(std::string_view entryPath, std::string_view encoding,
                                    std::string_view releaseId) -> core::Error {
    return core::Error{"player.source.encoding_unsupported",
                       "Reference Player does not admit a pure-source successor CXC entry"}
        .withContext("entryPath", std::string{entryPath})
        .withContext("encoding", std::string{encoding})
        .withContext("releaseId", std::string{releaseId});
}

namespace {

auto openConfiguredPlaybackSourceForLoadImpl(const PlayerOptions& options, bool checkJudgement)
    -> core::Result<PlayerOpenedSource> {
#if !defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Only a development request goes through the disabled candidate entry points. An ordinary
    // --entry is checked against the bootstrap resolved by the reader below.
    const auto* requestedEntry = options.candidateEntry ? &options.candidateEntry : nullptr;
#else
    const auto* requestedEntry = configuredEntry(options);
    std::optional<PlayerGameplayProfile> gameplayProfile;
    const playback::GameplayConfiguration* gameplayConfiguration = nullptr;
    playback::GameplayConfigurationDecodeBudget metadataBudget{};
    playback::GameplayGraphDecodeBudget graphBudget{};
    if (options.gameplayConfiguration) {
        auto profile = readPlayerGameplay(options);
        if (!profile)
            return core::unexpected(std::move(profile.error()));
        gameplayProfile = std::move(*profile);
        gameplayConfiguration = &gameplayProfile->configuration;
        const auto& b = gameplayProfile->budget;
        metadataBudget = b;
        graphBudget = playback::GameplayGraphDecodeBudget{b.maxBytes,
                                                          b.maxDepth,
                                                          b.maxStringBytes,
                                                          b.maxValues,
                                                          b.maxContainerElements,
                                                          b.maxContainerElements,
                                                          b.maxStringBytes};
        // A separate --gameplay-packed file keeps the ordinary Project candidate fallback. Only
        // the no-packed path constructs a gameplay source directly from the Project.
        if (!options.cxcPath && !options.gameplayPacked) {
            if (requestedEntry == nullptr) {
                return core::unexpected(
                    core::Error{"player.source.entry_required",
                                "Gameplay content requires an explicit entry path"});
            }
            CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
            auto source = playback::experimental::fromFilesystemGameplayEntry(
                *options.projectPath, **requestedEntry, *gameplayConfiguration, b, graphBudget,
                playback::GameplayPrepareIntent::Presentation);
            if (!source)
                return core::unexpected(std::move(source.error()));
            return finishOpenedSource(options, PlayerOpenedSource{std::move(*source), false},
                                      checkJudgement);
        }
    }
#endif
    if (options.cxcPath) {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
        auto resolved = playback::detail::SourceCredentialAccess::resolveCxcFileCandidate(
            *options.cxcPath, requestedEntry == nullptr ? std::string_view{} : **requestedEntry,
            gameplayConfiguration, metadataBudget, graphBudget,
            playback::GameplayPrepareIntent::Presentation, options.gameplayPacked.has_value());
        // The resolver owns the single carrier load. Recording the event afterwards lets the
        // mutation probe hide or replace the carrier only after source construction is complete.
        CUEXIS_PLAYER_NOTE_SOURCE_READ(GameplayPackage);
        if (!resolved) {
            auto error = std::move(resolved.error());
            if (requestedEntry != nullptr || errorContext(error, "reason") == "entry_required")
                return core::unexpected(mapMissingEntry(
                    std::move(error), requestedEntry == nullptr ? "" : **requestedEntry));
            return core::unexpected(std::move(error));
        }
        if (resolved->sourceJsonEntry) {
            // Keep the reference Player's established rejection code and contexts, but do not
            // reopen the package that supplied the selection.
            return core::unexpected(unsupportedSourceEncodingError(
                resolved->entryPath, "source-json", "reference-player"));
        }
        if (!resolved->source) {
            return core::unexpected(core::Error{"playback.gameplay.invalid",
                                                "Gameplay source resolution produced no source"});
        }
        return finishOpenedSource(
            options,
            PlayerOpenedSource{std::move(*resolved->source), resolved->compiledGameplayEntry},
            checkJudgement);
#else
        CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
        auto source =
            requestedEntry != nullptr
                ? playback::PlaybackSource::fromCxcFileEntry(*options.cxcPath, **requestedEntry)
                : playback::PlaybackSource::fromCxcFile(*options.cxcPath);
        if (!source) {
            if (requestedEntry != nullptr)
                return core::unexpected(
                    mapMissingEntry(std::move(source.error()), **requestedEntry));
            return core::unexpected(std::move(source.error()));
        }
        return finishOpenedSource(options, PlayerOpenedSource{std::move(*source), false},
                                  checkJudgement);
#endif
    }
    if (options.projectPath.has_value()) {
        CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
        auto source = requestedEntry != nullptr
                          ? playback::PlaybackSource::fromFilesystemProjectEntry(
                                *options.projectPath, **requestedEntry)
                          : playback::PlaybackSource::fromFilesystemProject(*options.projectPath);
        if (!source) {
            auto error = std::move(source.error());
            if (requestedEntry != nullptr && (error.code() == "playback.candidate.entry_invalid" ||
                                              error.code() == "playback.candidate.invalid"))
                return core::unexpected(mapMissingEntry(std::move(error), **requestedEntry));
            return core::unexpected(core::Error{"player.project.load_failed",
                                                "Filesystem Playback source loading failed"}
                                        .withCause(std::move(error)));
        }
        return finishOpenedSource(options, PlayerOpenedSource{std::move(*source), false},
                                  checkJudgement);
    }
    const auto chartPath = *options.chartPath;
    const auto chartRoot =
        chartPath.parent_path().empty() ? std::filesystem::path{"."} : chartPath.parent_path();
    CUEXIS_PLAYER_NOTE_SOURCE_READ(ChartText);
    auto chartText =
        readBoundedFile(chartPath, chartRoot, chartInputMaxBytes, "player.chart", "chart");
    if (!chartText) {
        return core::unexpected(std::move(chartText.error()));
    }
    auto source = playback::PlaybackSource::fromChartText(std::move(*chartText));
    if (!source)
        return core::unexpected(std::move(source.error()));
    return finishOpenedSource(options, PlayerOpenedSource{std::move(*source), false},
                              checkJudgement);
}

} // namespace

auto openConfiguredPlaybackSourceForLoad(const PlayerOptions& options)
    -> core::Result<PlayerOpenedSource> {
    return openConfiguredPlaybackSourceForLoadImpl(options, true);
}

auto openConfiguredPlaybackSource(const PlayerOptions& options)
    -> core::Result<playback::PlaybackSource> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (options.judge) {
        // Validate the already-opened in-memory source before consulting the formal support table.
        // Source and prepare errors take precedence over an unsupported profile.
        auto opened = openConfiguredPlaybackSourceForLoadImpl(options, false);
        if (!opened)
            return core::unexpected(std::move(opened.error()));
        const auto mode = explicitJudgementValidationMode(options);
        if (!mode)
            playback::detail::SourceCredentialAccess::selectModeOnNextLoad(opened->source);
        playback::PlaybackSession session{judgementValidationCapabilities()};
        auto prepared = session.prepareLoad(std::move(opened->source),
                                            mode.value_or(playback::PlaybackMode::ChartClock));
        if (!prepared)
            return core::unexpected(std::move(prepared.error()));
        const auto* contentInfo = prepared->contentInfo();
        return core::unexpected(formalJudgementRejection(
            options,
            contentInfo ? std::optional<playback::PlaybackMode>{contentInfo->mode} : std::nullopt));
    }
#endif
    auto opened = openConfiguredPlaybackSourceForLoad(options);
    if (!opened)
        return core::unexpected(std::move(opened.error()));
    return std::move(opened->source);
}

namespace {

struct PlaybackSourceLocator final {
    std::string kind;
    std::string path;
    // Explicit candidate/gameplay entry selected by the command line.
    std::optional<std::string> candidateEntry;
    // Ordinary --entry still needs validation against the carrier when first opened.
    std::optional<std::string> requestedEntry;
    // First actually resolved entry recorded by the file Project or file CXC factory.
    std::optional<std::string> resolvedEntry;
};

[[nodiscard]] auto parsePlaybackSourceLocator(std::string_view text) -> PlaybackSourceLocator {
    PlaybackSourceLocator parsed;
    const auto colon = text.find(':');
    if (colon == std::string_view::npos) {
        return parsed;
    }
    parsed.kind = std::string{text.substr(0, colon)};
    auto rest = text.substr(colon + 1);
    constexpr std::string_view candidateMarker = "|candidate:";
    constexpr std::string_view requestedMarker = "|requested:";
    constexpr std::string_view resolvedMarker = "|entry:";
    const auto pathEnd = std::min(
        {rest.find(candidateMarker), rest.find(requestedMarker), rest.find(resolvedMarker)});
    parsed.path = std::string{rest.substr(0, pathEnd)};
    if (pathEnd != std::string_view::npos) {
        const auto suffix = rest.substr(pathEnd);
        if (suffix.starts_with(candidateMarker)) {
            parsed.candidateEntry = std::string{suffix.substr(candidateMarker.size())};
        } else if (suffix.starts_with(requestedMarker)) {
            parsed.requestedEntry = std::string{suffix.substr(requestedMarker.size())};
        } else {
            parsed.resolvedEntry = std::string{suffix.substr(resolvedMarker.size())};
        }
    }
    return parsed;
}

[[nodiscard]] auto locatorKindText(const PlayerOptions& options, std::string_view carrier) {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (options.gameplayConfiguration && !options.gameplayPacked) {
        return std::string{"gameplay-"} + std::string{carrier};
    }
#else
    static_cast<void>(options);
#endif
    return std::string{carrier};
}

} // namespace

auto configuredPlaybackSourceLocator(const PlayerOptions& options) -> std::string {
    const auto withEntry = [&options](std::string text) {
        const auto* entry = configuredEntry(options);
        if (entry != nullptr) {
            text += options.candidateEntry ? "|candidate:" : "|requested:";
            text += **entry;
        }
        return text;
    };
    if (options.cxcPath.has_value()) {
        return withEntry(locatorKindText(options, "cxc") + ":" + options.cxcPath->generic_string());
    }
    if (options.projectPath.has_value()) {
        return withEntry(locatorKindText(options, "project") + ":" +
                         options.projectPath->generic_string());
    }
    return "chart:" + options.chartPath->generic_string();
}

auto lockedPlaybackSourceLocator(const PlayerOptions& options,
                                 const playback::PlaybackSource& source) -> std::string {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Candidate gameplay carriers carry their own entry selection and the recorded credential does
    // not describe them; keep the configured identity for that experimental path.
    if (options.gameplayConfiguration && !options.gameplayPacked) {
        return configuredPlaybackSourceLocator(options);
    }
#endif
    // Only a candidate selection needs the candidate factory. The ordinary bootstrap, including
    // an explicit --entry naming that chart, must reopen by its resolved path after a disk edit.
    if (options.candidateEntry) {
        return configuredPlaybackSourceLocator(options);
    }
    const auto credential = playback::detail::SourceCredentialAccess::credential(source);
    if (!credential || credential->carrier == playback::detail::SourceCarrierKind::None ||
        credential->locator.empty() || credential->entryPath.empty() ||
        (options.entryPath && *options.entryPath != credential->entryPath)) {
        return configuredPlaybackSourceLocator(options);
    }
    const std::string_view carrier =
        credential->carrier == playback::detail::SourceCarrierKind::Project ? "project" : "cxc";
    std::string text{carrier};
    text += ':';
    text += credential->locator;
    text += "|entry:";
    text += credential->entryPath;
    return text;
}

auto openConfiguredPlaybackSourceAt(const PlayerOptions& options, std::string_view locator)
    -> core::Result<playback::PlaybackSource> {
    const auto parsed = parsePlaybackSourceLocator(locator);
    auto carrier = parsed.kind;
    constexpr std::string_view gameplayPrefix = "gameplay-";
    if (carrier.starts_with(gameplayPrefix)) {
        carrier.erase(0, gameplayPrefix.size());
    }
    if (parsed.path.empty() || (carrier != "project" && carrier != "cxc" && carrier != "chart")) {
        return core::unexpected(
            core::Error{"player.source.locator_invalid", "The locked source locator is malformed"});
    }

    if (parsed.resolvedEntry.has_value()) {
        if (carrier != "project" && carrier != "cxc") {
            return core::unexpected(
                core::Error{"player.source.locator_invalid",
                            "The locked source locator has no reopenable file carrier"});
        }
        playback::detail::SourceCredential credential;
        credential.carrier = carrier == "project" ? playback::detail::SourceCarrierKind::Project
                                                  : playback::detail::SourceCarrierKind::Cxc;
        credential.locator = parsed.path;
        credential.entryPath = *parsed.resolvedEntry;
        // Reopen the recorded carrier and entry from the current bytes; a changed bootstrap cannot
        // redirect the source. The factory owns the ordinary validation and diagnostics.
        CUEXIS_PLAYER_NOTE_SOURCE_READ(LockedReopen);
        return playback::detail::SourceCredentialAccess::reopen(credential);
    }

    // Reopen from the locator, not from the currently configured paths. The pinned options keep
    // the non-source configuration (gameplay budgets, correction, etc.) but replace every source
    // selection with the locked value.
    PlayerOptions pinned = options;
    pinned.chartPath.reset();
    pinned.projectPath.reset();
    pinned.cxcPath.reset();
    pinned.candidateEntry = parsed.candidateEntry;
    pinned.entryPath = parsed.requestedEntry;
    if (carrier == "project") {
        pinned.projectPath = std::filesystem::path{parsed.path};
    } else if (carrier == "cxc") {
        pinned.cxcPath = std::filesystem::path{parsed.path};
    } else {
        pinned.chartPath = std::filesystem::path{parsed.path};
    }
    return openConfiguredPlaybackSource(pinned);
}
auto playerInputActionName(PlayerInputAction action) -> std::string_view {
    switch (action) {
    case PlayerInputAction::PlayPause:
        return "play_pause";
    case PlayerInputAction::Stop:
        return "stop";
    case PlayerInputAction::SeekBackward:
        return "seek_backward";
    case PlayerInputAction::SeekForward:
        return "seek_forward";
    case PlayerInputAction::Reload:
        return "reload";
    case PlayerInputAction::Rebuild:
        return "rebuild";
    case PlayerInputAction::Quit:
        return "quit";
    case PlayerInputAction::Retry:
        return "retry";
    }
    return "unknown";
}

auto playerCommandForInput(PlayerInputAction action, player_support::PlayerAppState state,
                           double currentChartTimeMs) -> PlayerCommand {
    PlayerCommand command;
    switch (action) {
    case PlayerInputAction::PlayPause:
        command.kind = state == player_support::PlayerAppState::Playing
                           ? player_support::PlayerCommandKind::Pause
                           : player_support::PlayerCommandKind::Play;
        // Space is the window player's pause/resume source. A Play from Paused releases that same
        // source so another remaining reason can keep the application paused.
        command.pauseSource = windowPauseSource;
        return command;
    case PlayerInputAction::Stop:
        command.kind = player_support::PlayerCommandKind::Stop;
        return command;
    case PlayerInputAction::SeekBackward:
        command.kind = player_support::PlayerCommandKind::Seek;
        command.seekTargetMs = std::max(0.0, currentChartTimeMs - playerSeekStepMs);
        return command;
    case PlayerInputAction::SeekForward:
        command.kind = player_support::PlayerCommandKind::Seek;
        command.seekTargetMs = currentChartTimeMs + playerSeekStepMs;
        return command;
    case PlayerInputAction::Reload:
        command.kind = player_support::PlayerCommandKind::Reload;
        command.reloadPolicy = player_support::PlayerReloadPolicy::RestartAtZero;
        return command;
    case PlayerInputAction::Rebuild:
        command.kind = player_support::PlayerCommandKind::Rebuild;
        return command;
    case PlayerInputAction::Quit:
        // Quit is not a content command. The frame loop consumes it and never calls this function
        // with it; the fallback keeps the function total.
        command.kind = player_support::PlayerCommandKind::Stop;
        return command;
    case PlayerInputAction::Retry:
        // Retry reuses the cached prepared content; the command table and the owner decide the
        // terminal state. The input path does not duplicate that transaction.
        command.kind = player_support::PlayerCommandKind::Retry;
        return command;
    }
    return command;
}

PlayerWindowEventPump::PlayerWindowEventPump(PlayerSurface& surface) noexcept : surface_(surface) {}

void PlayerWindowEventPump::bindController(PlayerController& controller) noexcept {
    controller_ = &controller;
}

void PlayerWindowEventPump::pumpWhileWaiting() noexcept {
    if (pumping_) {
        return;
    }
    pumping_ = true;
    try {
        auto polled = surface_.pollInput();
        if (!polled) {
            if (!quitRequested_) {
                observationFailed_ = true;
            }
            pumping_ = false;
            return;
        }
        // Quit wins over every action in the same real event batch, including a Retry that was
        // queued before it. No action is submitted after Quit is observed.
        const bool quit =
            polled->quitRequested || std::find(polled->actions.begin(), polled->actions.end(),
                                               PlayerInputAction::Quit) != polled->actions.end();
        if (quit) {
            quitRequested_ = true;
            retryPending_ = false;
            deferred_.actions.clear();
            deferred_.keys.clear();
            deferred_.focusLost = false;
            hasDeferred_ = false;
            pumping_ = false;
            return;
        }
        if (quitRequested_) {
            // Keep draining the closed window's queue without letting late events change state.
            pumping_ = false;
            return;
        }
        // A transaction owns the application while a worker-backed command waits. Submit
        // wait-observed control actions to the ordinary table instead of queuing them for a later
        // run: overlaps are rejected by that table, a qualified Pause registers for the future run,
        // and no nested audio operation is started because the transaction gate answers first.
        // Raw gameplay edges observed during that wait belong to the old run and are dropped.
        const bool transaction =
            controller_ != nullptr && controller_->commandTransactionInProgress();
        for (const auto action : polled->actions) {
            if (action == PlayerInputAction::Retry) {
                if (retryHandling_) {
                    // A Retry received while another Retry is being handled cannot start a second
                    // transaction behind the first one.
                    retryRejected_ = true;
                } else if (!retryPending_) {
                    // Repeated R presses during one wait are one reopen intent, not a queue.
                    retryPending_ = true;
                    deferred_.actions.clear();
                    deferred_.keys.clear();
                    hasDeferred_ = deferred_.focusLost;
                }
                continue;
            }
            if (action == PlayerInputAction::Quit) {
                continue;
            }
            if (transaction) {
                auto command = playerCommandForInput(action, controller_->state(),
                                                     controller_->lastRuntimeFrame().chartTimeMs);
                static_cast<void>(controller_->apply(std::move(command)));
                continue;
            }
            if (retryPending_) {
                // This edge arrived before the Retry that will replace the old run; do not carry
                // it into the run opened after the wait.
                continue;
            }
            deferred_.actions.push_back(action);
            hasDeferred_ = true;
        }
        if (!polled->keys.empty() && !transaction && !retryPending_) {
            deferred_.keys.insert(deferred_.keys.end(), polled->keys.begin(), polled->keys.end());
            hasDeferred_ = true;
        }
        if (polled->focusLost) {
            deferred_.focusLost = true;
            hasDeferred_ = true;
        }
    } catch (...) {
        // The worker facade invokes this callback across a main-thread wait; report the failure
        // through the waiting opener instead of letting an exception escape the callback.
        if (!quitRequested_) {
            observationFailed_ = true;
        }
        deferred_.actions.clear();
        deferred_.keys.clear();
        deferred_.focusLost = false;
        hasDeferred_ = false;
    }
    pumping_ = false;
}

auto PlayerWindowEventPump::pollInput() -> core::Result<PlayerInput> {
    if (auto failed = takeObservationError(); failed.has_value()) {
        return core::unexpected(std::move(*failed));
    }
    if (hasDeferred_) {
        hasDeferred_ = false;
        auto input = std::move(deferred_);
        deferred_ = {};
        return input;
    }
    return surface_.pollInput();
}

auto PlayerWindowEventPump::quitRequested() const noexcept -> bool {
    return quitRequested_;
}

auto PlayerWindowEventPump::beginPendingRetry() noexcept -> bool {
    if (quitRequested_ || retryHandling_ || !retryPending_) {
        return false;
    }
    retryPending_ = false;
    retryHandling_ = true;
    deferred_.actions.clear();
    deferred_.keys.clear();
    hasDeferred_ = deferred_.focusLost;
    return true;
}

void PlayerWindowEventPump::beginRetryHandling() noexcept {
    retryPending_ = false;
    retryHandling_ = true;
    deferred_.actions.clear();
    deferred_.keys.clear();
    hasDeferred_ = deferred_.focusLost;
}

void PlayerWindowEventPump::endRetryHandling() noexcept {
    retryHandling_ = false;
}

auto PlayerWindowEventPump::takeRetryRejection() noexcept -> bool {
    const bool rejected = retryRejected_;
    retryRejected_ = false;
    return rejected;
}

auto PlayerWindowEventPump::takeObservationError() -> std::optional<core::Error> {
    if (!observationFailed_) {
        return std::nullopt;
    }
    observationFailed_ = false;
    return core::Error{"player.window.wait_poll_failed",
                       "Window events could not be polled while waiting"};
}

auto makeWindowWaitingAudioOpener(PlayerAudioOpener opener, PlayerWindowEventPump& pump)
    -> PlayerAudioOpener {
    return [opener = std::move(opener),
            &pump](const std::optional<audio::AudioClipHandle>& clip, double gain,
                   double startPositionMs) -> core::Result<std::unique_ptr<PlayerAudioSeat>> {
        auto opened = opener(clip, gain, startPositionMs);
        const auto discardOpened = [&opened]() -> std::optional<core::Error> {
            if (!opened || !*opened) {
                return std::nullopt;
            }
            std::optional<core::Error> failure;
            if (auto unloaded = (*opened)->unload(); !unloaded) {
                failure = std::move(unloaded.error());
            }
            (*opened).reset();
            return failure;
        };
        if (pump.quitRequested()) {
            auto cleanupFailure = discardOpened();
            auto cancellation = core::Error{std::string{playerQuitCancellationCode},
                                            "The audio operation was cancelled by a quit request"};
            if (cleanupFailure) {
                cancellation.withCause(std::move(*cleanupFailure));
            }
            return core::unexpected(std::move(cancellation));
        }
        if (auto observationFailure = pump.takeObservationError(); observationFailure.has_value()) {
            auto cleanupFailure = discardOpened();
            if (cleanupFailure) {
                observationFailure->withCause(std::move(*cleanupFailure));
            }
            return core::unexpected(std::move(*observationFailure));
        }
        return opened;
    };
}

PlayerController::PlayerController(presentation_renderer::IPresentationRenderer& renderer,
                                   audio::AudioClipStore& audioStore, double gain,
                                   std::int64_t profileCorrectionUs, PlayerControlPorts ports,
                                   PlayerLogger& logger)
    : renderer_(renderer), audioStore_(audioStore), gain_(gain),
      profileCorrectionUs_(profileCorrectionUs), ports_(std::move(ports)), logger_(logger) {}

PlayerController::~PlayerController() = default;

auto PlayerController::state() const noexcept -> player_support::PlayerAppState {
    return state_;
}

auto PlayerController::commandTransactionInProgress() const noexcept -> bool {
    return transactionInProgress_;
}

auto PlayerController::runEndReason() const noexcept -> PlayerRunEndReason {
    return runEndReason_;
}

auto PlayerController::runEpoch() const noexcept -> std::uint64_t {
    return runEpoch_;
}

auto PlayerController::session() -> playback::PlaybackSession& {
    return *session_;
}

auto PlayerController::timeline() -> playback::RuntimeTimeline& {
    return *timeline_;
}

auto PlayerController::chartClock() -> playback::ChartClock& {
    return *chartClock_;
}

auto PlayerController::mode() const noexcept -> playback::PlaybackMode {
    return activeMode_;
}

auto PlayerController::sessionConfig() const noexcept
    -> const player_support::ResolvedSessionConfig& {
    return sessionConfig_;
}

auto PlayerController::audio() noexcept -> PlayerAudioSeat* {
    return audioSeat_.get();
}

auto PlayerController::gain() const noexcept -> double {
    return gain_;
}

auto PlayerController::activeAudioHandle() const noexcept -> std::optional<audio::AudioClipHandle> {
    return activeClip_;
}

auto PlayerController::lastRuntimeFrame() const noexcept -> const playback::RuntimeFrame& {
    return lastFrame_;
}

auto PlayerController::consumeChartSeekTarget() noexcept -> std::optional<double> {
    auto target = pendingChartSeekMs_;
    pendingChartSeekMs_.reset();
    return target;
}

auto PlayerController::consumeBundleReplaced() noexcept -> bool {
    const bool replaced = bundleReplaced_;
    bundleReplaced_ = false;
    return replaced;
}

auto PlayerController::takePendingPauseTerminals() -> std::vector<PendingPauseTerminal> {
    auto terminals = std::move(pendingPauseTerminals_);
    pendingPauseTerminals_.clear();
    return terminals;
}

auto PlayerController::queryPresentationEnd(const playback::PlaybackSession& session) const
    -> core::Result<std::optional<double>> {
    return playback::detail::FrameLayoutAccess::presentationEndMs(session);
}

void PlayerController::noteRuntimeFrame(const playback::RuntimeFrame& frame) noexcept {
    lastFrame_ = frame;
    const bool noAudioChartPlaying = state_ == player_support::PlayerAppState::Playing &&
                                     activeMode_ == playback::PlaybackMode::ChartClock;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Realtime gameplay has a separate completion authority. Ordinary no-audio playback may still
    // use the chart tail when no gameplay adapter is installed.
    const bool ordinaryPlayback = !gameplay_.has_value();
#else
    constexpr bool ordinaryPlayback = true;
#endif
    if (!noAudioChartPlaying || !ordinaryPlayback) {
        return;
    }

    // Static content completes on the first accepted Playing frame at zero. A seek baseline
    // beyond a nonzero endpoint must still wait for the first advancing sample.
    if (runEndReason_ != PlayerRunEndReason::None || !presentationEndMs_.has_value() ||
        !std::isfinite(*presentationEndMs_) || !std::isfinite(frame.chartTimeMs) ||
        !std::isfinite(frame.simulationDeltaTimeMs) || frame.simulationDeltaTimeMs < 0.0 ||
        (frame.simulationDeltaTimeMs == 0.0 && *presentationEndMs_ != 0.0) ||
        frame.chartTimeMs < *presentationEndMs_) {
        return;
    }

    state_ = player_support::PlayerAppState::Stopped;
    runEndReason_ = PlayerRunEndReason::NaturalEnd;
    pauseSources_.clear();
    logger_.info("player.lifecycle.natural_end",
                 "No-audio presentation tail reached; state=stopped");
}

void PlayerController::observeTransport(const audio::SourceClockSample& sample) noexcept {
    lastSourcePositionMs_ = sample.positionMs;
    player_support::PlayerTransportObservation observation =
        player_support::PlayerTransportObservation::None;
    switch (sample.state) {
    case audio::PlaybackState::Empty:
        observation = player_support::PlayerTransportObservation::None;
        break;
    case audio::PlaybackState::Stopped:
        observation = player_support::PlayerTransportObservation::Stopped;
        break;
    case audio::PlaybackState::Playing:
        observation = player_support::PlayerTransportObservation::Playing;
        break;
    case audio::PlaybackState::Paused:
        observation = player_support::PlayerTransportObservation::Paused;
        break;
    case audio::PlaybackState::Ended:
        observation = player_support::PlayerTransportObservation::Ended;
        break;
    case audio::PlaybackState::Error:
        observation = player_support::PlayerTransportObservation::Error;
        break;
    }
    const auto previousState = state_;
    state_ = player_support::observeTransportState(state_, observation);
    if (observation == player_support::PlayerTransportObservation::Error &&
        state_ == player_support::PlayerAppState::Failed) {
        publishFailure("transport_error", PlayerFailureKind::Audio);
    } else if (observation == player_support::PlayerTransportObservation::Ended) {
        // The run is over; its pause reasons retire with it. Record the natural end explicitly only
        // when end of stream actually stopped a playing application: before this marker the only
        // evidence of a natural end was the content duration, so the P4-01 vector could not be read
        // from the log. A later repeat of the same observation keeps the first recorded reason and
        // emits nothing.
        const bool runEnded = previousState == player_support::PlayerAppState::Playing &&
                              state_ == player_support::PlayerAppState::Stopped &&
                              runEndReason_ == PlayerRunEndReason::None;
        pauseSources_.clear();
        if (runEnded) {
            runEndReason_ = PlayerRunEndReason::NaturalEnd;
            logger_.info("player.lifecycle.natural_end",
                         std::string{"Audio end of stream stopped the run; positionMs="} +
                             std::to_string(sample.positionMs) +
                             " runEpoch=" + std::to_string(runEpoch_) +
                             " state=" + std::string{player_support::playerAppStateName(state_)});
        }
    }
}

void PlayerController::markFailed(std::string_view reason) {
    publishFailure(reason, PlayerFailureKind::Presentation);
}

void PlayerController::publishFailure(std::string_view reason, PlayerFailureKind kind) noexcept {
    if (kind == PlayerFailureKind::Presentation &&
        state_ == player_support::PlayerAppState::Playing) {
        // Freeze the run at its last observed position so a later D-14 repair can resume from the
        // interruption point instead of replaying from zero.
        wasPlayingBeforePresentationFault_ = stopPlaybackAfterFailure();
        if (!wasPlayingBeforePresentationFault_) {
            // A stopped or failed device cannot confirm a resumable picture-only freeze.
            kind = PlayerFailureKind::Audio;
        }
    } else if (kind != PlayerFailureKind::Presentation) {
        wasPlayingBeforePresentationFault_ = false;
    }
    if (kind != PlayerFailureKind::Presentation) {
        failureKind_ = kind;
    } else if (failureKind_ == PlayerFailureKind::None) {
        failureKind_ = kind;
    }
    state_ = player_support::PlayerAppState::Failed;
    logger_.warn("player.command",
                 std::string{"Application entered Failed: "} + std::string{reason});
}

auto PlayerController::stopPlaybackAfterFailure() noexcept -> bool {
    if (activeMode_ == playback::PlaybackMode::CuexisAudio) {
        if (!audioSeat_) {
            return false;
        }
        auto& transport = audioSeat_->transport();
        const auto state = transport.snapshot().source.state;
        if (state != audio::PlaybackState::Playing) {
            return state == audio::PlaybackState::Paused;
        }
        if (auto paused = transport.pause(); paused) {
            return true;
        }
        // Stop can silence a device that rejected Pause, but cannot preserve the resume point.
        logger_.warn("player.command", "Could not pause audio after a playback failure");
        if (auto stopped = transport.stop(); !stopped) {
            logger_.warn("player.command", "Stopping audio after a failed Pause also failed");
        }
        return false;
    }
    chartResumeMs_ = lastFrame_.chartTimeMs;
    return true;
}

auto preparePlayerLoadBundle(playback::PlaybackSource source, playback::PlaybackMode mode,
                             std::int64_t profileCorrectionUs) -> core::Result<PlayerLoadBundle> {
    auto session = std::make_unique<playback::PlaybackSession>();
    player_support::ResolvedSessionConfig config;
    config.clockMode = clockModeFor(mode);
    config.outputCorrectionUs =
        player_support::consumedOutputCorrectionUs(config.clockMode, profileCorrectionUs);
    auto prepared = session->prepareLoad(std::move(source), mode);
    if (!prepared) {
        return core::unexpected(std::move(prepared.error()));
    }
    return PlayerLoadBundle{std::move(session), std::move(*prepared), mode, config, {}};
}

auto PlayerController::adoptStartupLoad(PlayerLoadBundle&& load, bool recoveredAtStartup)
    -> core::Result<void> {
    if (session_ != nullptr) {
        return core::unexpected(core::Error{"player.command.duplicate",
                                            "A startup bundle can only be adopted into an Empty "
                                            "application"});
    }
    if (load.session == nullptr) {
        return core::unexpected(
            core::Error{"player.playback.prepared_invalid", "The startup bundle has no session"});
    }
    TransactionGuard guard{transactionInProgress_};
    // The session object outlives this call because `commitBundle` takes ownership of it. Reading
    // the raw pointer first keeps the reference independent of argument evaluation order.
    auto* const loaded = load.session.get();
    if (auto committed = commitBundle(*loaded, std::move(load.session), std::move(load.prepared),
                                      load.mode, load.config, true, recoveredAtStartup);
        !committed) {
        return committed;
    }
    // The startup Load resolved the configured source before this adoption, so future Reloads
    // reopen that exact locked source instead of consulting the factory again.
    if (!load.sourceLocator.empty()) {
        lockedSourceLocator_ = load.sourceLocator;
    }
    requestedMode_ = load.mode;
    // A recovery is already a successful Reload. Never Play and then Pause to reach this state.
    initialLoad_ = false;
    state_ = recoveredAtStartup ? player_support::PlayerAppState::Paused
                                : player_support::PlayerAppState::Loaded;
    return {};
}

} // namespace cuexis::player
