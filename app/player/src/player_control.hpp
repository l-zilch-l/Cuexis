#pragma once

// Application command layer, content transactions, and the formal frame loop.
// This file has no SDL or OpenGL types: the control layer drives PlaybackSession,
// IPresentationRenderer, and the backend-neutral audio seat only.

#include "player_audio_seat.hpp"
#include "player_gameplay.hpp"
#include "player_options.hpp"
#include "player_surface.hpp"

#include "../../execution_host/frame_layout_binding.hpp"

#include <cuexis/audio/audio_clip.hpp>
#include <cuexis/audio/audio_transport.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/runtime_timeline.hpp>
#include <cuexis/player_support/player_command.hpp>
#include <cuexis/player_support/resolved_config.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <vector>

namespace cuexis::player {

class FrameDiagnostics;
class PlayerLogger;
class PlayerController;

// One application command. Every control surface, including the smoke scripts, produces this
// value and hands it to PlayerController::apply. Every member carries a default initializer so a
// designated initializer that names only the interesting members stays warning-free under GCC's
// -Wmissing-field-initializers.
struct PlayerCommand final {
    player_support::PlayerCommandKind kind{player_support::PlayerCommandKind::Load};
    double seekTargetMs{};
    player_support::PlayerReloadPolicy reloadPolicy{
        player_support::PlayerReloadPolicy::KeepChartTime};
    // Explicit replacement source. When empty the controller asks its configured source port.
    std::optional<playback::PlaybackSource> source{};
    // Explicit target mode for Load, or for a Reload that must recover before the first bundle.
    std::optional<playback::PlaybackMode> mode{};
    // Pause/Resume source. Zero means no source; one is the window player and every other
    // participant uses its own non-zero value. The controller rejects a zero-source pause from a
    // classified entry, while unclassified direct callers keep their legacy duplicate handling.
    std::uint64_t pauseSource{};
};

// The window player's pause source. Other participants allocate their own non-zero values.
inline constexpr std::uint64_t windowPauseSource = 1;

// Stable error code for an audio open that a Quit request observed on the main thread cancelled.
// The controller settles that transaction without publishing a playing or failed state.
inline constexpr std::string_view playerQuitCancellationCode = "player.command.cancelled_by_quit";

[[nodiscard]] inline auto isPlayerQuitCancellation(const core::Error& error) noexcept -> bool {
    return error.code() == playerQuitCancellationCode;
}

// Collects real window events while a worker-backed audio operation waits on the main thread.
// Quit is sticky and wins over every other event in a batch. Retry is coalesced into one pending
// intent; another Retry observed while that intent is being handled is rejected instead of queued.
// While a controller transaction owns the application, non-Retry commands are submitted to the
// ordinary command table and raw gameplay edges are dropped, so old-run wait input is never
// replayed into the run that the transaction opens. Focus stays queued for the existing focus
// policy. Outside a transaction, ordinary events may stay queued for the next frame-loop poll.
class PlayerWindowEventPump final {
  public:
    explicit PlayerWindowEventPump(PlayerSurface& surface) noexcept;

    PlayerWindowEventPump(const PlayerWindowEventPump&) = delete;
    auto operator=(const PlayerWindowEventPump&) -> PlayerWindowEventPump& = delete;
    PlayerWindowEventPump(PlayerWindowEventPump&&) = delete;
    auto operator=(PlayerWindowEventPump&&) -> PlayerWindowEventPump& = delete;

    // Binds the controller whose command table decides wait-observed control actions. The
    // controller must outlive this pump. The pump never binds implicitly.
    void bindController(PlayerController& controller) noexcept;

    // Worker facade callback. Drains one real window poll.
    void pumpWhileWaiting() noexcept;

    // Frame loop input source. Returns events collected while waiting before polling the surface.
    [[nodiscard]] auto pollInput() -> core::Result<PlayerInput>;

    [[nodiscard]] auto quitRequested() const noexcept -> bool;
    // Starts handling the coalesced Retry intent and returns true once. A pending Quit cancels it,
    // and a Retry already being handled prevents another one from starting. Old wait edges are
    // discarded; focus remains queued. Call endRetryHandling() when controller.apply() returns.
    [[nodiscard]] auto beginPendingRetry() noexcept -> bool;
    // Marks an ordinary Retry action from the frame loop as being handled until
    // endRetryHandling(). A Retry observed during this interval is rejected rather than queued.
    void beginRetryHandling() noexcept;
    void endRetryHandling() noexcept;
    // Returns and clears whether a Retry was rejected while another was being handled.
    [[nodiscard]] auto takeRetryRejection() noexcept -> bool;
    // Returns and clears a window poll failure observed while waiting.
    [[nodiscard]] auto takeObservationError() -> std::optional<core::Error>;

