#pragma once

//  PlaybackSession - the single playback facade for host integration
//  Wraps the internal RuntimeSession lifecycle, hiding World, EnTT and backend specifics
//  The host owns the main loop, the window and the render backend; PlaybackSession only
//  consumes RuntimeFrame and emits FrameSnapshot
//  Judgement and replay interfaces arrive in phase 11 via cuexis_judgement; PlaybackSession
//  reserves the extension points for them
//  This public header exposes no entt, SDL, OpenGL, JSON DOM or internal Runtime types
//  PlaybackSession and non-empty PreparedPlayback state are bound to their creating owner thread.
//  Call public methods and destroy these owner-bound objects on that thread.
//  Moving a non-empty PreparedPlayback across threads, or destroying either object off-thread,
//  invokes std::terminate in every build configuration. PlaybackSession is non-movable.

#include <cuexis/core/abi_warnings.hpp>
#include <cuexis/core/diagnostic.hpp>
#include <cuexis/core/math.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/playback/playback_export.hpp>
#include <cuexis/playback/playback_source.hpp>
#include <cuexis/playback/playback_types.hpp>
#include <cuexis/playback/presentation.hpp>
#include <cuexis/playback/presentation_candidate.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/execution_control.hpp>
#include <cuexis/playback/execution_coordination.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace cuexis::playback {
namespace detail {
struct PresentationAccess;
struct GameplayPublicationAccess;
struct FrameLayoutAccess;
// Build-only v3 settlement seam. It is declared here so the owning settlement buffer can be
// constructed and projected without exporting the private state; the unit itself is not installed.
struct GameplaySettlementAccess;
// Build-only execution-host coordination entry. It is declared, never installed, and forwards
// to the same-version candidate members without changing any class layout.
struct ExecutionHostAccess;
} // namespace detail

CUEXIS_ABI_WARNING_PUSH

struct FrameViewport final {
    std::uint32_t width{};
    std::uint32_t height{};
};

enum class ReloadPolicy {
    KeepChartTime,
    RestartAtZero,
};

enum class PlaybackMode {
    ChartClock,
    HostClock,
    CuexisAudio,
};

inline constexpr std::string_view capabilityChartV3 = "cuexis.chart.v3";
inline constexpr std::string_view capabilityChartV4 = "cuexis.chart.v4";
inline constexpr std::string_view capabilitySourceCxcV1 = "cuexis.source.cxc.v1";
inline constexpr std::string_view capabilitySourceCxtV1 = "cuexis.source.cxt.v1";
inline constexpr std::string_view capabilityBehaviorEventV1 = "cuexis.behavior.event.v1";
inline constexpr std::string_view capabilityBehaviorEventV2 = "cuexis.behavior.event.v2";
inline constexpr std::string_view capabilityRenderVisibilityV1 = "cuexis.render.visibility.v1";
inline constexpr std::string_view capabilityMaterialSnapshotV1 = "cuexis.material.snapshot.v1";
inline constexpr std::string_view capabilityAnimationClipV1 = "cuexis.animation.clip.v1";
inline constexpr std::string_view capabilityAnimationLayersV1 = "cuexis.animation.layers.v1";
inline constexpr std::string_view capabilityShaderAssetV1 = "cuexis.shader.asset.v1";
inline constexpr std::string_view capabilityMaterialParameterizedV1 =
    "cuexis.material.parameterized.v1";

struct ChartParameterNumber final {
    double value{};
};

struct ChartParameterRational final {
    std::int64_t numerator{};
    std::int64_t denominator{1};
};

struct ChartParameterWeight final {
    double value{};
};

using ChartParameterValue =
    std::variant<ChartParameterNumber, ChartParameterRational, ChartParameterWeight>;

struct ChartParameter final {
    std::string id;
    ChartParameterValue value;
};

struct ChartParameterSet final {
    std::vector<ChartParameter> values;
};

