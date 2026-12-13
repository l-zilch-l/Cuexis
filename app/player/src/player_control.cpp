#include "player_control.hpp"

#include "player_control_internal.hpp"
#include "player_log.hpp"
#if defined(CUEXIS_PLAYER_SOURCE_READ_PROBE)
#include "player_source_read_probe.hpp"
#endif

#include <cuexis/filesystem/secure_file.hpp>
#include <cuexis/playback/source_credential_access.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#if defined(CUEXIS_PLAYER_SOURCE_READ_PROBE)
#define CUEXIS_PLAYER_NOTE_SOURCE_READ(kind)                                                       \
    ::cuexis::player::notePlayerSourceRead(::cuexis::player::PlayerSourceReadKind::kind)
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

namespace {

using control_internal::TransactionGuard;

constexpr std::size_t chartInputMaxBytes = 16U * 1024U * 1024U;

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

auto candidateSelectsCompiledGameplayEntry(const PlayerOptions& options) -> bool {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (!options.gameplayConfiguration || !options.cxcPath || !options.candidateEntry)
        return false;
    const auto package = cxc::loadGameplayPackageFile(*options.cxcPath);
    CUEXIS_PLAYER_NOTE_SOURCE_READ(GameplayPackage);
    if (!package.package)
        return false;
    const auto selected = package.package->select(*options.candidateEntry);
    if (!selected)
        return false;
    return selected->encoding == cxc::GameplayEncoding::capsule5 ||
           selected->encoding == cxc::GameplayEncoding::graph2;
#else
    static_cast<void>(options);
    return false;
#endif
}

auto openConfiguredPlaybackSource(const PlayerOptions& options)
    -> core::Result<playback::PlaybackSource> {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (options.gameplayConfiguration) {
        const bool compiledGameplayEntry = candidateSelectsCompiledGameplayEntry(options);
        auto profile = readPlayerGameplay(options);
        if (!profile)
            return core::unexpected(std::move(profile.error()));
        const auto& b = profile->budget;
        const playback::GameplayGraphDecodeBudget graph{b.maxBytes,
                                                        b.maxDepth,
                                                        b.maxStringBytes,
                                                        b.maxValues,
                                                        b.maxContainerElements,
                                                        b.maxContainerElements,
                                                        b.maxStringBytes};
        if (compiledGameplayEntry) {
            CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
            return playback::PlaybackSource::fromCxcFileGameplayEntry(
                *options.cxcPath, *options.candidateEntry, profile->configuration, b, graph,
                playback::GameplayPrepareIntent::Presentation);
        }
        if (!options.gameplayPacked) {
            if (options.cxcPath && options.candidateEntry) {
                //  The reference Player has no release support row for source-only successor CXC
                //  entries. Validate the package and selection first, then report the stable
                //  encoding projection without compiling or trying another entry.
                const auto package = cxc::loadGameplayPackageFile(*options.cxcPath);
                CUEXIS_PLAYER_NOTE_SOURCE_READ(GameplayPackage);
                if (package.package) {
                    const auto entry = package.package->select(*options.candidateEntry);
                    if (entry && entry->encoding == cxc::GameplayEncoding::sourceJson)
                        return core::unexpected(unsupportedSourceEncodingError(
                            entry->path, "source-json", "reference-player"));
                }
            }
            CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
            return options.cxcPath
                       ? playback::PlaybackSource::fromCxcFileGameplayEntry(
                             *options.cxcPath, *options.candidateEntry, profile->configuration, b,
                             graph, playback::GameplayPrepareIntent::Presentation)
                       : playback::PlaybackSource::fromFilesystemGameplayEntry(
                             *options.projectPath, *options.candidateEntry, profile->configuration,
                             b, graph, playback::GameplayPrepareIntent::Presentation);
        }
    }
#endif
    if (options.cxcPath) {
        CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
        return options.candidateEntry ? playback::PlaybackSource::fromCxcFileEntry(
                                            *options.cxcPath, *options.candidateEntry)
                                      : playback::PlaybackSource::fromCxcFile(*options.cxcPath);
    }
    if (options.projectPath.has_value()) {
        CUEXIS_PLAYER_NOTE_SOURCE_READ(SourceFactory);
        auto source = options.candidateEntry
                          ? playback::PlaybackSource::fromFilesystemProjectEntry(
                                *options.projectPath, *options.candidateEntry)
                          : playback::PlaybackSource::fromFilesystemProject(*options.projectPath);
        if (!source) {
            return core::unexpected(core::Error{"player.project.load_failed",
                                                "Filesystem Playback source loading failed"}
                                        .withCause(std::move(source.error())));
        }
        return source;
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
    return playback::PlaybackSource::fromChartText(std::move(*chartText));
}

namespace {

struct PlaybackSourceLocator final {
    std::string kind;
    std::string path;
    // Explicit candidate/gameplay entry selected by the command line.
    std::optional<std::string> candidateEntry;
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
    constexpr std::string_view resolvedMarker = "|entry:";
    const auto candidateAt = rest.find(candidateMarker);
    const auto resolvedAt = rest.find(resolvedMarker);
    const auto pathEnd = std::min(candidateAt == std::string_view::npos ? rest.size() : candidateAt,
                                  resolvedAt == std::string_view::npos ? rest.size() : resolvedAt);
    parsed.path = std::string{rest.substr(0, pathEnd)};
    if (candidateAt != std::string_view::npos && candidateAt == pathEnd) {
        auto value = rest.substr(candidateAt + candidateMarker.size());
        if (!value.empty()) {
            parsed.candidateEntry = std::string{value};
        }
    } else if (resolvedAt != std::string_view::npos) {
        auto value = rest.substr(resolvedAt + resolvedMarker.size());
        if (!value.empty()) {
            parsed.resolvedEntry = std::string{value};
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
        if (options.candidateEntry.has_value()) {
            text += "|candidate:";
            text += *options.candidateEntry;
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
    // An explicit command-line candidate entry keeps its own selection; the entry variant factory
    // is not the ordinary file carrier this credential describes.
    if (options.candidateEntry.has_value()) {
        return configuredPlaybackSourceLocator(options);
    }
    const auto credential = playback::detail::SourceCredentialAccess::credential(source);
    if (!credential || credential->carrier == playback::detail::SourceCarrierKind::None ||
        credential->locator.empty() || credential->entryPath.empty()) {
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
    pinned.candidateEntry.reset();
    if (carrier == "project") {
        pinned.projectPath = std::filesystem::path{parsed.path};
    } else if (carrier == "cxc") {
        pinned.cxcPath = std::filesystem::path{parsed.path};
    } else {
        pinned.chartPath = std::filesystem::path{parsed.path};
    }
    if (parsed.candidateEntry.has_value()) {
        pinned.candidateEntry = parsed.candidateEntry;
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

void PlayerController::noteRuntimeFrame(const playback::RuntimeFrame& frame) noexcept {
    lastFrame_ = frame;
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
        wasPlayingBeforePresentationFault_ = true;
        chartResumeMs_ = lastFrame_.chartTimeMs;
        if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
            if (auto paused = audioSeat_->transport().pause(); !paused) {
                logger_.warn("player.command",
                             "Freezing the run after a presentation fault failed");
            }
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

void PlayerController::stopPlaybackAfterFailure() noexcept {
    if (activeMode_ == playback::PlaybackMode::CuexisAudio && audioSeat_ != nullptr) {
        const auto sample = audioSeat_->transport().snapshot();
        if (sample.source.state == audio::PlaybackState::Playing) {
            if (auto paused = audioSeat_->transport().pause(); !paused) {
                logger_.warn("player.command",
                             "Stopping playback after a failed transaction failed");
            }
        }
        return;
    }
    // A ChartClock has no transport. Remember the last presented position so diagnostics and a
    // later recovery do not imply the run is still advancing.
    chartResumeMs_ = lastFrame_.chartTimeMs;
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

auto PlayerController::adoptStartupLoad(PlayerLoadBundle&& load) -> core::Result<void> {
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
                                      load.mode, load.config, true, false);
        !committed) {
        return committed;
    }
    // The startup Load resolved the configured source before this adoption, so future Reloads
    // reopen that exact locked source instead of consulting the factory again.
    if (!load.sourceLocator.empty()) {
        lockedSourceLocator_ = load.sourceLocator;
    }
    requestedMode_ = load.mode;
    // apply() publishes the decision state after a command. Adoption bypasses the command table
    // only because the startup Load is not a user command, so it publishes the same state and
    // spends the initial-install marker itself.
    initialLoad_ = false;
    state_ = player_support::PlayerAppState::Loaded;
    return {};
}

} // namespace cuexis::player