  private:
    PlayerSurface& surface_;
    PlayerController* controller_{};
    PlayerInput deferred_{};
    bool hasDeferred_{};
    bool quitRequested_{};
    bool retryPending_{};
    bool retryHandling_{};
    bool retryRejected_{};
    bool pumping_{};
    bool observationFailed_{};
};

// Wraps a main-thread audio opener. If Quit was observed while it waited, any seat returned by the
// old operation is unloaded and the open becomes a quit cancellation instead of an activation.
[[nodiscard]] auto makeWindowWaitingAudioOpener(PlayerAudioOpener opener,
                                                PlayerWindowEventPump& pump) -> PlayerAudioOpener;

// How the current (or most recently installed) run reached its end, as observed by the controller.
// The shell and the process evidence read this explicit marker instead of inferring the end from
// the content duration, which was the only evidence available before this value existed. It is
// reset whenever a new run is installed (Load, Reload, Retry).
enum class PlayerRunEndReason : std::uint8_t {
    None,
    // An explicit user Stop sealed the active run.
    Stop,
    // The observed transport reached end of stream and stopped a playing application.
    NaturalEnd,
};

// Operations the control layer cannot implement itself. The assembly layer supplies them.
struct PlayerControlPorts final {
    std::function<core::Result<playback::PlaybackSource>()> makeSource;
    // Identifies the source the factory just resolved. The controller stores this value on the
    // first successful resolution so every later Reload can reopen that exact source without
    // asking the factory again.
    std::function<std::string(const playback::PlaybackSource&)> sourceLocator;
    // Reopens the source named by a previously returned locator. The assembly must reopen that
    // locator exactly and must not fall back to the currently configured path.
    std::function<core::Result<playback::PlaybackSource>(std::string_view)> openLockedSource;
    std::function<core::Result<audio::AudioClipHandle>(playback::PreparedPlayback&,
                                                       audio::AudioClipStore&)>
        prepareClip;
    PlayerAudioOpener openAudio;
    // Production realtime owner seam. When supplied, a HostClock Stop is handled by the
    // ExecutionHost owner (capture route cut/flush, StopCut, one CompletedRun) instead of the
    // legacy PlaybackSession control call. The ChartClock path and the no-seam fallback stay on
    // the legacy branch.
    std::function<core::Result<void>()> stopExecution;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<PlayerGameplayProfile> gameplay{};
#endif
};

// Distance one relative seek key moves the chart time. The controller clamps the result at zero
// because a negative chart time is never a legal target.
inline constexpr double playerSeekStepMs = 5000.0;

// Stable name for a user action, used by the input trace and by tests.
[[nodiscard]] auto playerInputActionName(PlayerInputAction action) -> std::string_view;

// Translates one user action into the command that carries it. The action is state independent, so
// PlayPause resolves against the current state and every other action produces the same command in
// every state. The command table, not this function, decides whether the command is allowed.
[[nodiscard]] auto playerCommandForInput(PlayerInputAction action,
                                         player_support::PlayerAppState state,
                                         double currentChartTimeMs) -> PlayerCommand;

// The renderer-free first half of a Load transaction. Content preparation is CPU-only: it reads
// and validates the source, lowers it into a Prepared Playback bundle, and needs no window, no GL
// context, and no audio device. The Player runs it before any device exists, so a large bundle
// never forces a message-free window onto the screen, and the controller adopts the finished
// bundle once the presentation backend can accept it. This keeps the two costs of the old startup
// order apart: the CPU work now happens where no desktop window can be reported as unresponsive.
struct PlayerLoadBundle final {
    std::unique_ptr<playback::PlaybackSession> session;
    playback::PreparedPlayback prepared;
    playback::PlaybackMode mode{playback::PlaybackMode::ChartClock};
    player_support::ResolvedSessionConfig config;
    // Exact source identity resolved by the startup path. Interactive Load fills the controller's
    // lock from the source factory instead.
    std::string sourceLocator;
};

// Prepares one Load bundle without touching a renderer or an audio device. The caller owns the
// result until it hands it to PlayerController::adoptStartupLoad.
[[nodiscard]] auto preparePlayerLoadBundle(playback::PlaybackSource source,
                                           playback::PlaybackMode mode,
                                           std::int64_t profileCorrectionUs)
    -> core::Result<PlayerLoadBundle>;

// The deferred terminal of one independent Pause accepted while a Retry/Reload transaction owns
// the application. The synchronous adapter has already answered that acceptance; the owner records
// how the transaction resolved it. On commit the source binds to the new run (empty `failure`); on
// failure or cancellation every pending source carries the same cause as the transaction itself, so
// no request is left reporting a freeze of a new run that was never established
// (render-player-writer.md:343).
struct PendingPauseTerminal final {
    std::uint64_t pauseSource{};
    std::optional<core::Error> failure{};
};

// Owns the active content bundle, the application state, and the fixed transaction order for
// load, reload, and rebuild. Every command runs on the owner thread and at most one transaction
// owns the application at a time.
class PlayerController final {
  public:
    PlayerController(presentation_renderer::IPresentationRenderer& renderer,
                     audio::AudioClipStore& audioStore, double gain,
                     std::int64_t profileCorrectionUs, PlayerControlPorts ports,
                     PlayerLogger& logger);
    ~PlayerController();