struct PlaybackPrepareOptions final {
    ChartParameterSet parameters;
};

struct PlaybackCapabilitySet final {
    std::uint32_t version{1};
    std::vector<std::string> ids;
};

struct PlaybackContentInfo final {
    std::string chartId;
    std::uint32_t chartFormatVersion{1};
    double timingOffsetMs{};
    PlaybackMode mode{PlaybackMode::ChartClock};
    std::optional<std::string> mainMusicAssetId;
};

struct MainMusicSourceView final {
    std::string_view assetId;
    double timingOffsetMs{};
    std::uint64_t contentRevision{};
    std::span<const std::byte> bytes;
};

struct FrameSnapshot final {
    struct ObjectSnapshot final {
        std::string id;
        float worldMatrix[16]{}; // column-major Mat4 flattened
        bool hasTransform{};
        bool visible{true};
        std::string materialAssetId;
        std::optional<PresentationResourceRef> mesh;
        std::optional<PresentationResourceRef> material;
        double materialOpacity{1.0};
        float materialTint[3]{1.0F, 1.0F, 1.0F};
    };

    struct CameraSnapshot final {
        bool active{};
        float viewMatrix[16]{};       // world-to-view transform of camera entity
        float projectionMatrix[16]{}; // perspective projection from fovY/near/far/aspect
        double fovY{60.0};
        double nearPlane{0.1};
        double farPlane{1000.0};
        double pitch{0.0};
        double yaw{0.0};
        double roll{0.0};
    };

    std::vector<ObjectSnapshot> objects;
    CameraSnapshot camera;
    float clearRed{0.055F};
    float clearGreen{0.063F};
    float clearBlue{0.071F};
    float clearAlpha{1.0F};
    std::uint32_t viewportWidth{};
    std::uint32_t viewportHeight{};
};

struct ChartInfo final {
    std::size_t objectCount{};
    std::size_t behaviorCount{};
    std::size_t renderableCount{};
    std::size_t resourceCount{};
};

enum class SessionState {
    Empty,
    Ready,
    Running,
    Failed,
};

enum class HostPropertyId : std::uint8_t {
    TransformPositionX,
    TransformPositionY,
    TransformPositionZ,
    TransformRotation,
    TransformScale,
    CameraFovY,
    RenderVisible,
    RenderMaterial,
    MaterialOpacity,
    MaterialTint,
};

enum class HostOverrideLifetimeKind : std::uint8_t {
    UntilReleased,
    RemainingFrames,
    UntilChartTimeMs,
};

struct HostOverrideToken final {
    std::uint64_t value{};

    auto operator<=>(const HostOverrideToken&) const = default;
};

struct HostOverrideLifetime final {
    HostOverrideLifetimeKind kind{HostOverrideLifetimeKind::UntilReleased};
    std::uint32_t remainingFrames{};
    double untilChartTimeMs{};
};

using HostOverrideValue = std::variant<double, core::Vec3, core::Quat, bool, std::string>;

struct HostOverrideWrite final {
    std::string objectId;
    HostPropertyId property{};
    HostOverrideValue value;
};

[[nodiscard]] constexpr auto hostPropertyBit(HostPropertyId property) noexcept -> std::uint16_t {
    return static_cast<std::uint16_t>(1U << static_cast<std::uint8_t>(property));
}

enum class PresentationSource : std::uint8_t { Prepared, RuntimeUpdate, Restore, Mutation };

// Owning metadata of the committed presentation, independent of delivery/control context.
struct PresentationSourceInfo final {
    std::uint64_t sessionScope{}, resultVersion{}, contentRevision{}, layoutRevision{},
        worldRevision{}, updateOrdinal{};
    PresentationSource source{PresentationSource::Prepared};
    std::optional<RuntimeFrame> frame;
    std::optional<std::int64_t> presentationTick, workTick;
    std::optional<std::uint64_t> factCursor, controlCursor, activationRevision;
    bool hasFold{};
};

