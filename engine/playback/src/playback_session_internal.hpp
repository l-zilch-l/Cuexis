#pragma once

// State and helpers shared by the PlaybackSession units. The session state is one object that
// every unit touches, and the error, guard and projection helpers are used by several of them,
// so both live here instead of in whichever unit happened to need them first.

#include <cuexis/playback/playback_session.hpp>

#include "playback_source_state.hpp"
#include "presentation_internal.hpp"
#include "presentation_materializer.hpp"
#include "presentation_state.hpp"
#include <cuexis_internal/allocation_observer.hpp>
#include <cuexis_internal/execution_diagnostics.hpp>
#include <cuexis_internal/prepare_trace.hpp>
#include <cuexis_internal/presentation_metrics.hpp>
#include <cuexis_internal/sha256.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include "compiled_clock_mapping.hpp"
#include "gameplay_internal.hpp"
#include "playback_candidate_access.hpp"
#include "playback_candidate_internal.hpp"
#include "presentation_projection.hpp"
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/execution_scheduler.hpp>
#include <cuexis/playback/replay_identity.hpp>
#endif

#include <cuexis/animation/animation_compiler.hpp>
#include <cuexis/assets/asset_database.hpp>
#include <cuexis/assets/resource_manager.hpp>
#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_runtime.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/chart/detail/chart_dispatch_internal.hpp>
#include <cuexis/chart/detail/chart_v4_resolver_internal.hpp>
#include <cuexis/chart/prepared_semantic_identity.hpp>
#include <cuexis/chart/rational_beat.hpp>
#include <cuexis/content/content_provider.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/core/math.hpp>
#include <cuexis/core/thread_checker.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/runtime/runtime_frame.hpp>
#include <cuexis/runtime/runtime_session.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace cuexis::playback {

using detail::SnapshotEntity;
using detail::SnapshotLayout;

inline std::atomic<std::uint64_t> nextPlaybackSessionToken{1};

[[nodiscard]] inline auto allocatePlaybackSessionToken() noexcept -> std::uint64_t {
    const auto token = nextPlaybackSessionToken.fetch_add(1, std::memory_order_relaxed);
    if (token == 0) {
        std::terminate();
    }
    return token;
}

[[nodiscard]] inline auto runtimeFrame(const RuntimeFrame& frame) noexcept
    -> runtime::RuntimeFrame {
    return runtime::RuntimeFrame{.chartTimeMs = frame.chartTimeMs,
                                 .simulationDeltaTimeMs = frame.simulationDeltaTimeMs,
                                 .timeDiscontinuityId = frame.timeDiscontinuityId};
}

[[nodiscard]] inline auto ownerError(std::string_view operation) -> core::Error {
    return core::Error{"playback.session.not_owner_thread",
                       "PlaybackSession belongs to another thread"}
        .withContext("operation", std::string{operation});
}

