#pragma once

#include "../../execution_host/audio_worker.hpp"
#include "../../execution_host/capture_route.hpp"
#include "../../execution_host/frame_layout_binding.hpp"
#include "../../execution_host/renderer_owner.hpp"
#include "../../execution_host/session_worker.hpp"
#include "snapshot_scene.hpp"
#include <chrono>
#include <cuexis/playback/execution_coordination.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>
#include <cuexis_internal/execution_diagnostics.hpp>
#include <functional>
#include <utility>

namespace cuexis::player {
// Local sequencing only; accepted identities and effects remain owned by the existing ledgers.
enum class ExecutionClosePhase : std::uint8_t {
    idle,
    cleanup,
    revokeConsumer,
    confirmConsumer,
    retainedInput,
    archive,
    inspect,
    prepareTarget,
    prepareControl,
    postAcceptance,
    awaitAcceptance,
    acceptReplyReady,
    confirmAcceptance,
    cut,
    flush,
    audioStop,
    audioIsolate,
    softwareRetire,
    rendererRetire,
    audioRetire,
    exportEvidence,
    captureClose,
    softwareClose,
    rendererClose,
    audioClose,
    finish,
    completedProof,
    confirm,
    shutdown,
    exitWait,
    joined
};
// Application assembly only. The SDK still creates no implicit threads.
enum class SeekIdentityPolicy { canonicalContent, owningSource };
struct ExecutionHostOptions final {
    playback::PlaybackMode sourceMode{playback::PlaybackMode::ChartClock};
    playback::detail::SessionWorkerConfiguration session;
    playback::detail::AudioWorkerOptions audio;
    std::size_t hostCapacity{}, captureCapacity{}, captureReserve{};
    std::chrono::milliseconds replyDeadline{};
    // Device-wait timing belongs to the platform Player; the SDK supplies no default policy.
    // True lets the Player wait for device replies without a deadline. False keeps the
    // per-request replyDeadline above in force for ordinary waits, while Close keeps its own
    // bounded cleanup budget.
    bool deviceWaitUnbounded{};
    std::optional<playback::detail::SessionRealtimeStart> realtime;
    // App-internal policy selected by the prepared content binding; the default keeps legacy.
    playback::detail::ResumeEpochPolicy resumePolicy{
        playback::detail::ResumeEpochPolicy::legacyNewRun};
    playback::FrameViewport viewport{};
    // Installed by the Player assembly on its final OpenGlBackend instance. When present, sampled
    // requests carry the current laid-out target and present dispatches through the binding.
    std::optional<playback::detail::FrameLayoutRendererBinding> frameLayout;
    bool showFps{};
    SeekIdentityPolicy seekIdentity{SeekIdentityPolicy::owningSource};
};
// Shape of one frame sample request. The ordinary loop and the Player leave every member at its
// default, which is the request the installed layout binding and the contract's default selection
// produce. An embedding owner can ask the same consumer for the other retained mode or another
// framing selection; that is how the retained two-way rule and the request-selection rule are
// exercised without a second host or a second consumer.
struct FrameSampleShape final {
    // True: this request carries no present target even when a layout binding is installed, so it
    // is the legacy snapshot request.
    bool legacyRequest{};
    // Explicit present target for this request. It wins over the installed binding, which lets an
    // embedding owner without a layout binding issue a laid-out request.
    std::optional<playback::experimental::FrameTarget> target{};
    playback::experimental::FramingRequest framing{};
};
struct ExecutionHostPorts final {
    playback::detail::AudioWorker::DeviceFactory audioDevice;
    playback::detail::AudioWorker::DecodeClip decode;
    // Called on main while awaiting owner replies. It must keep polling events and may capture,
    // but must not recursively issue control or advance commands.
    std::function<core::Result<void>()> pumpMain;
    // One owning completed-run port. The host delivers exactly once, at natural completion or after
    // the Stop terminal acknowledgement and before executor cleanup; a cleanup failure cannot
    // retract it.
    playback::detail::RunFinishedCallback onRunFinished;
    // Optional deterministic interruption gate for this explicitly test-only application assembly.
    std::function<core::Result<void>(ExecutionClosePhase)> beforeClosePhase;
    // Optional owner-thread Close clock; defaults to steady_clock. Must not throw or rewind.
    std::function<std::chrono::steady_clock::time_point()> closeNow;
    // Optional injected monotonic clock for every ordinary wait and deadline decision. Must not
    // throw or rewind. A running Close keeps using `closeNow` above.
    std::function<std::chrono::steady_clock::time_point()> now;
    // The laid-out device owner reads its full physical target after the overlay. Embeddings
    // without this port use setFrameTarget to publish the target directly on the owner.
    std::function<core::Result<playback::experimental::FrameTarget>()> readFrameTarget{};
    // Synchronous app-internal settlement-event rail. The host calls this once per event of a
    // sealed prefix, in `[0,written)` order, before the terminal ACK and before the one completed
    // score. The event is passed by value; the dictionary reference is borrowed for this call only
    // and a receiver that needs the explanation afterwards copies the owning dictionary itself.
    // The callback must not throw, allocate or re-enter the host; a present score is still
    // delivered through the existing one-shot completed-run port. No observer is valid: the
    // controller still consumes the sealed prefix and reclaims the P slot without blocking
    // progress.
    std::function<void(playback::GameplayRunKey, playback::GameplaySettlementEvent,
                       const playback::GameplaySettlementDictionary&)>
        onSettlement;
#if !defined(NDEBUG)
    // Debug window fixture for a silent carrier. The worker still decodes and owns the clip.
    std::vector<std::byte> testAudioTrack{};
    std::function<void(std::uint64_t)> audioAcknowledgedForTest{};
#endif
};
struct HostSettlementTestAccess;

class ExecutionHost final {
  public:
    using ClockSource =
        std::function<core::Result<playback::ClockObservation>(const playback::HostContext&)>;
    [[nodiscard]] static auto create(presentation_renderer::IPresentationRenderer&,
                                     ExecutionHostOptions, ExecutionHostPorts)
        -> core::Result<std::unique_ptr<ExecutionHost>>;
    ~ExecutionHost();
    ExecutionHost(const ExecutionHost&) = delete;
    auto operator=(const ExecutionHost&) -> ExecutionHost& = delete;
    [[nodiscard]] auto load(playback::PlaybackSource, std::optional<playback::GameplayContent> = {},
                            bool startSilent = false) -> core::Result<void>;
    [[nodiscard]] auto capture(playback::GameplayInput, bool clockValid = true)
        -> core::Result<void>;
    [[nodiscard]] auto advance(const playback::ClockObservation&)
        -> core::Result<playback::GameplayAdvanceDecision>;
    [[nodiscard]] auto beginTail(const playback::ClockObservation&, playback::TailProfile)
        -> core::Result<playback::TailClockTransition>;
    [[nodiscard]] auto inputTicks(const playback::ClockObservation&)
        -> core::Result<playback::ClockTicks>;
    [[nodiscard]] auto tail() const noexcept
        -> const std::optional<playback::TailClockTransition>& {
        return tail_;
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] auto retry() -> core::Result<void>;
#endif
    [[nodiscard]] auto pause(const playback::ClockObservation&) -> core::Result<void>;
    [[nodiscard]] auto pause(const ClockSource&) -> core::Result<void>;
    // Returns the tick published before the fence. As with beginWindowPause, if
    // windowPauseJob() is set, pollWindowPause() must complete before presenting it.
    [[nodiscard]] auto pauseForInitialPresentation(const ClockSource& source)
        -> core::Result<std::int64_t>;
    // The window returns to the SDL loop while the Pause fence is outstanding. Only a
    // successful poll completes the same control operation and releases its deferred input.
    [[nodiscard]] auto beginWindowPause(const ClockSource&) -> core::Result<void>;
    [[nodiscard]] auto pollWindowPause() -> core::Result<bool>;
    [[nodiscard]] auto windowPauseJob() const noexcept -> std::optional<std::uint64_t> {
        return windowPausePending_ ? audioJob_ : std::nullopt;
    }
    [[nodiscard]] auto resume(const ClockSource&) -> core::Result<void>;
    // The one owning completed-run value delivered for the active run, retained for the Player
    // status surface. It is a snapshot copy; the callback still receives the owning value.
    [[nodiscard]] auto completedRun() const noexcept
        -> const std::optional<playback::detail::CompletedRun>& {
        return completedRun_;
    }
    // The outer owner confirms EOF or the bound presentation end, never Pause alone.
    [[nodiscard]] auto finishNatural() -> core::Result<void>;
    [[nodiscard]] auto naturalSettled() const noexcept -> bool {
        return natural_ && settlementRunIsActive(natural_->run);
    }
    [[nodiscard]] auto silentEndReached(std::int64_t presentationTick) const noexcept -> bool {
        return !audio_ && presentationEndMs_ &&
               static_cast<double>(presentationTick) / 1000.0 >= *presentationEndMs_;
    }
    // Serial Stop: query the kernel cursor, build HostStopReceipt from the scheduler StopCut
    // result, deliver the one CompletedRun through the rail, then let executor cleanup/Close
    // proceed. Repeated or post-fault calls stay refused.
    [[nodiscard]] auto stop(playback::GameplayTick cutoff) -> core::Result<void>;
    // Player Stop samples the current clock so the capture route can seal the final batch before
    // the kernel accepts the StopCut. The one-argument overload keeps legacy callers on the
    // pre-flush path.
    [[nodiscard]] auto stop(playback::GameplayTick cutoff, const ClockSource& source)
        -> core::Result<void>;
    [[nodiscard]] auto seek(const playback::GameplayReplay&, const playback::GameplayReplayCut&,
                            playback::GameplayTick, const ClockSource&,
                            std::span<const playback::GameplayCheckpoint> checkpoints = {})
        -> core::Result<void>;
    [[nodiscard]] auto sample(std::int64_t presentationTick, playback::RuntimeFrame, bool frozen,
                              FrameSampleShape shape = {})
        -> core::Result<playback::detail::FrameEnvelope>;
    [[nodiscard]] auto trySample(std::int64_t presentationTick, playback::RuntimeFrame, bool frozen,
                                 FrameSampleShape shape = {})
        -> core::Result<std::optional<playback::detail::FrameEnvelope>>;
    // Retry stale attempts at the initial tick while the Player allows it. Return false on an
    // empty layout or cancellation so the Player can retire the provisional run.
    [[nodiscard]] auto
    establishInitialPresentation(std::int64_t presentationTick, playback::RuntimeFrame,
                                 const std::function<core::Result<bool>()>& waitForRetry)
        -> core::Result<bool>;
    [[nodiscard]] auto revokeRetained() -> core::Result<void>;
    [[nodiscard]] auto deliveryStatus() const noexcept -> playback::detail::DeliveryStatus {
        return deliveryStatus_;
    }
    [[nodiscard]] auto storageMetrics() const -> playback::detail::StorageMetrics {
        return session_->storageMetrics();
    }
    [[nodiscard]] auto present(const playback::detail::FrameEnvelope&)
        -> core::Result<playback::detail::PresentReceipt>;
    [[nodiscard]] auto observationInfo() -> core::Result<playback::detail::ObservationInfo>;
    [[nodiscard]] auto queryGameplay() -> core::Result<playback::GameplayResult>;
    [[nodiscard]] auto archive() -> core::Result<playback::GameplayReplay>;
    [[nodiscard]] auto evaluateReplay(const playback::GameplayReplay&)
        -> core::Result<playback::GameplayReplayEvaluation>;
    [[nodiscard]] auto lag(const playback::ClockObservation&)
        -> core::Result<playback::GameplayExecutionLag>;
    [[nodiscard]] auto snapshotGameplay() -> core::Result<playback::GameplaySnapshot>;
    [[nodiscard]] auto replayCut(const playback::GameplayReplay&, playback::GameplayTick)
        -> core::Result<playback::GameplayReplayCut>;
    [[nodiscard]] auto close() -> core::Result<void>;
    [[nodiscard]] auto closePhase() const noexcept -> ExecutionClosePhase {
        return closePhase_;
    }
    [[nodiscard]] auto closeBudgetExceeded() const noexcept -> bool {
        return closeBudgetExceeded_;
    }
    [[nodiscard]] auto closeOwnersExited() const noexcept -> bool {
        return session_->exited() && (!audio_ || audio_->exited());
    }
    [[nodiscard]] auto closeFirstError() const noexcept -> const std::optional<core::Error>& {
        return closeFirstError_;
    }
    [[nodiscard]] auto resize(playback::FrameViewport) -> core::Result<void>;
    // Applies the complete current target an embedding owner supplies to present. A target change
    // between sampling and present ends the consumed attempt as a non-fault stale drop.
    [[nodiscard]] auto setFrameTarget(playback::experimental::FrameTarget) -> core::Result<void>;
    // The window owner calls this when the drawable is unavailable. Resume requires a new
    // retained redraw that has actually presented after the interruption.
    void requireFrozenRedraw() noexcept;
    [[nodiscard]] auto
    frozenRedrawPending(const playback::experimental::FrameTarget&) const noexcept -> bool;
    [[nodiscard]] auto frameTarget() const noexcept -> const playback::experimental::FrameTarget& {
        return frameTarget_;
    }
    [[nodiscard]] auto audioPublication() const -> core::Result<playback::detail::AudioPublication>;
    void waitFor(std::chrono::milliseconds duration);
    [[nodiscard]] auto hasAudio() const noexcept -> bool {
        return bool(audio_);
    }
    [[nodiscard]] auto context() const noexcept -> const playback::HostContext&;
    [[nodiscard]] auto state() const noexcept -> playback::detail::HostState;
    // App-internal D-16 predicate input: a host fault was recorded and no recovery path cleared it.
    [[nodiscard]] auto failedUnrecovered() const noexcept -> bool {
        return failedUnrecovered_;
    }
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // App-internal seam: post a real ordinary session job and leave it pending, so tests can
    // exercise the existing awaitSession drain path without faking control_pending.
    [[nodiscard]] auto testPostPendingObservation() -> core::Result<void>;
    [[nodiscard]] auto testHasPendingSessionJob() const noexcept -> bool {
        return sessionJob_.has_value();
    }
    // Same app-internal probe for the audio owner; used to prove the control_pending drain
    // reclaimed the in-flight audio job instead of a session job.
    [[nodiscard]] auto testHasPendingAudioJob() const noexcept -> bool {
        return audioJob_.has_value();
    }
    void testFailNextDrainReplyAfterAck() {
        testFailDrainReplyAfterAck_ = true;
    }
#endif
    [[nodiscard]] auto pausedCut() const noexcept -> std::optional<std::int64_t> {
        return cut_;
    }
    [[nodiscard]] auto busy() const noexcept -> bool {
        return busy_;
    }
    [[nodiscard]] auto pumpCount() const noexcept -> std::uint64_t {
        return pumpCount_;
    }
    [[nodiscard]] auto retainedCapture() const noexcept
        -> const std::vector<playback::GameplayCaptureDelivery>& {
        return retained_;
    }
    [[nodiscard]] auto closeEvidence() const noexcept
        -> const std::optional<playback::detail::CaptureCloseEvidence>& {
        return closeEvidence_;
    }
    [[nodiscard]] auto closeDeliveryError() const noexcept -> const std::optional<core::Error>& {
        return closeDeliveryError_;
    }
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    [[nodiscard]] auto rpaObservation() const noexcept
        -> const cuexis::internal::execution_diagnostics::rpa::Close& {
        return rpaClose_;
    }
    [[nodiscard]] auto rpaSeekObservation() const noexcept
        -> const cuexis::internal::execution_diagnostics::rpa::SeekLedger& {
        return rpaSeek_;
    }
#endif