class PlaybackSession;

namespace detail {
struct CandidateMetadataAccess;
struct HostCoordinationAccess;
} // namespace detail
class CUEXIS_PLAYBACK_API PreparedPlayback final {
  public:
    PreparedPlayback() noexcept;
    ~PreparedPlayback();

    PreparedPlayback(const PreparedPlayback&) = delete;
    auto operator=(const PreparedPlayback&) -> PreparedPlayback& = delete;
    PreparedPlayback(PreparedPlayback&& other) noexcept;
    auto operator=(PreparedPlayback&& other) noexcept -> PreparedPlayback&;

    [[nodiscard]] auto
    materializePresentation(const PresentationCapabilities&, const PresentationRequest&,
                            std::uint64_t rendererInstance, std::uint64_t rendererGeneration,
                            std::uint64_t controlSequence)
        -> core::Result<PresentationCandidateInput>;
    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] const PlaybackContentInfo* contentInfo() const noexcept;
    [[nodiscard]] std::optional<MainMusicSourceView> mainMusicSource() const noexcept;
    [[nodiscard]] auto semanticIdentity() const noexcept -> std::optional<PreparedSemanticIdentity>;
    [[nodiscard]] auto presentationCandidateToken() const
        -> core::Result<PresentationCandidateToken>;
    [[nodiscard]] auto presentationManifest() const noexcept -> const PresentationResourceManifest*;
    [[nodiscard]] auto validatePresentation(const PresentationCapabilities& capabilities,
                                            const PresentationRequest& request) const
        -> PresentationValidationResult;
    [[nodiscard]] auto acquirePresentationResource(const PresentationResourceRef& reference) const
        -> core::Result<PortableResourcePtr>;

  private:
    friend class PlaybackSession;
    friend struct detail::CandidateMetadataAccess;
    friend struct detail::FrameLayoutAccess;
    friend struct detail::ExecutionHostAccess;
    struct State;
    explicit PreparedPlayback(std::unique_ptr<State> state) noexcept;

    std::unique_ptr<State> state_;
};

class CUEXIS_PLAYBACK_API PlaybackSession final {
  public:
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // Synchronous owner capabilities; the host owns threads, devices and step ledgers.

    [[nodiscard]] auto enterExecutionFence(const PresentationCandidateInput& input)
        -> core::Result<ExecutionFence>;
    [[nodiscard]] auto commitExecutionCandidate(PreparedPlayback&& prepared, ExecutionFence fence,
                                                const ControlReceipt& ready) -> core::Result<void>;
    [[nodiscard]] auto releaseExecutionFence(ExecutionFence fence, const ControlReceipt& confirmed)
        -> core::Result<void>;
    [[nodiscard]] auto validateExecutionControlBinding(const StepRequest& request) const
        -> core::Result<void>;
    [[nodiscard]] auto validateExecutionFrameContext(const HostContext& context) const
        -> core::Result<void>;
    [[nodiscard]] auto acceptExecutionControl(const ControlRequest& request)
        -> core::Result<std::uint64_t>;
    [[nodiscard]] auto enterExecutionFence(const ControlReceipt& proof)
        -> core::Result<ExecutionFence>;
    [[nodiscard]] auto executionFence() const -> core::Result<ExecutionFence>;
    [[nodiscard]] auto completeExecutionClose(ExecutionFence fence, const ControlReceipt& proof)
        -> core::Result<void>;
    [[nodiscard]] auto invalidateGameplayClock() -> core::Result<void>;
    [[nodiscard]] auto mapGameplayClock(const ClockObservation& clock, std::int64_t now)
        -> core::Result<ClockTicks>;
    [[nodiscard]] auto gameplayReplayCut(const GameplayReplay& replay, GameplayTick horizon) const
        -> core::Result<GameplayReplayCut>;
    [[nodiscard]] auto gameplayFeedback(const std::uint64_t scope) const
        -> core::Result<std::vector<FeedbackObservation>>;
    [[nodiscard]] auto sampleGameplayPresentation(GameplayPresentationTick tick,
                                                  const RuntimeFrame& frame) -> core::Result<void>;
    [[nodiscard]] auto executionOwnerState() const -> core::Result<ExecutionOwnerState>;
    [[nodiscard]] auto executionStepEffects() const -> core::Result<StepEffects>;
    [[nodiscard]] auto retireExecutionStep(const StepRequest& request, const ControlReceipt& proof)
        -> core::Result<void>;
    [[nodiscard]] auto pauseExecutionStep(const StepRequest& request, std::int64_t now)
        -> core::Result<void>;
    [[nodiscard]] auto resumeExecutionStep(const StepRequest& request,
                                           const GameplayReconciliation& reconciliation,
                                           GameplayExecutionContext context,
                                           const ClockObservation& clock, std::int64_t now,
                                           const StepReceipt* routeReceipt) -> core::Result<void>;
    [[nodiscard]] auto seekExecutionStep(const StepRequest& request, const ControlReceipt& proof,
                                         const GameplayReplay& archive, GameplayTick horizon,
                                         const GameplayReplayCut& cut,
                                         std::span<const GameplayCheckpoint> checkpoints,
                                         GameplayPresentationTick tick, const RuntimeFrame& frame,
                                         SchedulingProfile profile,
                                         ClockMappingConfiguration mapping,
                                         const std::string& domain) -> core::Result<void>;

