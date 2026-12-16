#pragma once

// Private implementation shared by the experimental facade and the execution host.
#include <cuexis/playback/execution_control.hpp>
#include <cuexis/playback/execution_coordination.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#include <cuexis/playback/playback_session.hpp>

namespace cuexis::playback::detail {
struct CandidateAccess final {
    // Synchronous owner capabilities; the host owns threads, devices and step ledgers.

    [[nodiscard]] static auto enterExecutionFence(PlaybackSession& self,
                                                  const PresentationCandidateInput& input)
        -> core::Result<ExecutionFence>;
    [[nodiscard]] static auto
    commitExecutionCandidate(PlaybackSession& self, PreparedPlayback&& prepared,
                             ExecutionFence fence, const ControlReceipt& ready)
        -> core::Result<void>;
    [[nodiscard]] static auto releaseExecutionFence(PlaybackSession& self, ExecutionFence fence,
                                                    const ControlReceipt& confirmed)
        -> core::Result<void>;
    [[nodiscard]] static auto validateExecutionControlBinding(const PlaybackSession& self,
                                                              const StepRequest& request)
        -> core::Result<void>;
    [[nodiscard]] static auto validateExecutionFrameContext(const PlaybackSession& self,
                                                            const HostContext& context)
        -> core::Result<void>;
    [[nodiscard]] static auto acceptExecutionControl(PlaybackSession& self,
                                                     const ControlRequest& request)
        -> core::Result<std::uint64_t>;
    [[nodiscard]] static auto enterExecutionFence(PlaybackSession& self,
                                                  const ControlReceipt& proof)
        -> core::Result<ExecutionFence>;
    [[nodiscard]] static auto executionFence(const PlaybackSession& self)
        -> core::Result<ExecutionFence>;
    [[nodiscard]] static auto completeExecutionClose(PlaybackSession& self, ExecutionFence fence,
                                                     const ControlReceipt& proof)
        -> core::Result<void>;
    [[nodiscard]] static auto invalidateGameplayClock(PlaybackSession& self) -> core::Result<void>;
    [[nodiscard]] static auto mapGameplayClock(PlaybackSession& self, const ClockObservation& clock,
                                               std::int64_t now) -> core::Result<ClockTicks>;
    [[nodiscard]] static auto gameplayReplayCut(const PlaybackSession& self,
                                                const GameplayReplay& replay, GameplayTick horizon)
        -> core::Result<GameplayReplayCut>;
    [[nodiscard]] static auto gameplayFeedback(const PlaybackSession& self,
                                               const std::uint64_t scope)
        -> core::Result<std::vector<FeedbackObservation>>;
    [[nodiscard]] static auto sampleGameplayPresentation(PlaybackSession& self,
                                                         GameplayPresentationTick tick,
                                                         const RuntimeFrame& frame)
        -> core::Result<void>;
    [[nodiscard]] static auto executionOwnerState(const PlaybackSession& self)
        -> core::Result<ExecutionOwnerState>;
    [[nodiscard]] static auto executionStepEffects(const PlaybackSession& self)
        -> core::Result<StepEffects>;
    [[nodiscard]] static auto retireExecutionStep(PlaybackSession& self, const StepRequest& request,
                                                  const ControlReceipt& proof)
        -> core::Result<void>;
    [[nodiscard]] static auto pauseExecutionStep(PlaybackSession& self, const StepRequest& request,
                                                 std::int64_t now) -> core::Result<void>;
    [[nodiscard]] static auto resumeExecutionStep(PlaybackSession& self, const StepRequest& request,
                                                  const GameplayReconciliation& reconciliation,
                                                  GameplayExecutionContext context,
                                                  const ClockObservation& clock, std::int64_t now,
                                                  const StepReceipt* routeReceipt)
        -> core::Result<void>;
    [[nodiscard]] static auto seekExecutionStep(
        PlaybackSession& self, const StepRequest& request, const ControlReceipt& proof,
        const GameplayReplay& archive, GameplayTick horizon, const GameplayReplayCut& cut,
        std::span<const GameplayCheckpoint> checkpoints, GameplayPresentationTick tick,
        const RuntimeFrame& frame, SchedulingProfile profile, ClockMappingConfiguration mapping,
        const std::string& domain) -> core::Result<void>;