    PlayerController(const PlayerController&) = delete;
    auto operator=(const PlayerController&) -> PlayerController& = delete;
    PlayerController(PlayerController&&) = delete;
    auto operator=(PlayerController&&) -> PlayerController& = delete;

    // The single command entry for every control surface. The command is taken by value because an
    // explicit source is move-only.
    [[nodiscard]] auto apply(PlayerCommand command) -> core::Result<void>;

    // Commits a bundle that preparePlayerLoadBundle already prepared. It runs the part of a Load
    // transaction that needs the presentation backend: the renderer candidate, the audio
    // replacement, and the single no-failure content exchange. Only the startup path uses it,
    // because every interactive Load goes through apply() to stay inside the command table.
    // Recovery adopts the already prepared F5 bundle directly at silent Paused@0.
    [[nodiscard]] auto adoptStartupLoad(PlayerLoadBundle&& load, bool recoveredAtStartup = false)
        -> core::Result<void>;

    // Folds an observed audio transport state into the application state.
    void observeTransport(const audio::SourceClockSample& sample) noexcept;
    // Records the frame the active bundle last produced; a reload uses it as its target.
    void noteRuntimeFrame(const playback::RuntimeFrame& frame) noexcept;
    // Publishes a failure raised outside a transaction, such as a present error after a commit.
    void markFailed(std::string_view reason);

    [[nodiscard]] auto state() const noexcept -> player_support::PlayerAppState;
    // True while a command transaction owns the application. Wait-time input uses this only to
    // decide whether it may submit a command to the ordinary table without re-entering an audio
    // operation; the command table remains the admission owner.
    [[nodiscard]] auto commandTransactionInProgress() const noexcept -> bool;
    // Explicit end marker of the active run, recorded once when the run actually ends. A duplicate
    // Stop or a repeated end-of-stream observation keeps the first recorded reason.
    [[nodiscard]] auto runEndReason() const noexcept -> PlayerRunEndReason;
    // Controller-local generation of the current run. Retry and Reload start a new generation and
    // retire the previous pause reasons; the HostContext RunKey migration is a separate owner
    // slice.
    [[nodiscard]] auto runEpoch() const noexcept -> std::uint64_t;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] auto gameplay() noexcept -> PlayerGameplay* {
        return gameplay_ ? &*gameplay_ : nullptr;
    }
#endif
    // Valid only while state() is not Empty, which is the precondition for running the frame loop.
    [[nodiscard]] auto session() -> playback::PlaybackSession&;
    [[nodiscard]] auto timeline() -> playback::RuntimeTimeline&;
    [[nodiscard]] auto chartClock() -> playback::ChartClock&;
    [[nodiscard]] auto mode() const noexcept -> playback::PlaybackMode;
    [[nodiscard]] auto sessionConfig() const noexcept
        -> const player_support::ResolvedSessionConfig&;
    [[nodiscard]] auto audio() noexcept -> PlayerAudioSeat*;
    // The gain the controller was constructed with and used to open the audio device. Read back so
    // EffectiveSettings never reports a requested gain as an applied one.
    [[nodiscard]] auto gain() const noexcept -> double;
    [[nodiscard]] auto activeAudioHandle() const noexcept -> std::optional<audio::AudioClipHandle>;
    [[nodiscard]] auto lastRuntimeFrame() const noexcept -> const playback::RuntimeFrame&;