    [[nodiscard]] auto prepareGameplayLoad(PlaybackSource&&, PlaybackMode, const GameplayContent&)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareGameplayReload(PlaybackSource&&, const GameplayContent&, ReloadPolicy)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto submitGameplay(std::span<const GameplayInput>) -> core::Result<void>;
    [[nodiscard]] auto advanceGameplay(GameplayTick, GameplayPresentationTick, const RuntimeFrame&)
        -> core::Result<void>;
    [[nodiscard]] auto gameplayState() const -> core::Result<GameplayState>;
    [[nodiscard]] auto queryGameplayCapability(std::string_view id, std::string_view revision,
                                               const GameplayConfiguration* pending = nullptr) const
        -> core::Result<GameplayCapabilityQuery>;
    [[nodiscard]] auto queryGameplay() const -> core::Result<GameplayResult>;
    [[nodiscard]] auto queryGameplayPresentation() const -> core::Result<GameplayPresentationMap>;
    [[nodiscard]] auto gameplayAdvanceReceipt() const -> core::Result<GameplayAdvanceReceipt>;
    [[nodiscard]] auto archiveGameplay() const -> core::Result<GameplayReplay>;
    [[nodiscard]] auto snapshotGameplay() const -> core::Result<GameplaySnapshot>;
    [[nodiscard]] auto evaluateGameplayReplay(const GameplayReplay&) const
        -> core::Result<GameplayReplayEvaluation>;
    [[nodiscard]] auto restoreGameplay(const GameplaySnapshot&, GameplayPresentationTick,
                                       const RuntimeFrame&) -> core::Result<void>;
    [[nodiscard]] auto seekGameplay(const GameplayReplay&, GameplayTick, GameplayPresentationTick,
                                    const RuntimeFrame&) -> core::Result<void>;
    [[nodiscard]] auto checkpointGameplay(const GameplayReplay&, GameplayTick) const
        -> core::Result<GameplayCheckpoint>;
    [[nodiscard]] auto seekGameplay(const GameplayReplay&, GameplayTick, const GameplayReplayCut&,
                                    std::span<const GameplayCheckpoint>, GameplayPresentationTick,
                                    const RuntimeFrame&) -> core::Result<void>;
    [[nodiscard]] auto controlGameplay(GameplayControl) -> core::Result<void>;
    [[nodiscard]] auto beginRealtimeGameplay(SchedulingProfile, ClockMappingConfiguration,
                                             GameplayExecutionContext, std::string monotonicDomain)
        -> core::Result<void>;
    [[nodiscard]] auto beginRealtimeTail(const ClockObservation&, std::uint64_t tailSegment,
                                         TailProfile, std::int64_t nowMonotonicUs)
        -> core::Result<TailClockTransition>;
    [[nodiscard]] auto deliverGameplayCapture(const GameplayCaptureDelivery&,
                                              const ClockObservation&, std::int64_t monotonicNowUs)
        -> core::Result<void>;
    [[nodiscard]] auto requestGameplayAdvance(GameplayAdvanceRequest, const ClockObservation&,
                                              std::int64_t nowMonotonicUs)
        -> core::Result<GameplayAdvanceDecision>;
    [[nodiscard]] auto queryGameplayAdvance(std::uint64_t requestId) const
        -> core::Result<GameplayAdvanceDecision>;
    [[nodiscard]] auto retireGameplayAdvance(std::uint64_t requestId) -> core::Result<void>;
    [[nodiscard]] auto acceptGameplayControl(GameplayExecutionContext, std::uint64_t commandOrdinal)
        -> core::Result<void>;
    [[nodiscard]] auto pauseRealtimeGameplay(std::int64_t nowMonotonicUs = 0) -> core::Result<void>;
    [[nodiscard]] auto resumeRealtimeGameplay(const GameplayReconciliation&,
                                              GameplayExecutionContext, const ClockObservation&,
                                              std::int64_t nowMonotonicUs, bool finalRouteApplied,
                                              std::optional<std::int64_t> tailResumeAt = {})
        -> core::Result<void>;
    [[nodiscard]] auto gameplayExecutionLag(GameplayTick clockHorizon) const
        -> core::Result<GameplayExecutionLag>;
#endif
    PlaybackSession() noexcept;
    explicit PlaybackSession(PlaybackCapabilitySet capabilities) noexcept;
    ~PlaybackSession();

