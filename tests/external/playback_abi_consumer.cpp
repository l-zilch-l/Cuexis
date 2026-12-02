// Installed-header ABI and compatibility probe for the Playback facade.
//
// The same source is built against production and experimental prefixes. The two pimpl facades
// must keep a pointer-sized, non-copyable layout; PreparedPlayback remains nothrow-movable.
// ExecutionFence exists only in the experimental package and must keep its four-u64 value layout.
// The candidate branch also compiles every public experimental facade entry against its old
// declaration, including the two seek overloads and the defaults that participate in the table.
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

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

using materialize_member = cuexis::core::Result<cuexis::playback::PresentationCandidateInput> (
    PreparedPlayback::*)(const cuexis::playback::PresentationCapabilities&,
                         const cuexis::playback::PresentationRequest&, std::uint64_t, std::uint64_t,
                         std::uint64_t);
static_assert(
    std::is_same_v<decltype(&PreparedPlayback::materializePresentation), materialize_member>);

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

// A member pointer becomes the free-function pointer shape required by the compatibility table:
// the implicit object becomes the first parameter, with const retained for const members.
template <typename> struct member_to_free;
template <typename Result, typename Owner, typename... Parameters>
struct member_to_free<Result (Owner::*)(Parameters...)> {
    using type = Result (*)(Owner&, Parameters...);
};
template <typename Result, typename Owner, typename... Parameters>
struct member_to_free<Result (Owner::*)(Parameters...) const> {
    using type = Result (*)(const Owner&, Parameters...);
};
template <typename Member> using member_to_free_t = typename member_to_free<Member>::type;

// PlaybackSource candidate factories keep the same function pointer type. The defaulted
// intent parameter is checked separately below because defaults are not part of the type.
static_assert(std::is_same_v<decltype(&PlaybackSource::fromCxcFileGameplayEntry),
                             decltype(&experimental::fromCxcFileGameplayEntry)>);
static_assert(std::is_same_v<decltype(&PlaybackSource::fromCxcMemoryGameplayEntry),
                             decltype(&experimental::fromCxcMemoryGameplayEntry)>);
static_assert(std::is_same_v<decltype(&PlaybackSource::fromFilesystemGameplayEntry),
                             decltype(&experimental::fromFilesystemGameplayEntry)>);
static_assert(std::is_same_v<decltype(&PlaybackSource::fromGameplayEntry),
                             decltype(&experimental::fromGameplayEntry)>);
static_assert(std::is_same_v<decltype(&PlaybackSource::fromGameplayPacked),
                             decltype(&experimental::fromGameplayPacked)>);
static_assert(std::is_same_v<decltype(&PlaybackSource::fromGameplayGraph),
                             decltype(&experimental::fromGameplayGraph)>);

// PlaybackSession members with unique names. The table requires all of these to retain their
// return type and complete parameter list, including const qualification.
#define CUEXIS_CHECK_MEMBER_FACADE(member, free_function)                                          \
    static_assert(std::is_same_v<member_to_free_t<decltype(&PlaybackSession::member)>,             \
                                 decltype(&experimental::free_function)>)

