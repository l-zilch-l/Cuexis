// Installed-header ABI and compatibility probe for the Playback facade.
//
// The same source is built against production and experimental prefixes. The two pimpl facades
// must keep a pointer-sized, non-copyable layout; PreparedPlayback remains nothrow-movable.
// ExecutionFence exists only in the experimental package and must keep its four-u64 value layout.
// Pin experimental signatures independently of the removed members.
#include <cuexis/playback/content_provider.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#if __has_include(<cuexis/playback/prepared_presentation_access.hpp>) || \
    __has_include(<cuexis/playback/playback_candidate_access.hpp>) || \
    __has_include(<cuexis/playback/execution_host_access.hpp>)
#error Build-only playback bridges must not be installed.
#endif

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/execution_control.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#endif

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#if defined(CUEXIS_ABI_EXPECT_CANDIDATE) != defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#error The installed package flavor does not match the ABI probe mode.
#endif

namespace {

using cuexis::playback::PlaybackSession;
using cuexis::playback::PlaybackSource;
using cuexis::playback::PreparedPlayback;

static_assert(std::is_final_v<PlaybackSession>);
static_assert(sizeof(PlaybackSession) == sizeof(void*));
static_assert(alignof(PlaybackSession) == alignof(void*));
static_assert(!std::is_copy_constructible_v<PlaybackSession>);
static_assert(!std::is_copy_assignable_v<PlaybackSession>);
static_assert(!std::is_move_constructible_v<PlaybackSession>);
static_assert(!std::is_move_assignable_v<PlaybackSession>);

static_assert(std::is_final_v<PreparedPlayback>);
static_assert(sizeof(PreparedPlayback) == sizeof(void*));
static_assert(alignof(PreparedPlayback) == alignof(void*));
static_assert(!std::is_copy_constructible_v<PreparedPlayback>);
static_assert(!std::is_copy_assignable_v<PreparedPlayback>);
static_assert(std::is_nothrow_move_constructible_v<PreparedPlayback>);
static_assert(std::is_nothrow_move_assignable_v<PreparedPlayback>);

static_assert(sizeof(PlaybackSource) == sizeof(void*));
static_assert(alignof(PlaybackSource) == alignof(void*));
template <class T>
concept HasMaterialize = requires { &T::materializePresentation; };
template <class T>
concept HasFailed = requires { T::Failed; };
template <class T>
concept HasFence = requires(T& session) { session.executionFence(); };
template <class T>
concept HasGameplay = requires(T& session) { session.queryGameplay(); };
template <class T>
concept HasPacked = requires { &T::fromGameplayPacked; };
template <class T>
concept HasProfileVersion = requires(T caps) { caps.builtInRendererProfileVersion; };
template <class T>
concept HasEs300Flag = requires(T caps) { caps.shaderGlslEs300; };
static_assert(!HasProfileVersion<cuexis::playback::PresentationCapabilities>);
static_assert(!HasEs300Flag<cuexis::playback::PresentationCapabilities>);
static_assert(!HasMaterialize<PreparedPlayback>);
static_assert(!HasFailed<cuexis::playback::SessionState>);
static_assert(!HasFence<PlaybackSession> && !HasGameplay<PlaybackSession>);
static_assert(!HasPacked<PlaybackSource>);

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
using cuexis::playback::ExecutionFence;
using cuexis::playback::GameplayReplay;
using cuexis::playback::GameplayReplayCut;
using cuexis::playback::GameplaySettlementBuffer;
using cuexis::playback::GameplaySettlementEvent;
namespace experimental = cuexis::playback::experimental;

static_assert(std::is_final_v<ExecutionFence>);
static_assert(sizeof(ExecutionFence) == 4 * sizeof(std::uint64_t));
static_assert(alignof(ExecutionFence) == alignof(std::uint64_t));
static_assert(std::is_copy_constructible_v<ExecutionFence>);
static_assert(std::is_copy_assignable_v<ExecutionFence>);
static_assert(std::is_nothrow_move_constructible_v<ExecutionFence>);
static_assert(std::is_nothrow_move_assignable_v<ExecutionFence>);

using namespace cuexis::playback;
static_assert(std::is_same_v<decltype(&experimental::invalidateGameplayClock),
                             cuexis::core::Result<void> (*)(PlaybackSession&)>);
static_assert(std::is_same_v<decltype(&experimental::mapGameplayClock),
                             cuexis::core::Result<ClockTicks> (*)(
                                 PlaybackSession&, const ClockObservation&, std::int64_t)>);
static_assert(std::is_same_v<decltype(&experimental::gameplayReplayCut),
                             cuexis::core::Result<GameplayReplayCut> (*)(
                                 const PlaybackSession&, const GameplayReplay&, GameplayTick)>);
static_assert(std::is_same_v<decltype(&experimental::gameplayFeedback),
                             cuexis::core::Result<std::vector<FeedbackObservation>> (*)(
                                 const PlaybackSession&, const std::uint64_t)>);
static_assert(std::is_same_v<decltype(&experimental::sampleGameplayPresentation),
                             cuexis::core::Result<void> (*)(
                                 PlaybackSession&, GameplayPresentationTick, const RuntimeFrame&)>);
static_assert(
    std::is_same_v<decltype(&experimental::prepareGameplayLoad),
                   cuexis::core::Result<PreparedPlayback> (*)(
                       PlaybackSession&, PlaybackSource&&, PlaybackMode, const GameplayContent&)>);
static_assert(
    std::is_same_v<decltype(&experimental::prepareGameplayReload),
                   cuexis::core::Result<PreparedPlayback> (*)(
                       PlaybackSession&, PlaybackSource&&, const GameplayContent&, ReloadPolicy)>);
static_assert(std::is_same_v<decltype(&experimental::submitGameplay),
                             cuexis::core::Result<void> (*)(PlaybackSession&,
                                                            std::span<const GameplayInput>)>);
static_assert(std::is_same_v<decltype(&experimental::gameplayState),
                             cuexis::core::Result<GameplayState> (*)(const PlaybackSession&)>);
static_assert(std::is_same_v<decltype(&experimental::queryGameplayCapability),
                             cuexis::core::Result<GameplayCapabilityQuery> (*)(
                                 const PlaybackSession&, std::string_view, std::string_view,
                                 const GameplayConfiguration*)>);
static_assert(std::is_same_v<decltype(&experimental::queryGameplay),
                             cuexis::core::Result<GameplayResult> (*)(const PlaybackSession&)>);
static_assert(
    std::is_same_v<decltype(&experimental::queryGameplayPresentation),
                   cuexis::core::Result<GameplayPresentationMap> (*)(const PlaybackSession&)>);
static_assert(
    std::is_same_v<decltype(&experimental::gameplayAdvanceReceipt),
                   cuexis::core::Result<GameplayAdvanceReceipt> (*)(const PlaybackSession&)>);
static_assert(std::is_same_v<decltype(&experimental::archiveGameplay),
                             cuexis::core::Result<GameplayReplay> (*)(const PlaybackSession&)>);
static_assert(std::is_same_v<decltype(&experimental::snapshotGameplay),
                             cuexis::core::Result<GameplaySnapshot> (*)(const PlaybackSession&)>);
static_assert(std::is_same_v<decltype(&experimental::evaluateGameplayReplay),
                             cuexis::core::Result<GameplayReplayEvaluation> (*)(
                                 const PlaybackSession&, const GameplayReplay&)>);
static_assert(
    std::is_same_v<decltype(&experimental::restoreGameplay),
                   cuexis::core::Result<void> (*)(PlaybackSession&, const GameplaySnapshot&,
                                                  GameplayPresentationTick, const RuntimeFrame&)>);
static_assert(std::is_same_v<decltype(&experimental::checkpointGameplay),
                             cuexis::core::Result<GameplayCheckpoint> (*)(
                                 const PlaybackSession&, const GameplayReplay&, GameplayTick)>);
static_assert(std::is_same_v<decltype(&experimental::controlGameplay),
                             cuexis::core::Result<void> (*)(PlaybackSession&, GameplayControl)>);
static_assert(std::is_same_v<decltype(&experimental::beginRealtimeGameplay),
                             cuexis::core::Result<void> (*)(
                                 PlaybackSession&, SchedulingProfile, ClockMappingConfiguration,
                                 GameplayExecutionContext, std::string)>);
static_assert(std::is_same_v<decltype(&experimental::beginRealtimeTail),
                             cuexis::core::Result<TailClockTransition> (*)(
                                 PlaybackSession&, const ClockObservation&, std::uint64_t,
                                 TailProfile, std::int64_t)>);
static_assert(
    std::is_same_v<decltype(&experimental::deliverGameplayCapture),
                   cuexis::core::Result<void> (*)(PlaybackSession&, const GameplayCaptureDelivery&,
                                                  const ClockObservation&, std::int64_t)>);
static_assert(std::is_same_v<decltype(&experimental::requestGameplayAdvance),
                             cuexis::core::Result<GameplayAdvanceDecision> (*)(
                                 PlaybackSession&, GameplayAdvanceRequest, const ClockObservation&,
                                 std::int64_t)>);
static_assert(std::is_same_v<decltype(&experimental::queryGameplayAdvance),
                             cuexis::core::Result<GameplayAdvanceDecision> (*)(
                                 const PlaybackSession&, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&experimental::retireGameplayAdvance),
                             cuexis::core::Result<void> (*)(PlaybackSession&, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&experimental::acceptGameplayControl),
                             cuexis::core::Result<void> (*)(
                                 PlaybackSession&, GameplayExecutionContext, std::uint64_t)>);
static_assert(std::is_same_v<decltype(&experimental::pauseRealtimeGameplay),
                             cuexis::core::Result<void> (*)(PlaybackSession&, std::int64_t)>);
static_assert(
    std::is_same_v<decltype(&experimental::resumeRealtimeGameplay),
                   cuexis::core::Result<void> (*)(
                       PlaybackSession&, const GameplayReconciliation&, GameplayExecutionContext,
                       const ClockObservation&, std::int64_t, bool, std::optional<std::int64_t>)>);
static_assert(std::is_same_v<decltype(&experimental::gameplayExecutionLag),
                             cuexis::core::Result<GameplayExecutionLag> (*)(const PlaybackSession&,
                                                                            GameplayTick)>);
static_assert(std::is_same_v<decltype(&experimental::fromCxcFileGameplayEntry),
                             cuexis::core::Result<PlaybackSource> (*)(
                                 const std::filesystem::path&, std::string,
                                 const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                                 GameplayGraphDecodeBudget, GameplayPrepareIntent)>);
static_assert(std::is_same_v<decltype(&experimental::fromCxcMemoryGameplayEntry),
                             cuexis::core::Result<PlaybackSource> (*)(
                                 std::vector<std::byte>, std::string, const GameplayConfiguration&,
                                 GameplayConfigurationDecodeBudget, GameplayGraphDecodeBudget,
                                 GameplayPrepareIntent)>);
static_assert(std::is_same_v<decltype(&experimental::fromFilesystemGameplayEntry),
                             cuexis::core::Result<PlaybackSource> (*)(
                                 const std::filesystem::path&, std::string,
                                 const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                                 GameplayGraphDecodeBudget, GameplayPrepareIntent)>);
static_assert(
    std::is_same_v<decltype(&experimental::fromGameplayEntry),
                   cuexis::core::Result<PlaybackSource> (*)(
                       std::string, std::string, std::vector<std::byte>,
                       const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                       GameplayGraphDecodeBudget, std::vector<PlaybackAssetDescriptor>,
                       std::shared_ptr<cuexis::content::IContentProvider>, GameplayPrepareIntent)>);
static_assert(
    std::is_same_v<decltype(&experimental::fromGameplayPacked),
                   cuexis::core::Result<PlaybackSource> (*)(
                       std::string, std::string, std::vector<std::byte>,
                       const GameplayConfiguration&, std::vector<PlaybackAssetDescriptor>,
                       std::shared_ptr<cuexis::content::IContentProvider>, GameplayPrepareIntent)>);
static_assert(std::is_same_v<
              decltype(&experimental::fromGameplayGraph),
              cuexis::core::Result<PlaybackSource> (*)(
                  std::string, std::string, std::vector<std::byte>, const GameplayConfiguration&,
                  GameplayGraphDecodeBudget, std::vector<PlaybackAssetDescriptor>,
                  std::shared_ptr<cuexis::content::IContentProvider>, GameplayPrepareIntent)>);
using advance_legacy_free = cuexis::core::Result<void> (*)(
    PlaybackSession&, cuexis::playback::GameplayTick, cuexis::playback::GameplayPresentationTick,
    const cuexis::playback::RuntimeFrame&);
using advance_bound_free = cuexis::core::Result<cuexis::playback::GameplayAdvanceOutcome> (*)(
    PlaybackSession&, cuexis::playback::GameplayTick, cuexis::playback::GameplayRunKey,
    GameplaySettlementBuffer&);
static_assert(
    std::is_same_v<decltype(static_cast<advance_legacy_free>(&experimental::advanceGameplay)),
                   advance_legacy_free>);
static_assert(
    std::is_same_v<decltype(static_cast<advance_bound_free>(&experimental::advanceGameplay)),
                   advance_bound_free>);

// Both seek overloads remain distinct and exact.
using seek_short_free = cuexis::core::Result<void> (*)(PlaybackSession&, const GameplayReplay&,
                                                       cuexis::playback::GameplayTick,
                                                       cuexis::playback::GameplayPresentationTick,
                                                       const cuexis::playback::RuntimeFrame&);
using seek_cut_free = cuexis::core::Result<void> (*)(
    PlaybackSession&, const GameplayReplay&, cuexis::playback::GameplayTick,
    const GameplayReplayCut&, std::span<const cuexis::playback::GameplayCheckpoint>,
    cuexis::playback::GameplayPresentationTick, const cuexis::playback::RuntimeFrame&);
static_assert(std::is_same_v<decltype(static_cast<seek_short_free>(&experimental::seekGameplay)),
                             seek_short_free>);
static_assert(std::is_same_v<decltype(static_cast<seek_cut_free>(&experimental::seekGameplay)),
                             seek_cut_free>);

// New bound-v3 entries have no old member counterpart, so pin their complete signatures directly.
using settlement_buffer_free =
    cuexis::core::Result<GameplaySettlementBuffer> (*)(const PlaybackSession&);
using settlement_at_member = std::optional<GameplaySettlementEvent> (GameplaySettlementBuffer::*)(
    std::size_t) const noexcept;
using settlement_dictionary_member = const cuexis::playback::GameplaySettlementDictionary& (
    GameplaySettlementBuffer::*)() const noexcept;
static_assert(std::is_same_v<decltype(&experimental::prepareGameplaySettlementBuffer),
                             settlement_buffer_free>);
static_assert(std::is_same_v<decltype(&GameplaySettlementBuffer::at), settlement_at_member>);
static_assert(
    std::is_same_v<decltype(&GameplaySettlementBuffer::dictionary), settlement_dictionary_member>);
static_assert(!std::is_copy_constructible_v<GameplaySettlementBuffer>);
static_assert(!std::is_copy_assignable_v<GameplaySettlementBuffer>);
static_assert(std::is_nothrow_move_constructible_v<GameplaySettlementBuffer>);
static_assert(std::is_nothrow_move_assignable_v<GameplaySettlementBuffer>);
static_assert(std::is_nothrow_destructible_v<GameplaySettlementBuffer>);

// The one old free function in this table is the reconciliation identity operation.
static_assert(std::is_same_v<decltype(&cuexis::playback::computeGameplayReconciliationIdentity),
                             decltype(&experimental::computeGameplayReconciliationIdentity)>);

// Defaults are intentionally checked through call expressions, not through function pointer
// types. Omitting these arguments must still compile against the installed headers.
using new_query_default = decltype(experimental::queryGameplayCapability(
    std::declval<const PlaybackSession&>(), std::declval<std::string_view>(),
    std::declval<std::string_view>()));
static_assert(std::is_same_v<new_query_default,
                             cuexis::core::Result<cuexis::playback::GameplayCapabilityQuery>>);

using new_pause_default =
    decltype(experimental::pauseRealtimeGameplay(std::declval<PlaybackSession&>()));
static_assert(std::is_same_v<new_pause_default, cuexis::core::Result<void>>);

using new_resume_default = decltype(experimental::resumeRealtimeGameplay(
    std::declval<PlaybackSession&>(),
    std::declval<const cuexis::playback::GameplayReconciliation&>(),
    std::declval<cuexis::playback::GameplayExecutionContext>(),
    std::declval<const cuexis::playback::ClockObservation&>(), std::declval<std::int64_t>(),
    std::declval<bool>()));
static_assert(std::is_same_v<new_resume_default, cuexis::core::Result<void>>);

using new_packed_default = decltype(experimental::fromGameplayPacked(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
static_assert(std::is_same_v<new_packed_default, cuexis::core::Result<PlaybackSource>>);

using new_graph_default = decltype(experimental::fromGameplayGraph(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<cuexis::playback::GameplayGraphDecodeBudget>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
static_assert(std::is_same_v<new_graph_default, cuexis::core::Result<PlaybackSource>>);
#endif

[[nodiscard]] auto check() -> bool {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    const ExecutionFence zero;
    if (zero.scope() != 0 || zero.generation() != 0 || zero.candidateId() != 0 ||
        zero.controlSequence() != 0) {
        return false;
    }
    const auto copy = zero;
    if (!(copy == zero)) {
        return false;
    }
#endif
    return true;
}

} // namespace

int main() {
    if (!check()) {
        std::cerr << "installed Playback facade ABI behavior check failed\n";
        return 1;
    }

    std::cout << "installed Playback facade ABI passed"
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
              << " flavor=experimental"
#else
              << " flavor=production"
#endif
              << " PlaybackSession=" << sizeof(PlaybackSession)
              << " PreparedPlayback=" << sizeof(PreparedPlayback)
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
              << " ExecutionFence=" << sizeof(ExecutionFence)
#endif
              << '\n';
    return 0;
}