    PlaybackSession(const PlaybackSession&) = delete;
    auto operator=(const PlaybackSession&) -> PlaybackSession& = delete;
    PlaybackSession(PlaybackSession&&) = delete;
    auto operator=(PlaybackSession&&) -> PlaybackSession& = delete;

    [[nodiscard]] auto state() const -> core::Result<SessionState>;
    [[nodiscard]] auto capabilities() const -> core::Result<PlaybackCapabilitySet>;

    [[nodiscard]] auto presentationManifest() const -> core::Result<PresentationResourceManifest>;
    [[nodiscard]] auto acquirePresentationResource(const PresentationResourceRef& reference) const
        -> core::Result<PortableResourcePtr>;

    [[nodiscard]] auto prepareLoad(std::string_view jsonText, PlaybackMode mode)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareLoad(std::string_view jsonText, PlaybackMode mode,
                                   const PlaybackPrepareOptions& options)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareLoad(PlaybackSource&& source, PlaybackMode mode)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareLoad(PlaybackSource&& source, PlaybackMode mode,
                                   const PlaybackPrepareOptions& options)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareReload(std::string_view replacementJson,
                                     const RuntimeFrame& targetFrame, ReloadPolicy policy)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareReload(std::string_view replacementJson,
                                     const RuntimeFrame& targetFrame, ReloadPolicy policy,
                                     const PlaybackPrepareOptions& options)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareReload(PlaybackSource&& replacement, const RuntimeFrame& targetFrame,
                                     ReloadPolicy policy) -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto prepareReload(PlaybackSource&& replacement, const RuntimeFrame& targetFrame,
                                     ReloadPolicy policy, const PlaybackPrepareOptions& options)
        -> core::Result<PreparedPlayback>;
    [[nodiscard]] auto commit(PreparedPlayback&& prepared) -> core::Result<void>;