CUEXIS_CHECK_MEMBER_FACADE(prepareGameplayLoad, prepareGameplayLoad);
CUEXIS_CHECK_MEMBER_FACADE(prepareGameplayReload, prepareGameplayReload);
CUEXIS_CHECK_MEMBER_FACADE(submitGameplay, submitGameplay);
CUEXIS_CHECK_MEMBER_FACADE(gameplayState, gameplayState);
CUEXIS_CHECK_MEMBER_FACADE(queryGameplayCapability, queryGameplayCapability);
CUEXIS_CHECK_MEMBER_FACADE(queryGameplay, queryGameplay);
CUEXIS_CHECK_MEMBER_FACADE(queryGameplayPresentation, queryGameplayPresentation);
CUEXIS_CHECK_MEMBER_FACADE(gameplayFeedback, gameplayFeedback);
CUEXIS_CHECK_MEMBER_FACADE(sampleGameplayPresentation, sampleGameplayPresentation);
CUEXIS_CHECK_MEMBER_FACADE(controlGameplay, controlGameplay);
CUEXIS_CHECK_MEMBER_FACADE(archiveGameplay, archiveGameplay);
CUEXIS_CHECK_MEMBER_FACADE(snapshotGameplay, snapshotGameplay);
CUEXIS_CHECK_MEMBER_FACADE(evaluateGameplayReplay, evaluateGameplayReplay);
CUEXIS_CHECK_MEMBER_FACADE(restoreGameplay, restoreGameplay);
CUEXIS_CHECK_MEMBER_FACADE(checkpointGameplay, checkpointGameplay);
CUEXIS_CHECK_MEMBER_FACADE(gameplayReplayCut, gameplayReplayCut);
CUEXIS_CHECK_MEMBER_FACADE(invalidateGameplayClock, invalidateGameplayClock);
CUEXIS_CHECK_MEMBER_FACADE(mapGameplayClock, mapGameplayClock);
CUEXIS_CHECK_MEMBER_FACADE(beginRealtimeGameplay, beginRealtimeGameplay);
CUEXIS_CHECK_MEMBER_FACADE(beginRealtimeTail, beginRealtimeTail);
CUEXIS_CHECK_MEMBER_FACADE(deliverGameplayCapture, deliverGameplayCapture);
CUEXIS_CHECK_MEMBER_FACADE(requestGameplayAdvance, requestGameplayAdvance);
CUEXIS_CHECK_MEMBER_FACADE(queryGameplayAdvance, queryGameplayAdvance);
CUEXIS_CHECK_MEMBER_FACADE(retireGameplayAdvance, retireGameplayAdvance);
CUEXIS_CHECK_MEMBER_FACADE(gameplayAdvanceReceipt, gameplayAdvanceReceipt);
CUEXIS_CHECK_MEMBER_FACADE(acceptGameplayControl, acceptGameplayControl);
CUEXIS_CHECK_MEMBER_FACADE(gameplayExecutionLag, gameplayExecutionLag);
#undef CUEXIS_CHECK_MEMBER_FACADE

// The legacy and bound advance entries are overloads. Spell both overload types explicitly so a
// changed parameter, return value, or accidental overload collapse is a compile-time failure.
using advance_legacy_member = cuexis::core::Result<void> (PlaybackSession::*)(
    cuexis::playback::GameplayTick, cuexis::playback::GameplayPresentationTick,
    const cuexis::playback::RuntimeFrame&);
using advance_legacy_free = cuexis::core::Result<void> (*)(
    PlaybackSession&, cuexis::playback::GameplayTick, cuexis::playback::GameplayPresentationTick,
    const cuexis::playback::RuntimeFrame&);
using advance_bound_free = cuexis::core::Result<cuexis::playback::GameplayAdvanceOutcome> (*)(
    PlaybackSession&, cuexis::playback::GameplayTick, cuexis::playback::GameplayRunKey,
    GameplaySettlementBuffer&);
static_assert(std::is_same_v<member_to_free_t<decltype(static_cast<advance_legacy_member>(
                                 &PlaybackSession::advanceGameplay))>,
                             advance_legacy_free>);
static_assert(
    std::is_same_v<decltype(static_cast<advance_legacy_free>(&experimental::advanceGameplay)),
                   advance_legacy_free>);
static_assert(
    std::is_same_v<decltype(static_cast<advance_bound_free>(&experimental::advanceGameplay)),
                   advance_bound_free>);

// Both seek overloads remain distinct and exact.
using seek_short_member = cuexis::core::Result<void> (PlaybackSession::*)(
    const GameplayReplay&, cuexis::playback::GameplayTick,
    cuexis::playback::GameplayPresentationTick, const cuexis::playback::RuntimeFrame&);
using seek_cut_member = cuexis::core::Result<void> (PlaybackSession::*)(
    const GameplayReplay&, cuexis::playback::GameplayTick, const GameplayReplayCut&,
    std::span<const cuexis::playback::GameplayCheckpoint>,
    cuexis::playback::GameplayPresentationTick, const cuexis::playback::RuntimeFrame&);