    // A chart-clock seek target waiting for the next frame. Empty when there is nothing to apply.
    [[nodiscard]] auto consumeChartSeekTarget() noexcept -> std::optional<double>;
    // True once after a transaction replaced the active bundle, so the loop re-samples the clock
    // and re-advances before extracting the frame.
    [[nodiscard]] auto consumeBundleReplaced() noexcept -> bool;
    // Takes the resolved deferred terminals of independent Pause requests that were accepted
    // during a Retry/Reload transaction. Empty until one such transaction has resolved them.
    [[nodiscard]] auto takePendingPauseTerminals() -> std::vector<PendingPauseTerminal>;

    // Unloads audio, the active clip, and the session in the documented close order.
    [[nodiscard]] auto shutdown() -> core::Result<void>;

  private:
    // Why the application entered Failed. Rebuild clears only a presentation fault; any audio or
    // run fault keeps the application Failed after the presentation repair.
    enum class PlayerFailureKind : std::uint8_t { None, Presentation, Audio, Run };

    [[nodiscard]] auto runLoad(PlayerCommand& command) -> core::Result<void>;
    [[nodiscard]] auto runReload(PlayerCommand& command) -> core::Result<void>;
    [[nodiscard]] auto runRebuild(PlayerCommand& command) -> core::Result<void>;
    [[nodiscard]] auto runPlay() -> core::Result<void>;
    [[nodiscard]] auto runPause() -> core::Result<void>;
    [[nodiscard]] auto runStop() -> core::Result<void>;
    [[nodiscard]] auto runSeek(double targetMs) -> core::Result<void>;
    [[nodiscard]] auto runRetry() -> core::Result<void>;

    // Retry helpers. `reconnectAudioForRetry` reuses the healthy decoded clip and only reopens the
    // seat when the device is missing or reported an error.
    [[nodiscard]] auto reconnectAudioForRetry() -> core::Result<void>;
    [[nodiscard]] auto rewindRunToZero() -> core::Result<void>;
    [[nodiscard]] auto startRunAfterRetry() -> core::Result<void>;

    // Fills the pure context from the facts this adapter actually owns: active content, locked
    // source, initial-install marker, gameplay use, and the pause classification it can prove.
    [[nodiscard]] auto commandContext(const PlayerCommand& command) const
        -> player_support::PlayerCommandContext;
    // Records the deferred terminal of every independent Pause accepted during a new-run
    // transaction, sharing the transaction's cause (empty on commit).
    void recordPendingPauseTerminals(std::optional<core::Error> failure) noexcept;
    [[nodiscard]] auto sourceFor(PlayerCommand& command) -> core::Result<playback::PlaybackSource>;
    // Steps 1 to 6 of the fixed transaction. `session` becomes the active bundle on success.
    [[nodiscard]] auto commitBundle(playback::PlaybackSession& session,
                                    std::unique_ptr<playback::PlaybackSession> adopt,
                                    playback::PreparedPlayback&& prepared,
                                    playback::PlaybackMode mode,
                                    player_support::ResolvedSessionConfig config,
                                    bool restartTimeline, bool keepPaused) -> core::Result<void>;
    void discardClip(const std::optional<audio::AudioClipHandle>& clip);
    void publishFailure(std::string_view reason, PlayerFailureKind kind) noexcept;
    // Silence output after a failed transaction or presentation without discarding the bundle.
    // True only if the playback position was preserved for a possible picture-only repair.
    auto stopPlaybackAfterFailure() noexcept -> bool;
    [[nodiscard]] auto seekChartClock(double targetMs) -> core::Result<void>;
    [[nodiscard]] auto seekAudio(double targetMs) -> core::Result<void>;
    // Reads the committed no-audio presentation tail through the internal Playback access shim.
    // The access shim lives in player_control.cpp so the ordinary Player keeps its existing link
    // boundary and does not expose this internal header through the control header.
    [[nodiscard]] auto queryPresentationEnd(const playback::PlaybackSession& session) const
        -> core::Result<std::optional<double>>;

    presentation_renderer::IPresentationRenderer& renderer_;
    audio::AudioClipStore& audioStore_;
    double gain_{1.0};
    std::int64_t profileCorrectionUs_{};
    PlayerControlPorts ports_;
    PlayerLogger& logger_;