    [[nodiscard]] static auto prepareGameplayLoad(PlaybackSession& self, PlaybackSource&&,
                                                  PlaybackMode, const GameplayContent&)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] static auto prepareGameplayReload(PlaybackSession& self, PlaybackSource&&,
                                                    const GameplayContent&, ReloadPolicy)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] static auto submitGameplay(PlaybackSession& self, std::span<const GameplayInput>)
        -> core::Result<void>;
    [[nodiscard]] static auto advanceGameplay(PlaybackSession& self, GameplayTick,
                                              GameplayPresentationTick, const RuntimeFrame&)
        -> core::Result<void>;
    [[nodiscard]] static auto gameplayState(const PlaybackSession& self)
        -> core::Result<GameplayState>;
    [[nodiscard]] static auto queryGameplayCapability(
        const PlaybackSession& self, std::string_view id, std::string_view revision,
        const GameplayConfiguration* pending = nullptr) -> core::Result<GameplayCapabilityQuery>;
    [[nodiscard]] static auto queryGameplay(const PlaybackSession& self)
        -> core::Result<GameplayResult>;
    [[nodiscard]] static auto queryGameplayPresentation(const PlaybackSession& self)
        -> core::Result<GameplayPresentationMap>;
    [[nodiscard]] static auto gameplayAdvanceReceipt(const PlaybackSession& self)
        -> core::Result<GameplayAdvanceReceipt>;
    [[nodiscard]] static auto archiveGameplay(const PlaybackSession& self)
        -> core::Result<GameplayReplay>;
    [[nodiscard]] static auto snapshotGameplay(const PlaybackSession& self)
        -> core::Result<GameplaySnapshot>;
    [[nodiscard]] static auto evaluateGameplayReplay(const PlaybackSession& self,
                                                     const GameplayReplay&)
        -> core::Result<GameplayReplayEvaluation>;
    [[nodiscard]] static auto restoreGameplay(PlaybackSession& self, const GameplaySnapshot&,
                                              GameplayPresentationTick, const RuntimeFrame&)
        -> core::Result<void>;
    [[nodiscard]] static auto seekGameplay(PlaybackSession& self, const GameplayReplay&,
                                           GameplayTick, GameplayPresentationTick,
                                           const RuntimeFrame&) -> core::Result<void>;
    [[nodiscard]] static auto checkpointGameplay(const PlaybackSession& self, const GameplayReplay&,
                                                 GameplayTick) -> core::Result<GameplayCheckpoint>;
    [[nodiscard]] static auto seekGameplay(PlaybackSession& self, const GameplayReplay&,
                                           GameplayTick, const GameplayReplayCut&,
                                           std::span<const GameplayCheckpoint>,
                                           GameplayPresentationTick, const RuntimeFrame&)
        -> core::Result<void>;
    [[nodiscard]] static auto controlGameplay(PlaybackSession& self, GameplayControl)
        -> core::Result<void>;
    [[nodiscard]] static auto
    beginRealtimeGameplay(PlaybackSession& self, SchedulingProfile, ClockMappingConfiguration,
                          GameplayExecutionContext, std::string monotonicDomain)
        -> core::Result<void>;
    [[nodiscard]] static auto beginRealtimeTail(PlaybackSession& self, const ClockObservation&,
                                                std::uint64_t tailSegment, TailProfile,
                                                std::int64_t nowMonotonicUs)
        -> core::Result<TailClockTransition>;
    [[nodiscard]] static auto
    deliverGameplayCapture(PlaybackSession& self, const GameplayCaptureDelivery&,
                           const ClockObservation&, std::int64_t monotonicNowUs)
        -> core::Result<void>;
    [[nodiscard]] static auto requestGameplayAdvance(PlaybackSession& self, GameplayAdvanceRequest,
                                                     const ClockObservation&,
                                                     std::int64_t nowMonotonicUs)
        -> core::Result<GameplayAdvanceDecision>;
    [[nodiscard]] static auto queryGameplayAdvance(const PlaybackSession& self,
                                                   std::uint64_t requestId)
        -> core::Result<GameplayAdvanceDecision>;
    [[nodiscard]] static auto retireGameplayAdvance(PlaybackSession& self, std::uint64_t requestId)
        -> core::Result<void>;
    [[nodiscard]] static auto acceptGameplayControl(PlaybackSession& self, GameplayExecutionContext,
                                                    std::uint64_t commandOrdinal)
        -> core::Result<void>;
    [[nodiscard]] static auto pauseRealtimeGameplay(PlaybackSession& self,
                                                    std::int64_t nowMonotonicUs = 0)
        -> core::Result<void>;
    [[nodiscard]] static auto
    resumeRealtimeGameplay(PlaybackSession& self, const GameplayReconciliation&,
                           GameplayExecutionContext, const ClockObservation&,
                           std::int64_t nowMonotonicUs, bool finalRouteApplied,
                           std::optional<std::int64_t> tailResumeAt = {}) -> core::Result<void>;
    [[nodiscard]] static auto gameplayExecutionLag(const PlaybackSession& self,
                                                   GameplayTick clockHorizon)
        -> core::Result<GameplayExecutionLag>;
    [[nodiscard]] static auto validateExecutionControlProof(const PlaybackSession& self,
                                                            const StepRequest&,
                                                            const ControlReceipt&)
        -> core::Result<void>;
    [[nodiscard]] static auto
    executionAdvanceRetention(const PlaybackSession& self,
                              GameplayExecutionContext& identityContext,
                              std::optional<std::uint64_t>& lastAcceptedId,
                              std::optional<std::uint64_t>& reclaimedThrough) -> core::Result<void>;
    [[nodiscard]] static auto gameplayWriteGuard(const PlaybackSession& self) -> core::Result<void>;
    [[nodiscard]] static auto attachGameplay(PlaybackSession& self, PreparedPlayback&,
                                             const GameplayContent&) -> core::Result<void>;
    [[nodiscard]] static auto
    fromCxcFileGameplayEntry(const std::filesystem::path&, std::string entryPath,
                             const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                             GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromCxcMemoryGameplayEntry(std::vector<std::byte>, std::string entryPath,
                               const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                               GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromFilesystemGameplayEntry(const std::filesystem::path&, std::string entryPath,
                                const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                                GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromGameplayEntry(
        std::string sourceId, std::string metadataJson, std::vector<std::byte> entryBytes,
        const GameplayConfiguration&, GameplayConfigurationDecodeBudget metadataBudget,
        GameplayGraphDecodeBudget graphBudget, std::vector<PlaybackAssetDescriptor> assets,
        std::shared_ptr<content::IContentProvider>, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromGameplayPacked(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                       const GameplayConfiguration& configuration,
                       std::vector<PlaybackAssetDescriptor> assets,
                       std::shared_ptr<content::IContentProvider> provider,
                       GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromGameplayGraph(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                      const GameplayConfiguration& configuration, GameplayGraphDecodeBudget budget,
                      std::vector<PlaybackAssetDescriptor> assets,
                      std::shared_ptr<content::IContentProvider> provider,
                      GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromGameplayEncoded(
        std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
        const GameplayConfiguration& configuration, std::vector<PlaybackAssetDescriptor> assets,
        std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent,
        std::optional<GameplayGraphDecodeBudget> graphBudget,
        std::optional<std::string_view> expectedCompiledSemanticIdentity = {})
        -> core::Result<PlaybackSource>;
};
} // namespace cuexis::playback::detail