using seek_short_free = cuexis::core::Result<void> (*)(PlaybackSession&, const GameplayReplay&,
                                                       cuexis::playback::GameplayTick,
                                                       cuexis::playback::GameplayPresentationTick,
                                                       const cuexis::playback::RuntimeFrame&);
using seek_cut_free = cuexis::core::Result<void> (*)(
    PlaybackSession&, const GameplayReplay&, cuexis::playback::GameplayTick,
    const GameplayReplayCut&, std::span<const cuexis::playback::GameplayCheckpoint>,
    cuexis::playback::GameplayPresentationTick, const cuexis::playback::RuntimeFrame&);
static_assert(
    std::is_same_v<
        member_to_free_t<decltype(static_cast<seek_short_member>(&PlaybackSession::seekGameplay))>,
        seek_short_free>);
static_assert(
    std::is_same_v<
        member_to_free_t<decltype(static_cast<seek_cut_member>(&PlaybackSession::seekGameplay))>,
        seek_cut_free>);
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
using old_query_default = decltype(std::declval<const PlaybackSession&>().queryGameplayCapability(
    std::declval<std::string_view>(), std::declval<std::string_view>()));
using new_query_default = decltype(experimental::queryGameplayCapability(
    std::declval<const PlaybackSession&>(), std::declval<std::string_view>(),
    std::declval<std::string_view>()));
static_assert(std::is_same_v<old_query_default, new_query_default>);
static_assert(std::is_same_v<new_query_default,
                             cuexis::core::Result<cuexis::playback::GameplayCapabilityQuery>>);

using old_pause_default = decltype(std::declval<PlaybackSession&>().pauseRealtimeGameplay());
using new_pause_default =
    decltype(experimental::pauseRealtimeGameplay(std::declval<PlaybackSession&>()));
static_assert(std::is_same_v<old_pause_default, new_pause_default>);
static_assert(std::is_same_v<new_pause_default, cuexis::core::Result<void>>);

using old_resume_default = decltype(std::declval<PlaybackSession&>().resumeRealtimeGameplay(
    std::declval<const cuexis::playback::GameplayReconciliation&>(),
    std::declval<cuexis::playback::GameplayExecutionContext>(),
    std::declval<const cuexis::playback::ClockObservation&>(), std::declval<std::int64_t>(),
    std::declval<bool>()));
using new_resume_default = decltype(experimental::resumeRealtimeGameplay(
    std::declval<PlaybackSession&>(),
    std::declval<const cuexis::playback::GameplayReconciliation&>(),
    std::declval<cuexis::playback::GameplayExecutionContext>(),
    std::declval<const cuexis::playback::ClockObservation&>(), std::declval<std::int64_t>(),
    std::declval<bool>()));
static_assert(std::is_same_v<old_resume_default, new_resume_default>);
static_assert(std::is_same_v<new_resume_default, cuexis::core::Result<void>>);

using old_packed_default = decltype(PlaybackSource::fromGameplayPacked(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
using new_packed_default = decltype(experimental::fromGameplayPacked(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
static_assert(std::is_same_v<old_packed_default, new_packed_default>);
static_assert(std::is_same_v<new_packed_default, cuexis::core::Result<PlaybackSource>>);

using old_graph_default = decltype(PlaybackSource::fromGameplayGraph(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<cuexis::playback::GameplayGraphDecodeBudget>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
using new_graph_default = decltype(experimental::fromGameplayGraph(
    std::declval<std::string>(), std::declval<std::string>(),
    std::declval<std::vector<std::byte>>(),
    std::declval<const cuexis::playback::GameplayConfiguration&>(),
    std::declval<cuexis::playback::GameplayGraphDecodeBudget>(),
    std::declval<std::vector<cuexis::playback::PlaybackAssetDescriptor>>(),
    std::declval<std::shared_ptr<cuexis::content::IContentProvider>>()));
static_assert(std::is_same_v<old_graph_default, new_graph_default>);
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