    player_support::PlayerAppState state_{player_support::PlayerAppState::Empty};
    bool transactionInProgress_{};
    // True while the owning transaction is a Retry or Reload that will establish a new run. A
    // qualified Pause received during it registers as PendingNewRun.
    bool newRunTransaction_{};
    // True once a bundle has been committed and until shutdown unloads it. The session object
    // itself outlives shutdown so callers can still query its empty state.
    bool hasActiveContent_{};
    // True until the table accepts the initial Load. A failed transaction does not restore it.
    bool initialLoad_{true};
    // True after the first successful source resolution. Reload reopens the locked configured
    // source instead of accepting a different one.
    std::optional<std::string> lockedSourceLocator_;
    bool bundleReplaced_{};
    PlayerFailureKind failureKind_{PlayerFailureKind::None};
    // Explicit end marker of the current run; reset when a new run is installed.
    PlayerRunEndReason runEndReason_{PlayerRunEndReason::None};
    // True when a presentation fault interrupted a Playing application. D-14 may resume that
    // ordinary playback once the picture is repaired and no pause reason remains.
    bool wasPlayingBeforePresentationFault_{};
    std::uint64_t runEpoch_{};
    // Pause reasons held by the current run, keyed by their source. Zero-source direct callers do
    // not register a reason and keep the legacy duplicate handling.
    std::set<std::uint64_t> pauseSources_;
    // Pause reasons accepted while a Retry/Reload transaction was pending. They bind to the new
    // run only when that transaction commits.
    std::set<std::uint64_t> pendingPauseSources_;
    // The accepted context of the new-run transaction that currently owns the application. A
    // Pause accepted during it must still match these owner facts; the transaction publishes
    // nothing while it runs, so a mismatch can only be a stale operation.
    std::optional<player_support::PlayerCommandContext> newRunAcceptedContext_;
    // The deferred terminals recorded when that transaction resolved: the shared cause on failure
    // or cancellation, an empty failure on commit, in acceptance order.
    std::vector<PendingPauseTerminal> pendingPauseTerminals_;
    std::optional<playback::PlaybackMode> requestedMode_;
    std::optional<player_support::PlayerAppState> rebuildSuccessState_;
    playback::PlaybackMode activeMode_{playback::PlaybackMode::ChartClock};
    player_support::ResolvedSessionConfig sessionConfig_{};
    double timingOffsetMs_{};
    std::unique_ptr<playback::PlaybackSession> session_;
    std::optional<playback::RuntimeTimeline> timeline_;
    std::optional<playback::ChartClock> chartClock_;
    std::unique_ptr<PlayerAudioSeat> audioSeat_;
    std::optional<audio::AudioClipHandle> activeClip_;
    playback::RuntimeFrame lastFrame_{};
    double lastSourcePositionMs_{};
    // The finite tail of a committed no-audio scene. Empty means either an audio-backed session or
    // an explicitly unbounded binding; a finite zero represents an empty/static scene.
    std::optional<double> presentationEndMs_{};
    // Chart time a later Play resumes from. Pause freezes it, Stop rewinds it to zero, and Seek
    // sets it to the requested target.
    double chartResumeMs_{};
    std::optional<double> pendingChartSeekMs_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<PlayerGameplay> gameplay_;
#endif
};

struct PlayerClockContext final {
    std::uint32_t renderedFrames{};
    PlayerController& controller;
    presentation_renderer::IPresentationRenderer& renderer;
    core::Result<playback::RuntimeFrame>& runtimeFrame;
    audio::AudioClockSnapshot& audioClock;
    PlayerLogger& logger;
};

struct PlayerPresentedFrame final {
    std::uint32_t renderedFrames{};
    const playback::FrameSnapshot& snapshot;
    const presentation_renderer::DrawSummary& summary;
    double renderMicroseconds{};
    presentation_renderer::IPresentationRenderer& renderer;
    PlayerController& controller;
    const playback::experimental::LaidOutFrame* laidOutFrame{};
};

