#pragma once

#include "host_protocol.hpp"
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#endif

namespace cuexis::playback::detail {
using CommitFence = ExecutionFence;
struct AdvanceRetentionProgress final {
    GameplayExecutionContext identityContext;
    std::optional<std::uint64_t> lastAcceptedId, reclaimedThrough;
};
// Prepared stays on its owner; only CPU-owning data crosses this non-installed bridge.
struct HostCoordinationAccess final {
    [[nodiscard]] static auto validateControlProof(const PlaybackSession&, const StepRequest&,
                                                   const ControlReceipt&) -> core::Result<void>;
    [[nodiscard]] static auto
    materialize(PreparedPlayback&, const PresentationCapabilities&, const PresentationRequest&,
                std::uint64_t rendererInstance, std::uint64_t rendererGeneration,
                std::uint64_t controlSequence) -> core::Result<PresentationCandidateInput>;
    [[nodiscard]] static auto enterControlFence(PlaybackSession&, const ControlReceipt&)
        -> core::Result<CommitFence>;
    [[nodiscard]] static auto currentFence(const PlaybackSession&) -> core::Result<CommitFence>;
    [[nodiscard]] static auto enterFence(PlaybackSession&, const PresentationCandidateInput&)
        -> core::Result<CommitFence>;
    [[nodiscard]] static auto commit(PlaybackSession&, PreparedPlayback&&, CommitFence,
                                     const ControlReceipt&) -> core::Result<void>;
    [[nodiscard]] static auto commitOnce(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                                         PreparedPlayback&&, CommitFence, const ControlReceipt&)
        -> core::Result<StepReceipt>;
    [[nodiscard]] static auto retireSoftware(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                                             const ControlReceipt&) -> core::Result<StepReceipt>;
    [[nodiscard]] static auto completeClose(PlaybackSession&, CommitFence, const ControlReceipt&)
        -> core::Result<void>;
    [[nodiscard]] static auto acceptControl(PlaybackSession&, HostCoordinator&,
                                            const ControlRequest&) -> core::Result<ControlReceipt>;
    [[nodiscard]] static auto acceptControlAtOwner(PlaybackSession&, const ControlRequest&)
        -> core::Result<std::uint64_t>;
    [[nodiscard]] static auto leaveFence(PlaybackSession&, CommitFence, const ControlReceipt&)
        -> core::Result<void>;
    [[nodiscard]] static auto generation(const PlaybackSession&) -> core::Result<std::uint64_t>;
    [[nodiscard]] static auto executionOwnerState(const PlaybackSession&)
        -> core::Result<ExecutionOwnerState>;
    [[nodiscard]] static auto sessionScope(const PlaybackSession&) -> core::Result<std::uint64_t>;
    [[nodiscard]] static auto validateFrameContext(const PlaybackSession&, const HostContext&)
        -> core::Result<void>;
    [[nodiscard]] static auto validateControlBinding(const PlaybackSession&, const StepRequest&)
        -> core::Result<void>;
    [[nodiscard]] static auto currentRuntimeFrame(const PlaybackSession&)
        -> core::Result<RuntimeFrame>;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] static auto advanceRetention(const PlaybackSession&)
        -> core::Result<AdvanceRetentionProgress>;
    [[nodiscard]] static auto mapRealtimeClock(PlaybackSession&, const ClockObservation&,
                                               std::int64_t now) -> core::Result<ClockTicks>;
    [[nodiscard]] static auto revokeRealtimePermission(PlaybackSession&) -> core::Result<void>;
    [[nodiscard]] static auto archiveCut(const PlaybackSession&, const GameplayReplay&,
                                         GameplayTick) -> core::Result<GameplayReplayCut>;
    [[nodiscard]] static auto reconciliationOrdinal(const PlaybackSession&)
        -> core::Result<std::uint64_t>;
    [[nodiscard]] static auto feedbackMembership(const PlaybackSession&, std::uint64_t scope)
        -> core::Result<std::vector<FeedbackObservation>>;
    [[nodiscard]] static auto samplePresentation(PlaybackSession&, GameplayPresentationTick,
                                                 const RuntimeFrame&) -> core::Result<void>;
    [[nodiscard]] static auto applyRetry(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                                         const ControlReceipt&, const SchedulingProfile&,
                                         const std::string&) -> core::Result<StepReceipt>;
    [[nodiscard]] static auto
    applySeek(PlaybackSession&, OwnerStepLedger&, const StepRequest&, const ControlReceipt&,
              const GameplayReplay&, GameplayTick, const GameplayReplayCut&,
              std::span<const GameplayCheckpoint>, GameplayPresentationTick, const RuntimeFrame&,
              SchedulingProfile, ClockMappingConfiguration, const std::string&)
        -> core::Result<StepReceipt>;
    [[nodiscard]] static auto resumeIdentity(const PlaybackSession&, const GameplayReconciliation&)
        -> core::Result<PreparedSemanticIdentity>;
    [[nodiscard]] static auto applyPause(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                                         std::int64_t now = 0) -> core::Result<StepReceipt>;
    [[nodiscard]] static auto
    applyPauseSettlement(PlaybackSession&, OwnerStepLedger&, const StepRequest&, std::int64_t now,
                         GameplaySettlementBuffer&, std::optional<GameplayStepSettlement>&,
                         std::optional<core::Error>&) -> core::Result<StepReceipt>;
    [[nodiscard]] static auto applyResume(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                                          const GameplayReconciliation&, GameplayExecutionContext,
                                          const ClockObservation&, std::int64_t now,
                                          const StepReceipt* routeReceipt)
        -> core::Result<StepReceipt>;
    [[nodiscard]] static auto
    applyResumeSettlement(PlaybackSession&, OwnerStepLedger&, const StepRequest&,
                          const GameplayReconciliation&, GameplayExecutionContext,
                          const ClockObservation&, std::int64_t now,
                          const StepReceipt* routeReceipt, std::optional<std::int64_t> tailResumeAt,
                          GameplaySettlementBuffer&, std::optional<GameplayStepSettlement>&,
                          std::optional<core::Error>&) -> core::Result<StepReceipt>;
    [[nodiscard]] static auto requestAdvanceSettlement(PlaybackSession&, GameplayAdvanceRequest,
                                                       const ClockObservation&, std::int64_t,
                                                       GameplaySettlementBuffer&,
                                                       std::optional<GameplaySealedSettlement>&)
        -> core::Result<GameplayAdvanceSettlementReply>;
    [[nodiscard]] static auto captureSettlement(PlaybackSession&, const GameplayCaptureDelivery&,
                                                const ClockObservation&, std::int64_t,
                                                GameplaySettlementBuffer&,
                                                std::optional<GameplaySealedSettlement>&)
        -> core::Result<GameplayCaptureSettlementReply>;
    [[nodiscard]] static auto applyStopSettlement(PlaybackSession&, const GameplayStopCut&,
                                                  GameplaySettlementBuffer&,
                                                  std::optional<GameplayAdvanceOutcome>&)
        -> core::Result<void>;
#endif
};
} // namespace cuexis::playback::detail