[[nodiscard]] inline auto reentryError(std::string_view operation) -> core::Error {
    return core::Error{"playback.session.reentrant",
                       "PlaybackSession cannot be re-entered while an operation is active"}
        .withContext("operation", std::string{operation});
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
// Minimal internal lease for the one candidate-path dereference of a PreparedPlayback owner.
// The session owns the lease; a prepared candidate holds only a weak reference, so a destroyed
// session expires it and the dereference is skipped instead of following a dangling pointer.
struct PreparedOwnerLease final {
    PlaybackSession* session{};
    std::uint64_t token{};
};
// The compiled-content realtime binding. The v3 prepared run is the sole runtime owner; the
// public configuration is retained only because the clock calibration and input mapping are not
// part of the prepared records. Legacy content keeps its binding inside GameplayContentStorage.
struct CompiledRealtimeBinding final {
    GameplayConfiguration configuration;
    judgement::runtime::PreparedGameplay prepared;
    // Copied from the compiled timing/product at prepare; begin fills the run and clock mapping.
    detail::PreparedClockMapping clockMapping;
};
#endif

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
inline auto gameplayError(std::string_view detail) -> core::Error {
    return core::Error{"playback.gameplay.invalid", std::string{detail}}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false");
}

inline auto prepareProjection(const detail::LegacyGameplayContent& content,
                              const SnapshotLayout& layout)
    -> core::Result<detail::PreparedProjection> {
#if defined(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    // Product tag: the projection index maps are session-scoped and capped as state.index.
    const internal::pd::memory::TagScope tag{internal::pd::memory::ownerMain,
                                             internal::pd::memory::domainIndex};
#endif
    for (const auto& requirement :
         content.capsule.gameplay.assembled().graph.derivedCapabilities.capabilities) {
        if (std::ranges::none_of(detail::PresentationProjectionAdapter::capabilities,
                                 [&](const auto& supported) {
                                     return supported.first == requirement.capabilityId &&
                                            supported.second == requirement.revision;
                                 }))
            return core::unexpected(
                core::Error{"capability.unknown", "Unsupported presentation binding capability"}
                    .withContext("category", "unknown_capability")
                    .withContext("severity", "error")
                    .withContext("faulted", "false")
                    .withContext("capabilityId", requirement.capabilityId)
                    .withContext("fieldPath", "derivedCapabilities.capabilityId"));
    }
    std::map<std::string, std::size_t, std::less<>> targets;
    for (std::size_t i = 0; i < layout.entities.size(); ++i)
        if (layout.entities[i].mesh)
            targets.emplace(layout.entities[i].id.value, i);
    return detail::PresentationProjectionAdapter::prepare(content.bindings, std::move(targets));
}

inline auto projectionTargetExists(const SnapshotLayout& layout,
                                   const runtime::RuntimeSession& runtimeSession, std::size_t index,
                                   std::string_view id) -> core::Result<bool> {
    if (index >= layout.entities.size())
        return false;
    const auto& target = layout.entities[index];
    if (target.id.value != id || !target.mesh)
        return false;
    auto current = runtime::detail::PresentationAccess::state(runtimeSession);
    if (!current)
        return core::unexpected(std::move(current.error()));
    bool present{};
    auto checked = runtime::detail::PresentationAccess::read(
        runtimeSession, {layout.runtimeOwner, layout.runtimeLayout, current->stamp.version},
        [&](const runtime::detail::PresentationRead& view) -> core::Result<void> {
            auto value = view.readObject(target.runtimeIndex);
            if (!value)
                return core::unexpected(std::move(value.error()));
            present = value->id == id && value->hasRenderable;
            return {};
        });
    if (!checked)
        return core::unexpected(std::move(checked.error()));
    return present;
}
#endif

class SessionOperation final {
  public:
    explicit SessionOperation(bool& active) noexcept : active_(active) {
        active_ = true;
    }

    ~SessionOperation() noexcept {
        active_ = false;
    }

    SessionOperation(const SessionOperation&) = delete;
    auto operator=(const SessionOperation&) -> SessionOperation& = delete;

  private:
    bool& active_;
};

struct PlaybackSession::State final {
    State() = default;
    core::ThreadChecker ownerThread;
    // ResourceManager must outlive RuntimeSession and its ResourceScope.
    std::shared_ptr<content::IContentProvider> contentProvider;
    std::unique_ptr<assets::ResourceManager> resourceManager;
    std::string activeChartJson;
    std::unique_ptr<runtime::RuntimeSession> runtimeSession;
    SnapshotLayout snapshotLayout;
    internal::presentation::RevisionClock presentationClock;
    const std::uint64_t presentationSessionScope{allocatePlaybackSessionToken()};
    std::optional<detail::CommittedPresentationState> committedPresentation;
    // Committed reduced author framing table and the candidate token minted by the owning commit.
    // Both are pure values copied from the prepared candidate; extraction reads them in the same
    // owner/descriptor window as the snapshot and projection.
    std::vector<experimental::FrameFraming> framings;
    std::optional<double> presentationEndMs;
    std::optional<PresentationCandidateToken> committedPresentationToken;
    void publishPresentation(internal::presentation::Mutation& mutation,
                             detail::CommittedPresentationState descriptor) noexcept {
        mutation.publish();
        if (!runtimeSession) {
            committedPresentation.reset();
            return;
        }
        const auto runtime = runtime::detail::PresentationAccess::installedState(*runtimeSession);
        descriptor.sessionScope = presentationSessionScope;
        descriptor.resultVersion = presentationClock.version;
        descriptor.contentRevision = presentationClock.layout;
        descriptor.layoutRevision = presentationClock.layout;
        descriptor.worldRevision = runtime.stamp.version;
        descriptor.updateOrdinal = presentationClock.updates;
        descriptor.runtime = runtime.stamp;
        committedPresentation = descriptor;
    }
    std::optional<RuntimeFrame> lastFrame;
    core::Diagnostics diagnostics;
    core::Diagnostics lastOperationDiagnostics;
    std::optional<ChartInfo> activeChartInfo;
    std::optional<PlaybackContentInfo> activeContentInfo;
    std::optional<PlaybackMode> activeMode;
    std::optional<PreparedSemanticIdentity> semanticIdentity;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<chart::CandidateRuntimeMetadata> candidateMetadata;
#endif
    ChartParameterSet parameters;
    std::uint64_t sessionToken{allocatePlaybackSessionToken()};
    std::uint64_t generation{1};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<ExecutionFence> hostFence;
    std::optional<ControlRequest> acceptedHostControl;
    std::uint64_t hostDecision{};
    std::optional<std::uint64_t> acceptedHostDecision;
    std::optional<HostContext> confirmedHostContext;
    // Content identity active when the control was admitted. The accepted proof survives the
    // content unload of its own Close, but a different committed content invalidates it.
    std::optional<PreparedSemanticIdentity> acceptedControlContentIdentity;
    bool hostCommitAuthorized{};
    std::shared_ptr<PreparedOwnerLease> preparedOwnerLease;
#endif
    // Content unload removes the active content and its execution projection. It deliberately
    // keeps the accepted host control, its decision and the retained fence/context: a directed
    // Close retires content before its terminal owner proof arrives, and retire replays must
    // still validate the accepted proof. Control identity is cleared by the Close terminal.
    [[nodiscard]] auto unloadContent() -> core::Result<void>;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Terminal Close acknowledgement: the retained control identity no longer anchors a replay.
    // The host step ledger owns the applied retire/close receipts from this point on.
    void clearControlIdentity() noexcept;
#endif
    void bumpGeneration() noexcept {
        if (++generation == 0) {
            sessionToken = allocatePlaybackSessionToken();
            generation = 1;
        }
    }

    SessionState sessionState{SessionState::Empty};
    bool operationActive{};
    PlaybackCapabilitySet capabilities;
    std::optional<detail::PreparedPresentation> presentation;
    std::uint64_t nextCandidateGeneration{1};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    GameplayContent gameplayContent;
    // Present only for a compiled v5 content. The legacy Fold mode owns its configuration inside
    // `GameplayContentStorage`; a compiled run has no legacy storage, so the realtime clock binding
    // retains the prepared handle and the public declarations it needs.
    std::optional<CompiledRealtimeBinding> compiledRealtime;
    std::unique_ptr<judgement::JudgementSession> gameplay;
    // Settlement bind identity is independent of `generation`: ordinary session updates
    // must not stale a buffer, while a successful content/run rebind must mint a new one.
    std::uint64_t gameplayBindingGeneration{1};
    void bumpGameplayBindingGeneration() noexcept {
        if (++gameplayBindingGeneration == 0) {
            sessionToken = allocatePlaybackSessionToken();
            gameplayBindingGeneration = 1;
        }
    }
    // The single owning session. A legacy Fold run and a v3 advance run are
    // mutually exclusive modes of this same object; v3 has no parallel fields here.
    GameplayState gameplayState{GameplayState::Inactive};
    std::unique_ptr<judgement::ExecutionScheduler> executionScheduler;
    // Transfer only across explicit state replacement; the active scheduler owns the frontier.
    std::optional<std::uint64_t> pendingRetiredRequestFloor;
    std::optional<RealtimeClock> realtimeClock;
    std::optional<detail::PreparedClockMapping> compiledClockMapping;
    std::optional<GameplayExecutionContext> executionContext;
    std::optional<ClockMappingConfiguration> executionMapping;
    std::optional<TailClockTransition> tailTransition;
    bool realtimeWasStarted{};
    auto syncExecutionState() -> core::Result<void> {
        const auto previous = gameplayState;
        if (compiledRealtime) {
            // The legacy projection verb refuses a runtime v3 session by design. The owning
            // kernel replay is the read path for this mode; it reports the same terminal state
            // the scheduler needs without creating a second projection carrier.
            auto replay = judgement::detail::SessionAccess::replay(*gameplay);
            if (!replay)
                return core::unexpected(replay.error());
            if (replay->state == judgement::runtime::AdvanceSessionState::faulted)
                gameplayState = GameplayState::Faulted;
            else if (executionScheduler->suspended() &&
                     gameplayState != GameplayState::ResumeAborted)
                gameplayState = GameplayState::Suspended;
        } else {
            auto query = gameplay->query();
            if (!query)
                return core::unexpected(query.error());
            if (query->kernelView().state == judgement::KernelSessionState::Faulted)
                gameplayState = GameplayState::Faulted;
            else if (executionScheduler->suspended() &&
                     gameplayState != GameplayState::ResumeAborted)
                gameplayState = GameplayState::Suspended;
        }
        if (gameplayState != previous)
            bumpGeneration();
        return {};
    }
    auto sampleClock(const ClockObservation& observation, std::int64_t now)
        -> core::Result<ClockTicks> {
        if (compiledClockMapping)
            return detail::sampleCompiledClock(*compiledClockMapping, compiledClockMapping->run,
                                               observation, now);
        if (realtimeClock)
            return realtimeClock->sample(observation, now);
        return core::unexpected(
            core::Error{"host.rpa.clock_invalid", "Realtime clock is not started"});
    }
    std::optional<GameplayAdvanceReceipt> gameplayReceipt;
    detail::PreparedProjection gameplayProjectionIndex;
    detail::ProjectionState gameplayProjection;
    std::optional<detail::SettlementProjectionHistory> compiledProjectionHistory;
    // Reused buffer for the per-update Gameplay override writes. Kept on the session so the hot
    // path does not construct a fresh vector on every update; an empty vector still allocates a
    // container proxy under MSVC Debug iterator level 2. Cleared before each rebuild, and only
    // the compiled projection path fills it.
    std::vector<runtime::PropertyOverrideWrite> gameplayWrites;
#endif
};

struct PreparedPlayback::State final {
    PlaybackSession* owner{};
    std::uint64_t ownerToken{};
    std::uint64_t expectedGeneration{};
    bool replacement{};
    core::ThreadChecker ownerThread;
    std::shared_ptr<content::IContentProvider> contentProvider;
    std::unique_ptr<assets::ResourceManager> resourceManager;
    std::string chartJson;
    std::unique_ptr<runtime::RuntimeSession> runtimeSession;
    SnapshotLayout snapshotLayout;
    ChartInfo chartInfo;
    PlaybackContentInfo contentInfo;
    ChartParameterSet parameters;
    PreparedSemanticIdentity semanticIdentity;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::optional<chart::CandidateRuntimeMetadata> candidateMetadata;
#endif
    std::optional<assets::AudioSourceLease> audioSourceLease;
    core::Diagnostics diagnostics;
    core::Diagnostics lastOperationDiagnostics;
    std::optional<RuntimeFrame> targetFrame;
    // Prepared pure framing values. The source prepare path leaves this empty until an author
    // Chart v5 reader or the library-internal test wiring attaches a validated table.
    std::vector<experimental::FrameFraming> framings;
    std::optional<double> presentationEndMs;
    SessionState committedState{SessionState::Ready};
    std::optional<detail::PreparedPresentation> presentation;
    std::uint64_t candidateGeneration{};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    GameplayContent gameplayContent;
    std::optional<CompiledRealtimeBinding> compiledRealtime;
    std::unique_ptr<judgement::JudgementSession> gameplay;
    detail::PreparedProjection gameplayProjectionIndex;
    std::optional<detail::SettlementProjectionHistory> compiledProjectionHistory;
    // F509 lifetime guard and the candidate-path owner dereference counter it controls.
    std::weak_ptr<PreparedOwnerLease> ownerLease;
    std::uint64_t ownerDereferences{};
#endif
};

} // namespace cuexis::playback