    [[nodiscard]] auto load(PlaybackSource&& source, PlaybackMode mode) -> core::Result<void>;
    [[nodiscard]] auto load(PlaybackSource&& source, PlaybackMode mode,
                            const PlaybackPrepareOptions& options) -> core::Result<void>;
    [[nodiscard]] auto loadChart(std::string_view jsonText) -> core::Result<void>;

    [[nodiscard]] auto update(const RuntimeFrame& frame) -> core::Result<void>;
    [[nodiscard]] auto presentationSource() const -> core::Result<PresentationSourceInfo>;
    [[nodiscard]] auto extractFrame(const FrameViewport& viewport) const
        -> core::Result<FrameSnapshot>;
    [[nodiscard]] auto extractFrame(const FrameViewport& viewport, FrameSnapshot& destination) const
        -> core::Result<void>;

    [[nodiscard]] auto reload(std::string_view replacementJson, const RuntimeFrame& targetFrame,
                              ReloadPolicy policy) -> core::Result<void>;
    [[nodiscard]] auto reload(std::string_view replacementJson, const RuntimeFrame& targetFrame,
                              ReloadPolicy policy, const PlaybackPrepareOptions& options)
        -> core::Result<void>;
    [[nodiscard]] auto reload(PlaybackSource&& replacement, const RuntimeFrame& targetFrame,
                              ReloadPolicy policy) -> core::Result<void>;
    [[nodiscard]] auto reload(PlaybackSource&& replacement, const RuntimeFrame& targetFrame,
                              ReloadPolicy policy, const PlaybackPrepareOptions& options)
        -> core::Result<void>;
    [[nodiscard]] auto unload() -> core::Result<void>;

    [[nodiscard]] auto chartInfo() const -> core::Result<ChartInfo>;
    [[nodiscard]] auto contentInfo() const -> core::Result<PlaybackContentInfo>;
    [[nodiscard]] auto semanticIdentity() const -> core::Result<PreparedSemanticIdentity>;
    [[nodiscard]] auto diagnostics() const -> core::Result<core::Diagnostics>;
    [[nodiscard]] auto lastOperationDiagnostics() const -> core::Result<core::Diagnostics>;

    [[nodiscard]] auto acquireHostOverride(std::string_view ownerId, std::int64_t priority,
                                           std::uint16_t propertyMask,
                                           const HostOverrideLifetime& lifetime,
                                           std::span<const HostOverrideWrite> writes)
        -> core::Result<HostOverrideToken>;
    [[nodiscard]] auto releaseHostOverride(HostOverrideToken token) -> core::Result<void>;

  private:
    friend class PreparedPlayback;
    friend struct detail::PresentationAccess;
    friend struct detail::CandidateMetadataAccess;
    friend struct detail::GameplayPublicationAccess;
    friend struct detail::HostCoordinationAccess;
    friend struct detail::FrameLayoutAccess;
    friend struct detail::ExecutionHostAccess;
    friend struct detail::GameplaySettlementAccess;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] auto validateExecutionControlProof(const StepRequest&,
                                                     const ControlReceipt&) const
        -> core::Result<void>;
    [[nodiscard]] auto executionAdvanceRetention(
        GameplayExecutionContext& identityContext, std::optional<std::uint64_t>& lastAcceptedId,
        std::optional<std::uint64_t>& reclaimedThrough) const -> core::Result<void>;
    [[nodiscard]] auto gameplayWriteGuard() const -> core::Result<void>;
    [[nodiscard]] auto attachGameplay(PreparedPlayback&, const GameplayContent&)
        -> core::Result<void>;
#endif

    [[nodiscard]] auto prepare(PlaybackSource&& source, PlaybackMode mode,
                               const RuntimeFrame* targetFrame, ReloadPolicy policy,
                               bool replacement, const PlaybackPrepareOptions& options)
        -> core::Result<PreparedPlayback>;

    struct State;
    std::unique_ptr<State> state_;
};

CUEXIS_ABI_WARNING_POP

} // namespace cuexis::playback
