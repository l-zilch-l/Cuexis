#pragma once

// Experimental Playback Gameplay facade. It is installed only by the explicit candidate SDK flavor
// and is not part of the stable SDK surface. Every free function forwards to the same-version
// candidate entry it names; no validation, copy of a DTO or alternate semantic path is added here.
#include <cuexis/core/abi_warnings.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/playback/execution_control.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#include <cuexis/playback/playback_export.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if !defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#error The experimental Playback Gameplay surface requires the candidate SDK flavor.
#endif

namespace cuexis::playback {

namespace detail {
struct GameplaySettlementAccess;
struct GameplaySettlementBufferState;
} // namespace detail

CUEXIS_ABI_WARNING_PUSH

// The owning Playback values of one v3 advance call. Every field mirrors the runtime judgement
// value it names, by value and field for field: the types are copied explicitly and never
// reinterpreted, so no judgement type is reachable from this header.
struct GameplayRunKey final {
    std::uint64_t sessionScope{0}, runEpoch{0};
    friend auto operator==(GameplayRunKey, GameplayRunKey) noexcept -> bool = default;
};

// The state one completed advance call reports.
enum class GameplayAdvanceStatus : std::uint8_t { Ongoing = 0, Completed = 1, Faulted = 2 };

// Where a fault was observed: in the kernel transaction, in the independent Fold, or in the
// surrounding control step.
enum class GameplayAdvanceFaultStage : std::uint8_t { None = 0, Kernel = 1, Fold = 2, Control = 3 };

// What kind of fault it was: a resource failure, a checked-arithmetic failure or an invariant
// violation. The detailed diagnostic is observed after the call returns.
enum class GameplayAdvanceFaultReason : std::uint8_t {
    None = 0,
    Resource = 1,
    Arithmetic = 2,
    Invariant = 3
};

// The fault pair projected from the run. Both values are enumerations, so an outcome without a
// fault spells it as `None/None` instead of an absent optional.
struct GameplayFaultCode final {
    GameplayAdvanceFaultStage stage{GameplayAdvanceFaultStage::None};
    GameplayAdvanceFaultReason reason{GameplayAdvanceFaultReason::None};
};

// The direction of one observed error. Absent when the phase has no evidence.
enum class GameplayTimingDirection : std::uint8_t { Early = 0, Exact = 1, Late = 2 };

// The original integer counters and denominators of one completed run. The four ratios can be
// reconstructed exactly; this is not a floating-point score.
struct GameplayNormalizedScoreResult final {
    std::uint64_t j{0}, jMax{0}, c{0}, cMax{0};
    std::uint32_t mj{0}, mc{0}, score{0}, combo{0}, maxCombo{0};
};

// One sealed settlement fact, by value. `tick` is the settlement instant and `error` is the
// observation tick minus the phase target. The host looks `phaseIndex`/`gradeIndex` up in the
// dictionary; the event deliberately carries no dictionary strings.
struct GameplaySettlementEvent final {
    GameplayTick tick{};
    std::uint32_t phaseIndex{0};
    // UINT32_MAX: the phase has no selected grade table.
    std::uint32_t gradeIndex{std::numeric_limits<std::uint32_t>::max()};
    GameplayOutcome outcome{GameplayOutcome::Hit};
    std::optional<std::int64_t> error;
    std::optional<GameplayTimingDirection> direction;
};

// One dictionary entry: the phase instance and its declaration kind.
struct GameplaySettlementPhase final {
    GameplayRequirementRef requirement;
    GameplayPhase phase{GameplayPhase::Tap};
};

// The owning explanation of a settlement buffer. The host copies it before the run starts, so the
// values stay usable after the session is unloaded. `phases` is indexed by the event `phaseIndex`
// and `grades` by the event `gradeIndex`.
struct GameplaySettlementDictionary final {
    std::vector<GameplaySettlementPhase> phases;
    std::vector<std::string> grades;
};

// The result of one advance call. `written` counts the slots actually filled this call; the slots
// outside `written` keep their previous value. `score` is present only on the first normal
// completion of a v3 run.
struct GameplayAdvanceOutcome final {
    GameplayRunKey run{};
    std::size_t written{0};
    std::optional<GameplayTick> processedThrough;
    GameplayAdvanceStatus status{GameplayAdvanceStatus::Ongoing};
    GameplayFaultCode fault{};
    std::optional<GameplayNormalizedScoreResult> score;
};

// The same-run Stop boundary a host may use after it has read the real ingress upper bound.
// `acceptedThrough` is the inclusive sequence the owner reports, never a delivery count or a
// host-side reconstruction; `cutoff` is the logical tick the owner closes at.
struct GameplayStopCut final {
    GameplayRunKey run{};
    std::optional<std::uint64_t> acceptedThrough;
    GameplayTick cutoff{};
};

// The owning answer to the Stop pre-check. The caller passes `run` and `acceptedThrough` back to
// `advanceGameplayStopCut`; the value cannot be derived from capture counts or produced facts.
struct GameplayStopCutQuery final {
    GameplayRunKey run{};
    std::optional<std::uint64_t> acceptedThrough;
};

// One owning settlement buffer of one bound v3 run. The dictionary and the kernel slots are
// allocated before the run starts; `at`/`dictionary` read them after the seal without allocating.
// The class exports only its destructor, its moves and its two readers: the private construction
// and the implementation type stay inside the library.
class GameplaySettlementBuffer final {
  public:
    CUEXIS_PLAYBACK_API GameplaySettlementBuffer(GameplaySettlementBuffer&&) noexcept;
    CUEXIS_PLAYBACK_API auto operator=(GameplaySettlementBuffer&&) noexcept
        -> GameplaySettlementBuffer&;
    CUEXIS_PLAYBACK_API ~GameplaySettlementBuffer() noexcept;

