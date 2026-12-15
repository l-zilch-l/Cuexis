#pragma once

#include "frame_delivery.hpp"
#include "frame_observation.hpp"
#include "host_candidate.hpp"
#include "owner_channel.hpp"
#include <atomic>
#include <chrono>
#include <cuexis_internal/execution_diagnostics.hpp>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <variant>
#include <vector>

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include "completed_run.hpp"
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#endif
#include <memory>

namespace cuexis::playback::detail {
struct SessionPrepareSource final {
    PlaybackSource source;
    PlaybackMode mode{PlaybackMode::ChartClock};
    PresentationCapabilities capabilities;
    PresentationRequest presentation;
    std::uint64_t rendererInstance{}, rendererGeneration{}, controlSequence{};
    std::optional<ReloadPolicy> reload;
    std::optional<GameplayContent> gameplay;
    RuntimeFrame targetFrame{};
};
struct SessionAcceptControl final {
    ControlRequest request;
};
struct SessionSoftwarePrepare final {
    StepRequest request;
};
struct SessionSoftwareFence final {
    StepRequest request;
    ControlReceipt proof;
};
struct SessionSoftwareCommit final {
    StepRequest request;
    ControlReceipt proof;
};
struct SessionRealtimeStart final {
    SchedulingProfile profile;
    ClockMappingConfiguration mapping;
    GameplayExecutionContext context;
    std::string monotonicDomain;
};
struct SessionCaptureDelivery final {
    GameplayCaptureDelivery delivery;
    ClockObservation clock;
};
struct SessionAdvance final {
    GameplayAdvanceRequest request;
    ClockObservation clock;
};
struct SessionCoherentAdvance final {
    GameplayExecutionContext context;
    std::uint64_t requestId{}, commandOrdinal{};
    ClockObservation clock;
    friend auto operator==(const SessionCoherentAdvance&, const SessionCoherentAdvance&)
        -> bool = default;
};
struct SessionQueryAdvance final {
    std::uint64_t requestId{};
};
struct SessionTailStart final {
    ClockObservation eof;
    std::uint64_t segment{};
    TailProfile profile;
};
struct SessionRetireAdvance final {
    std::uint64_t requestId{};
};
struct SessionPause final {
    StepRequest request;
    ControlReceipt proof;
};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
struct SessionPauseSettlement final {
    StepRequest request;
    ControlReceipt proof;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
};
// The compiled Pause reply carries back the owning P slot and the drained terminal settlement.
struct SessionPauseResult final {
    StepReceipt receipt;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
    std::optional<GameplayStepSettlement> settlement;
    std::optional<core::Error> error;
};
struct SessionResumeSettlement final {
    StepRequest request;
    ControlReceipt proof;
    GameplayReconciliation reconciliation;
    GameplayExecutionContext context;
    ClockObservation clock;
    StepReceipt routeReceipt;
    std::optional<std::int64_t> tailResumeAt;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
};
struct SessionResumeResult final {
    StepReceipt receipt;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
    std::optional<GameplayStepSettlement> settlement;
    std::optional<core::Error> error;
};
#endif
struct SessionResume final {
    StepRequest request;
    ControlReceipt proof;
    GameplayReconciliation reconciliation;
    GameplayExecutionContext context;
    ClockObservation clock;
    StepReceipt routeReceipt;
};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
struct SessionStop final {
    GameplayTick cutoff;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
};
// The host-visible Stop result: the owner proof plus the sealed prefix. The host validates it
// through hostStopReceipt and closes the receipt/rail latches before delivering the owning value.
struct SessionStopResult final {
    HostStopProof proof;
    std::optional<GameplayAdvanceOutcome> outcome;
    std::shared_ptr<GameplaySettlementBuffer> buffer;
    std::optional<core::Error> error;
};
#endif
struct SessionConfirmControl final {
    ControlReceipt proof;
    std::uint64_t projectionScope{};
};
struct SessionSample final {
    HostContext context;
    std::uint64_t projectionScope{}, frameId{};
    std::int64_t presentationTick{};
    RuntimeFrame runtimeFrame{};
    FrameViewport viewport{};
    bool realtime{};
    bool frozen{};
    RetainedPresentation retained;
};
struct SessionPresentReceipt final {
    PresentReceipt receipt;
};
struct SessionUpdatePresentation final {
    HostContext context;
    std::uint64_t projectionScope{};
    std::int64_t presentationTick{};
    RuntimeFrame runtimeFrame;
    bool realtime{};
};
struct FrameDeliveryLayout final {
    std::size_t bytes{}, objects{}, members{};
};
struct SessionDeliveryLayout final {};
struct SessionRegisterConsumer final {
    std::uint64_t operationId{};
    HostContext context;
    ConsumerProfile profile;
};
struct SessionConfirmConsumer final {
    RegistrationReceipt receipt;
    bool revoke{};
};
struct SessionRevokeConsumer final {
    std::uint64_t consumerId{};
};
struct SessionRequestFrame final {
    FrameRequest request;
};
struct SessionRevokeRetained final {
    std::uint64_t consumerId{}, serial{};
};
struct SessionFeedbackQuery final {
    FeedbackId id;
};
struct SessionObservationQuery final {};
struct ObservationInfo final {
    std::size_t retainedAttempts{}, bytes{}, peakBytes{};
    std::uint64_t retainedFirst{}, retainedLast{}, lossEvents{};
    std::vector<FrameObservationLedger::CoverageInterval> incomplete;
    bool exactLossCount{}, attemptsEvicted{}, feedbackEvicted{}, receiptLoss{}, historyMisses{};
};
struct SessionDeliveryMetrics final {};
struct SessionPreparedFramings final {};
struct SessionArchive final {};
struct SessionSnapshot final {};
struct SessionEvaluateReplay final {
    GameplayReplay archive;
};
struct SessionLag final {
    GameplayTick horizon;
};
struct SessionArchiveCut final {
    GameplayReplay archive;
    GameplayTick horizon{};
};
struct SessionSeek final {
    StepRequest request;
    ControlReceipt proof;
    GameplayReplay archive;
    GameplayTick horizon{};
    GameplayReplayCut cut{};
    std::vector<GameplayCheckpoint> checkpoints;
    GameplayPresentationTick presentationTick{};
    RuntimeFrame runtimeFrame{};
};
struct SessionSoftwareRetire final {
    StepRequest request;
    ControlReceipt proof;
};
struct SessionSoftwareClose final {
    StepRequest request;
    ControlReceipt proof;
};
struct SessionCancelStep final {
    StepRequest request;
};
struct SessionQueryStep final {
    StepKey key;
};
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
struct SessionRpaObservation final {};
struct SessionRpaSeekObservation final {};
#endif
struct SessionInspect final {};
struct SessionGameplayResult final {};
struct SessionInspection final {
    SessionState state{};
    std::uint64_t generation{};
    std::thread::id ownerThread;
    std::optional<std::uint64_t> reconciliationOrdinal;
    std::uint64_t sessionScope{};
};
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
struct GameplaySettlementCommand;
struct SessionSettlementReply;
// The controller-owned P slot delivered by the realtime start terminal. Legacy realtime keeps the
// historical monostate reply because it has no v3 runtime owner to bind.
struct SessionRetry final {
    StepRequest request;
    ControlReceipt proof;
};
struct SessionRetryBuffer final {};
struct SessionRealtimeStarted final {
    std::shared_ptr<GameplaySettlementBuffer> buffer;
    std::optional<double> presentationEndMs{};
};
#endif
using SessionCommand = std::variant<
    SessionInspect, SessionGameplayResult, SessionPrepareSource, SessionAcceptControl,
    SessionSoftwarePrepare, SessionSoftwareFence, SessionSoftwareCommit, SessionRealtimeStart,
    SessionCaptureDelivery, SessionAdvance, SessionCoherentAdvance, SessionTailStart,
    SessionQueryAdvance, SessionRetireAdvance, SessionPause, SessionResume, SessionConfirmControl,
    SessionSample, SessionPresentReceipt, SessionUpdatePresentation, SessionDeliveryLayout,
    SessionRegisterConsumer, SessionConfirmConsumer, SessionRevokeConsumer, SessionRequestFrame,
    SessionRevokeRetained, SessionDeliveryMetrics, SessionFeedbackQuery, SessionObservationQuery,
    SessionArchive, SessionSnapshot, SessionEvaluateReplay, SessionLag, SessionArchiveCut,
    SessionSeek, SessionSoftwareRetire, SessionSoftwareClose, SessionCancelStep, SessionQueryStep,
    SessionPreparedFramings
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    ,
    SessionStop, SessionPauseSettlement, SessionResumeSettlement, SessionRetry, SessionRetryBuffer,
    std::shared_ptr<GameplaySettlementCommand>
#endif
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    ,
    SessionRpaObservation, SessionRpaSeekObservation
#endif
    >;
using SessionReply =
    std::variant<std::monostate, PresentationCandidateInput, std::uint64_t, StepReceipt,
                 GameplayAdvanceDecision, FrameEnvelope, GameplayReplay, GameplayReplayCut,
                 SessionInspection, TailClockTransition, GameplayReplayEvaluation, GameplaySnapshot,
                 GameplayExecutionLag, GameplayResult, ConsumerRegistration, DeliveryInfo,
                 FrameDeliveryLayout, StorageMetrics, FeedbackObservation, ObservationInfo,
                 std::vector<experimental::FrameFraming>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
                 ,
                 SessionStopResult, SessionPauseResult, SessionResumeResult,
                 std::shared_ptr<SessionSettlementReply>, SessionRealtimeStarted
#endif
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
                 ,
                 cuexis::internal::execution_diagnostics::rpa::OwnerCloseObservation,
                 cuexis::internal::execution_diagnostics::rpa::SeekLedger
#endif
                 >;

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
// The owner-bound origin of a settlement carried back by an advance/capture/control reply. The
// values are copied from the request that started the job; they never name a second run owner.
struct RealtimeAdvanceOrigin final {
    GameplayExecutionContext context;
    std::uint64_t requestId{}, commandOrdinal{}, decisionOrdinal{};
};
// The one owning envelope a settlement command carries. The buffer is moved into the command once;
// later SessionCommand copies only share the envelope handle, never the buffer.
struct GameplaySettlementCommand final {
    GameplaySettlementBuffer buffer;
    std::variant<SessionCaptureDelivery, SessionCoherentAdvance> operation;
};
// The first-read owning payload of a settlement reply. The worker moves the buffer out once; every
// later poll projects only `SessionSettlementStatus`, so an ACK cannot see a second copy.
struct SessionSettlementReply final {
    std::shared_ptr<GameplaySettlementBuffer> buffer;
    std::optional<GameplayAdvanceOutcome> outcome;
    std::variant<std::monostate, RealtimeAdvanceOrigin, StepKey> origin;
    std::optional<GameplayAdvanceDecision> advance;
    std::optional<StepReceipt> step;
    // Independent dispatch failure. An outcome may have been sealed before it occurred.
    // The owning buffer is still returned so the controller can retain/reuse its P slot.
    std::optional<core::Error> error;
};
// The fixed-size re-read projection of a delivered settlement reply.
struct SessionSettlementStatus final {
    bool terminal{}, taken{}, ok{};
    std::optional<GameplayAdvanceDisposition> advance;
    std::optional<StepStatus> step;
};
#endif
struct SessionWorkerConfiguration final {
    std::size_t capacity{}, controlReserve{}, stepCapacity{}, stepReserve{}, frameCapacity{},
        feedbackCapacity{};
    bool testOnly{};
    // One fixed owner clock, not a callback supplied by each job.
    std::function<std::int64_t()> monotonicNow;
    // Explicit test-only assembly limits. No accepted production defaults are implied.
    DeliveryLimits delivery{8, 8, 64U * 1024U * 1024U, 32};
    std::size_t maxFrameMembers{4096}, receiptCapacity{128};
    FrameObservationLedger::Limits observation;
    // App-internal fault injection for the StopCut query failure reply path.
    bool testFailStopQuery{};
    // Test-only replacement of the re-check accepted upper bound, to prove the guard rejects a
    // value that differs from the pre-check query.
    std::function<void(std::optional<std::uint64_t>&)> stopRecheckAcceptedThrough;
    // Optional test-only command gate; called on the session owner before dispatch.
    std::function<void(std::uint64_t, const SessionCommand&)> beforeDispatch;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Test-only access on the session owner immediately before a settlement mutation.
    std::function<void(PlaybackSession&, const SessionCommand&)> beforeSettlementForTest;
#endif
    std::function<void(std::uint64_t)> replyAcknowledged;
    // Explicit Playback capability set for the session owned by this worker. When absent the
    // historical default PlaybackSession construction (stable release capability set) is kept.
    std::optional<playback::PlaybackCapabilitySet> capabilities;
};
class SessionWorker final {
  public:
    [[nodiscard]] static auto create(SessionWorkerConfiguration)
        -> core::Result<std::unique_ptr<SessionWorker>>;
    ~SessionWorker() noexcept;
    SessionWorker(const SessionWorker&) = delete;
    auto operator=(const SessionWorker&) -> SessionWorker& = delete;
    [[nodiscard]] auto post(SessionCommand, bool control = false) -> core::Result<std::uint64_t>;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Moves the owning settlement envelope into one SessionCommand only after the channel accepts
    // the post; a rejected post leaves the caller's buffer in place.
    [[nodiscard]] auto postSettlement(GameplaySettlementCommand& command)
        -> core::Result<std::uint64_t>;
    // Terminal-state re-read projection: never copies the owning buffer. `taken` becomes true after
    // takeSettlement; repeated polls stay readable until acknowledge.
    [[nodiscard]] auto pollProjected(std::uint64_t id) -> core::Result<SessionSettlementStatus>;
    // First-read handoff of the shared settlement payload; later calls return an empty optional.
    [[nodiscard]] auto takeSettlement(std::uint64_t id)
        -> core::Result<std::optional<SessionSettlementReply>>;
#endif
    [[nodiscard]] auto poll(std::uint64_t)
        -> core::Result<std::optional<core::Result<SessionReply>>>;
    [[nodiscard]] auto acknowledge(std::uint64_t) -> core::Result<void>;
    [[nodiscard]] auto takeDelivery(std::uint64_t consumerId, std::uint64_t requestId)
        -> core::Result<std::optional<FrameEnvelope>>;
    [[nodiscard]] auto pollDelivery(std::uint64_t consumerId, std::uint64_t requestId)
        -> core::Result<DeliveryInfo>;
    [[nodiscard]] auto cancelDelivery(std::uint64_t consumerId, std::uint64_t requestId)
        -> core::Result<DeliveryInfo>;
    // Bounded observation-only inbox; failure records coverage loss, never a reliable-channel
    // fault.
    void postReceipt(const PresentReceipt&) noexcept;
    [[nodiscard]] auto storageMetrics() const -> StorageMetrics {
        return delivery_->storageMetrics();
    }
    void waitFor(std::chrono::milliseconds duration);
    void waitForReply(std::uint64_t id, std::chrono::steady_clock::duration duration);
    void requestShutdown() noexcept;
    [[nodiscard]] auto exited() const noexcept -> bool;
    [[nodiscard]] auto joinExited() -> core::Result<void>;
    [[nodiscard]] auto fault() const noexcept -> OwnerChannel<SessionCommand, SessionReply>::Fault;

  private:
    explicit SessionWorker(SessionWorkerConfiguration);
    void run() noexcept;
    SessionWorkerConfiguration configuration_;
    OwnerChannel<SessionCommand, SessionReply> channel_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    std::mutex settlementMutex_;
    std::vector<std::uint64_t> settlementTaken_;
#endif
    std::shared_ptr<FrameDelivery> delivery_;
    std::mutex receiptMutex_;
    std::vector<std::optional<PresentReceipt>> receipts_;
    std::size_t receiptRead_{}, receiptWrite_{}, receiptCount_{};
    struct ReceiptLoss final {
        std::uint64_t sessionFirst{}, sessionLast{}, scopeFirst{}, scopeLast{}, frameFirst{},
            frameLast{};
    };
    std::array<std::optional<ReceiptLoss>, 8> receiptLosses_;
    void noteLostReceipt(const PresentReceipt&) noexcept;
    std::atomic<std::uint64_t> lostReceipts_{};
    std::atomic<bool> shutdown_{}, exited_{};
    std::thread thread_;
};
} // namespace cuexis::playback::detail