  private:
    // Test-only owner-slot probe; app-internal, never installed or exported.
    friend struct HostSettlementTestAccess;
    ExecutionHost(presentation_renderer::IPresentationRenderer&, ExecutionHostOptions,
                  ExecutionHostPorts, std::unique_ptr<playback::detail::SessionWorker>);
    // Materialize the command variant in a short-lived dispatch frame. Large proof-bearing
    // alternatives must not reserve a variant temporary at every call site in Debug builds.
    template <class Command>
    [[nodiscard]] auto session(Command&& command, bool control = true)
        -> playback::detail::SessionReply {
        return sessionCommand(playback::detail::SessionCommand{std::forward<Command>(command)},
                              control);
    }
    [[nodiscard]] auto sessionCommand(playback::detail::SessionCommand, bool control)
        -> playback::detail::SessionReply;
    [[nodiscard]] auto awaitSession() -> playback::detail::SessionReply;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] auto settlementCommand(playback::detail::GameplaySettlementCommand&)
        -> std::shared_ptr<playback::detail::SessionSettlementReply>;
    [[nodiscard]] auto awaitSettlement()
        -> std::shared_ptr<playback::detail::SessionSettlementReply>;
    [[nodiscard]] auto takeSettlementBuffer() -> playback::GameplaySettlementBuffer;
    bool tryReturnSettlementBuffer(std::shared_ptr<playback::GameplaySettlementBuffer>) noexcept;
    void restoreSettlementBuffer(playback::GameplaySettlementBuffer&&) noexcept;
    void returnSettlementBuffer(std::shared_ptr<playback::GameplaySettlementBuffer>);
    void recoverSettlementJob() noexcept;
    void drainSettlementRecovery() noexcept;
    // App-internal settlement rail. One reply is consumed exactly once: the sealed prefix is
    // delivered event by event in `[0,written)` order, then the first completed score is retained
    // until outer completion. The identity check keeps a reply for another run from
    // leaking into the active one; such a reply is only reclaimed with its buffer, never delivered.
    void deliverSettlementEvents(playback::GameplayRunKey, const playback::GameplayAdvanceOutcome&,
                                 const playback::GameplaySettlementBuffer&) noexcept;
    // Consumes a first-read settlement reply before its terminal ACK is issued.
    void consumeSettlementReply(const playback::detail::SessionSettlementReply&) noexcept;
    // Consumes the settlement carried by a Pause/Resume/Stop alternative of an ordinary session
    // reply before its terminal ACK is issued. Pause may seal the first score but cannot publish
    // it.
    void consumeSessionReply(const playback::detail::SessionReply&) noexcept;
    [[nodiscard]] auto settlementRunIsActive(playback::GameplayRunKey) const noexcept -> bool;
    [[nodiscard]] auto settlementStepMatchesControl(const playback::StepRequest&,
                                                    playback::ControlKind) const noexcept -> bool;
    // The complete identity gate of one top-level settlement reply: the active run, the active
    // clock segment and the exact advance this host admitted (the posted request, or the request a
    // capture delivery may settle). A reply that fails it is reclaimed with its buffer and its
    // prefix/score never reach the active run. Top-level replies are produced only by the
    // advance/capture envelope, so their origin must bind that advance request; a StepKey or
    // monostate origin cannot identify an advance and is refused here.
    [[nodiscard]] auto
    settlementReplyIsDeliverable(const playback::detail::SessionSettlementReply&) const noexcept
        -> bool;
    // The same gate for a Pause/Resume/Stop alternative: the step receipt already proves the
    // control transaction; the sealed run and (for Stop) the posted cutoff must also be the
    // active ones before its prefix is delivered.
    [[nodiscard]] auto
    stopSettlementIsDeliverable(const playback::detail::SessionStopResult&) const noexcept -> bool;
    auto resultRail() -> playback::detail::CompletedRunRail&;
    void deliverNatural();
    void stopRunOutput();
    void retainSettlementRun(const playback::GameplayAdvanceOutcome&) noexcept;
#endif
    template <class Command>
    [[nodiscard]] auto closeSession(Command&& command) -> playback::detail::SessionReply {
        return sessionJob_ ? awaitSession() : session(std::forward<Command>(command));
    }
    [[nodiscard]] auto pauseImpl(const ClockSource& source, bool deferAudio,
                                 std::optional<std::int64_t>* initialTick = nullptr)
        -> core::Result<void>;
    void finishPause();
    void postAudio(playback::detail::AudioWorkerCommand);
    void acknowledgeAudio();
    [[nodiscard]] auto pollAudio() -> std::optional<playback::detail::AudioWorkerReply>;
    [[nodiscard]] auto awaitAudio() -> playback::detail::AudioWorkerReply;
    // Player-chosen deadline for one ordinary session/audio wait. A device-wait-unbounded owner
    // gets the maximum time point, which the wait loops treat as "no expiry".
    [[nodiscard]] auto replyDeadline() const -> std::chrono::steady_clock::time_point;
    [[nodiscard]] auto closeNow() const -> std::chrono::steady_clock::time_point;
    void closeBoundary(ExecutionClosePhase);
    [[nodiscard]] auto audio(playback::detail::AudioWorkerCommand)
        -> playback::detail::AudioWorkerReply;
    void pump(std::chrono::steady_clock::time_point deadline =
                  std::chrono::steady_clock::time_point::max());
    void checkOwner() const;
    void begin(playback::ControlKind, playback::StepTarget, std::array<bool, 4>);
    void prepareControl(playback::ControlKind, playback::StepTarget, std::array<bool, 4>,
                        std::uint64_t softwareGeneration);
    void postControl();
    void confirmControl(std::uint64_t decision);
    void observed(const playback::StepReceipt&);
    auto audioStep(playback::detail::AudioWorkerCommandKind, playback::StepPhase)
        -> playback::StepReceipt;
    void softwarePrepared();
    void finish();
    void registerRenderer();
    void retireRenderer();
    void invalidateRetained();
    void flush(const playback::ClockObservation&, bool normalPrefix);
    // Consumes a capture-triggered advance reply before the capture delivery is acknowledged.
    // A completed decision for the still waiting advance is retained for the next advance call.
    void consumeCaptureReply(playback::detail::SessionReply&&);
    auto captureSettlementDecisionError(const playback::detail::SessionSettlementReply& settled,
                                        bool hasWaitingAdvance) const -> std::optional<core::Error>;
    void cleanup();
    void finishTail(const playback::TailClockTransition&, playback::TailProfile);
    [[nodiscard]] auto proof() -> playback::ControlReceipt;
    [[nodiscard]] auto step(playback::Participant, playback::StepPhase) const
        -> playback::StepRequest;
    void failed() noexcept;
    // Bounded wall-clock no-progress budget shared by advance/sample control_pending catches.
    [[nodiscard]] auto
    controlPendingBudget(std::uint32_t& run,
                         std::optional<std::chrono::steady_clock::time_point>& since)
        -> std::optional<core::Error>;
#if defined(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    void rpaMark(cuexis::internal::execution_diagnostics::rpa::CloseStage) noexcept;
    void rpaCause(cuexis::internal::execution_diagnostics::rpa::Reason,
                  const core::Error&) noexcept;
    void rpaCaptureFence(
        cuexis::internal::execution_diagnostics::rpa::CloseObservationPart) noexcept;
    void rpaSyncIdentity() noexcept;
    void rpaSeekFetch() noexcept;
    cuexis::internal::execution_diagnostics::rpa::Close rpaClose_{};
    std::optional<std::uint64_t> rpaObservationJob_, rpaSeekJob_;
    cuexis::internal::execution_diagnostics::rpa::CloseObservationPart rpaObservationPart_{};
    cuexis::internal::execution_diagnostics::rpa::SeekLedger rpaSeek_{};
    cuexis::internal::execution_diagnostics::rpa::CloseStage rpaStage_{
        cuexis::internal::execution_diagnostics::rpa::CloseStage::none};
#endif
    core::ThreadChecker owner_;
    presentation_renderer::IPresentationRenderer& renderer_;
    ExecutionHostOptions options_;
    ExecutionHostPorts ports_;
    PlayerFpsMeter fps_;
    std::unique_ptr<playback::detail::SessionWorker> session_;
    std::unique_ptr<playback::detail::AudioWorker> audio_;
    std::optional<playback::detail::RendererOwner<presentation_renderer::IPresentationRenderer>>
        rendererOwner_;
    std::optional<playback::detail::HostCoordinator> host_;
    std::optional<playback::detail::CaptureRouteOwner> capture_;
    std::optional<playback::RealtimeClock> clock_;
    std::optional<playback::PresentationCandidateInput> candidate_;
    playback::HostContext context_;
    playback::ControlRequest control_;
    std::optional<std::uint64_t> sessionJob_, audioJob_;
    bool windowPausePending_{};
    std::uint32_t advanceControlPendingRun_{}, sampleControlPendingRun_{};
    std::optional<std::chrono::steady_clock::time_point> advanceControlPendingSince_,
        sampleControlPendingSince_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    bool retrying_{};
    bool settlementJobPending_{};
    std::optional<std::uint64_t> consumedSessionSettlementJob_;
    bool testFailDrainReplyAfterAck_{};
#endif
    std::chrono::steady_clock::time_point sessionDeadline_{}, audioDeadline_{}, closeDeadline_{};
    std::optional<std::chrono::steady_clock::time_point> closeOldSessionDeadline_,
        closeOldAudioDeadline_;
    ExecutionClosePhase closePhase_{ExecutionClosePhase::idle};
    std::optional<playback::detail::RegistrationReceipt> closeConsumerReceipt_;
    std::optional<playback::StepTarget> closeTarget_;
    std::optional<playback::ControlReceipt> closeCompleted_;
    std::optional<core::Error> closeFirstError_;
    std::uint64_t closeInspectionGeneration_{}, closeDecision_{};
    bool closeBudgetExceeded_{};
    std::optional<playback::StepReceipt> earlyCut_;
    std::vector<playback::GameplayCaptureDelivery> retained_;
    std::optional<playback::detail::CaptureCloseEvidence> closeEvidence_;
    std::optional<core::Error> closeDeliveryError_;
    struct NaturalSettlement {
        playback::GameplayRunKey run;
        std::optional<playback::GameplayNormalizedScoreResult> score;
    };
    std::optional<NaturalSettlement> natural_;
    // Retry reuses the same prepared scene. A reload installs a new host and endpoint.
    std::optional<double> presentationEndMs_;
    std::optional<playback::detail::CompletedRunRail> runRail_;
    std::optional<playback::detail::CompletedRun> completedRun_;
    std::optional<playback::GameplayReplay> retainedArchive_;
    std::optional<playback::ClockObservation> lastObservation_;
    std::optional<playback::TailClockTransition> tail_;
    std::optional<playback::TailProfile> pendingTailProfile_;
    playback::detail::RetainedPresentation retainedPresentation_;
    std::optional<std::uint64_t> frozenRedrawFromRequest_;
    playback::detail::RendererConsumerGate rendererGate_;
    std::optional<playback::detail::ConsumerRegistration> consumer_;
    playback::detail::DeliveryStatus deliveryStatus_{playback::detail::DeliveryStatus::pending};
    std::uint64_t registrationOperation_{1};
    std::shared_ptr<const playback::detail::FrameEnvelope> pendingFrame_;
    playback::experimental::FrameTarget frameTarget_{};
    std::vector<playback::experimental::FrameFraming> preparedFramings_;
    std::vector<std::pair<playback::GameplayInput, bool>> clockTransitionInputs_;
    bool tailPreparing_{}, tailFrozen_{};
    std::optional<std::int64_t> lastObservedTick_;
    std::optional<std::uint64_t> waitingAdvance_;
    // The exact request whose reply may settle `waitingAdvance_`, and the terminal consumed from a
    // capture-triggered reply that the next advance call hands to the caller.
    std::optional<playback::GameplayAdvanceRequest> waitingRequest_;
    std::optional<playback::GameplayAdvanceDecision> capturedSealedAdvance_;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // The controller's P slot. It moves into exactly one settlement envelope at a time and comes
    // back from the reply only after the worker seals or rejects that attempt.
    std::optional<playback::GameplaySettlementBuffer> settlementBuffer_;
    // The one advance request this host admitted for the currently posted settlement envelope. An
    // immediate advance must echo the posted request; a capture delivery may only echo the advance
    // already waiting. The value is retained across a timed-out job so its later recovery drain
    // applies the same identity gate.
    std::optional<playback::GameplayAdvanceRequest> expectedSettlementRequest_;
    // The Stop cutoff this host posted. The reply must name the same cutoff and the active run
    // before its sealed prefix is delivered; a foreign or stale Stop reply only reclaims its slot.
    std::optional<playback::GameplayTick> expectedStopCutoff_;
    // Settlement jobs whose worker reply was still non-terminal at timeout. Their owning buffer
    // remains in the worker until a later drain can take it; never acknowledged or dropped here.
    std::optional<std::uint64_t> settlementRecoveryId_;
    std::optional<std::uint64_t> settlementAckRetryId_;
    std::optional<playback::GameplaySettlementBuffer> recoveredSettlementBuffer_;
    std::optional<core::Error> recoveredSettlementError_;
    std::uint32_t settlementRecoveryAttempts_{};
    bool settlementRecoveryExhausted_{};
#endif
    std::uint64_t command_{}, operation_{1}, advanceId_{1}, frameId_{1}, projectionScope_{1},
        reconciliationOrdinal_{}, pauseEpoch_{}, softwareGeneration_{}, audioGeneration_{},
        pumpCount_{};
    std::optional<audio::AudioClipHandle> clip_;
    std::optional<std::int64_t> cut_;
    bool busy_{}, closed_{}, suspended_{}, routePaused_{}, gpuTouched_{}, pendingControlAccept_{},
        resultDelivered_{}, failedUnrecovered_{};
    playback::detail::ResumeEpochPolicy resumePolicy_{
        playback::detail::ResumeEpochPolicy::legacyNewRun};
};

// Declare after all objects captured by the host callbacks. It drains on the original owner
// during ordinary and exceptional scope exit before releasing that callback closure.
class ExecutionHostLifetime final {
  public:
    explicit ExecutionHostLifetime(std::unique_ptr<ExecutionHost>& host) : host_(host) {}
    ~ExecutionHostLifetime();
    ExecutionHostLifetime(const ExecutionHostLifetime&) = delete;
    auto operator=(const ExecutionHostLifetime&) -> ExecutionHostLifetime& = delete;

  private:
    std::unique_ptr<ExecutionHost>& host_;
};
} // namespace cuexis::player