    GameplaySettlementBuffer(const GameplaySettlementBuffer&) = delete;
    auto operator=(const GameplaySettlementBuffer&) -> GameplaySettlementBuffer& = delete;

    // The event of one slot inside the last successful call's `[0, written)` prefix; `nullopt`
    // for any other index and for a moved-from buffer.
    [[nodiscard]] CUEXIS_PLAYBACK_API auto at(std::size_t index) const noexcept
        -> std::optional<GameplaySettlementEvent>;
    // The owning dictionary of this buffer; a moved-from buffer returns an empty one.
    [[nodiscard]] CUEXIS_PLAYBACK_API auto dictionary() const noexcept
        -> const GameplaySettlementDictionary&;

  private:
    friend struct detail::GameplaySettlementAccess;

    explicit GameplaySettlementBuffer(
        std::unique_ptr<detail::GameplaySettlementBufferState> state) noexcept;

    std::unique_ptr<detail::GameplaySettlementBufferState> state_;
};

CUEXIS_ABI_WARNING_POP

} // namespace cuexis::playback

namespace cuexis::playback::experimental {

CUEXIS_ABI_WARNING_PUSH

// PlaybackSource candidate factories. The old static members keep their declarations, symbols and
// behavior while a supported consumer moves to these entries.
[[nodiscard]] CUEXIS_PLAYBACK_API auto
fromCxcFileGameplayEntry(const std::filesystem::path& locator, std::string entryPath,
                         const GameplayConfiguration& configuration,
                         GameplayConfigurationDecodeBudget configurationBudget,
                         GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
fromCxcMemoryGameplayEntry(std::vector<std::byte> packageBytes, std::string entryPath,
                           const GameplayConfiguration& configuration,
                           GameplayConfigurationDecodeBudget configurationBudget,
                           GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
fromFilesystemGameplayEntry(const std::filesystem::path& locator, std::string entryPath,
                            const GameplayConfiguration& configuration,
                            GameplayConfigurationDecodeBudget configurationBudget,
                            GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto fromGameplayEntry(
    std::string sourceId, std::string metadataJson, std::vector<std::byte> entryBytes,
    const GameplayConfiguration& configuration, GameplayConfigurationDecodeBudget metadataBudget,
    GameplayGraphDecodeBudget graphBudget, std::vector<PlaybackAssetDescriptor> assets,
    std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
fromGameplayPacked(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                   const GameplayConfiguration& configuration,
                   std::vector<PlaybackAssetDescriptor> assets,
                   std::shared_ptr<content::IContentProvider> provider,
                   GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
    -> core::Result<PlaybackSource>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
fromGameplayGraph(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                  const GameplayConfiguration& configuration, GameplayGraphDecodeBudget budget,
                  std::vector<PlaybackAssetDescriptor> assets,
                  std::shared_ptr<content::IContentProvider> provider,
                  GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
    -> core::Result<PlaybackSource>;

// PlaybackSession members. The first parameter replaces the original implicit object; every other
// parameter, default and return type keeps the member declaration.
[[nodiscard]] CUEXIS_PLAYBACK_API auto
prepareGameplayLoad(PlaybackSession& session, PlaybackSource&& source, PlaybackMode mode,
                    const GameplayContent& content) -> core::Result<PreparedPlayback>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
prepareGameplayReload(PlaybackSession& session, PlaybackSource&& source,
                      const GameplayContent& content, ReloadPolicy policy)
    -> core::Result<PreparedPlayback>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto submitGameplay(PlaybackSession& session,
                                                      std::span<const GameplayInput> inputs)
    -> core::Result<void>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
advanceGameplay(PlaybackSession& session, GameplayTick advancementTick,
                GameplayPresentationTick presentationTick, const RuntimeFrame& frame)
    -> core::Result<void>;
// The bound v3 entries. The buffer is prepared once per run and then passed to every advance call
// of that run; `advanceGameplay` is distinguished from the legacy overload by the run key and the
// buffer from their types, so the two never resolve to one another.
[[nodiscard]] CUEXIS_PLAYBACK_API auto
prepareGameplaySettlementBuffer(const PlaybackSession& session)
    -> core::Result<GameplaySettlementBuffer>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
advanceGameplay(PlaybackSession& session, GameplayTick advancementTick, GameplayRunKey run,
                GameplaySettlementBuffer& buffer) -> core::Result<GameplayAdvanceOutcome>;
// The Stop pre-check and the atomic Stop seal of the same bound run. The query reads the kernel's
// own accepted ingress cursor through the library boundary; it must run before the cut, after the
// owner has stopped ordinary admission. The cut is accepted only when its upper bound still equals
// the kernel cursor, and it projects the sealed prefix through the same settlement buffer.
[[nodiscard]] CUEXIS_PLAYBACK_API auto queryGameplayStopCut(const PlaybackSession& session)
    -> core::Result<GameplayStopCutQuery>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto advanceGameplayStopCut(PlaybackSession& session,
                                                              const GameplayStopCut& cut,
                                                              GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceOutcome>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto gameplayState(const PlaybackSession& session)
    -> core::Result<GameplayState>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto
queryGameplayCapability(const PlaybackSession& session, std::string_view id,
                        std::string_view revision, const GameplayConfiguration* pending = nullptr)
    -> core::Result<GameplayCapabilityQuery>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto queryGameplay(const PlaybackSession& session)
    -> core::Result<GameplayResult>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto queryGameplayPresentation(const PlaybackSession& session)
    -> core::Result<GameplayPresentationMap>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto gameplayFeedback(const PlaybackSession& session,
                                                        std::uint64_t scope)
    -> core::Result<std::vector<FeedbackObservation>>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto sampleGameplayPresentation(PlaybackSession& session,
                                                                  GameplayPresentationTick tick,
                                                                  const RuntimeFrame& frame)
    -> core::Result<void>;
[[nodiscard]] CUEXIS_PLAYBACK_API auto controlGameplay(PlaybackSession& session,
                                                       GameplayControl control)
    -> core::Result<void>;

CUEXIS_ABI_WARNING_POP

} // namespace cuexis::playback::experimental