struct PlayerHooks final {
    std::function<core::Result<void>(std::uint32_t renderedFrames)> beforeAudioService;
    std::function<core::Result<void>(PlayerClockContext& context)> afterTimelineAdvance;
    std::function<core::Result<void>(const playback::FrameSnapshot& snapshot,
                                     std::uint32_t renderedFrames)>
        beforeSubmit;
    std::function<core::Result<void>(const playback::experimental::LaidOutFrame&,
                                     const playback::experimental::FrameTarget&, std::uint32_t)>
        beforeLaidOutSubmit;
    std::function<core::Result<void>(const PlayerPresentedFrame& presented)> notePresented;
    std::function<core::Result<void>(const PlayerPresentedFrame& presented)> validatePresented;
};

#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
class ScriptedPlaybackTrace;
#endif

struct PlayerFrameLoop final {
    PlayerController& controller;
    presentation_renderer::IPresentationRenderer& renderer;
    PlayerSurface& surface;
    bool smokeTest{};
    bool audioSmokeTest{};
    bool debugAxes{};
    bool showFps{};
    FrameDiagnostics* diagnostics{};
    // Optional laid-out submit bridge installed by the assembly on the same backend as `renderer`.
    // Without it the loop keeps the legacy snapshot path.
    const playback::detail::FrameLayoutRendererBinding* layoutBinding{};
    // By default the physical drawable is the full host. An embedding owner can supply a target.
    std::function<core::Result<playback::experimental::FrameTarget>()> readFrameTarget{};
    // Startup --rotate/--aspect request. The rotation belongs to the physical target of every
    // request, and every laid-out extraction asks for the same framing selection, so a resize
    // re-selects against the new drawable and a Reload re-selects against the new content.
    playback::experimental::FrameRotation rotation{};
    playback::experimental::FramingRequest framingRequest{};
    PlayerHooks hooks{};
#if defined(CUEXIS_PLAYBACK_TRACE_HARNESS)
    ScriptedPlaybackTrace* measurementTrace{};
#endif
    PlayerLogger& logger;
    // Optional worker-wait input source. When absent the loop polls the surface directly.
    PlayerWindowEventPump* inputPump{};
    // Only an interactive Reload that entered Failed replaces the content with this page.
    std::function<core::Result<void>(std::string_view, PlayerDrawableSize, bool)>
        presentReloadFailure{};
};

struct PlayerOpenedSource final {
    playback::PlaybackSource source;
    // A compiled gameplay-entry.v2 record is already the prepared source. The execution line uses
    // this result from the same resolution instead of reading the candidate CXC again to decide
    // whether --gameplay-packed may be attached.
    bool compiledGameplayEntry{};
};

[[nodiscard]] auto openConfiguredPlaybackSourceForLoad(const PlayerOptions& options)
    -> core::Result<PlayerOpenedSource>;

[[nodiscard]] auto openConfiguredPlaybackSource(const PlayerOptions& options)
    -> core::Result<playback::PlaybackSource>;

//  Stable reference-Player projection for a validated pure-source successor CXC entry. The
//  Playback SDK still compiles the source in a candidate build; the reference Player has no
//  release support row for it, so startup reports this code without decoding or falling back.
[[nodiscard]] auto unsupportedSourceEncodingError(std::string_view entryPath,
                                                  std::string_view encoding,
                                                  std::string_view releaseId) -> core::Error;

// Stable identity of the source the current options resolve to. The controller stores this value
// after the first successful resolution and later reopens only that locked source.
[[nodiscard]] auto configuredPlaybackSourceLocator(const PlayerOptions& options) -> std::string;

// Canonical locked locator for a source the factory just resolved. The file Project and file CXC
// source factories record the first actually resolved entry, so the locator keeps that entry and
// every later Reload reopens the same carrier and entry instead of resolving the bootstrap again.
// Sources without a recorded file credential and explicit command-line candidate/gameplay entries
// keep the configured-path identity from configuredPlaybackSourceLocator.
[[nodiscard]] auto lockedPlaybackSourceLocator(const PlayerOptions& options,
                                               const playback::PlaybackSource& source)
    -> std::string;

// Reopens a source previously identified by configuredPlaybackSourceLocator. The function
// rebuilds pinned options from the locator and ignores the currently configured path, so a later
// configuration change cannot silently select a different source. It refuses only when the
// locator is malformed or the locked source can no longer be opened.
[[nodiscard]] auto openConfiguredPlaybackSourceAt(const PlayerOptions& options,
                                                  std::string_view locator)
    -> core::Result<playback::PlaybackSource>;

[[nodiscard]] auto runPlayerFrameLoop(PlayerFrameLoop& loop) -> core::Result<void>;

} // namespace cuexis::player
