// PlaybackSession v3 settlement: the owning buffer, its dictionary and the post-seal projection.
//
// Every definition here belongs to the candidate-only Playback closure. The two facade entries at
// the bottom forward to the seam above them; the legacy `advanceGameplay` entry and its Fold
// session keep their declarations and behavior and are not touched by this unit.
//
// Allocation boundary: `prepareBuffer` copies the dictionary, allocates the kernel slots and
// strings before the run starts. `advance` runs the kernel transaction, whose own draft and Fold
// allocations are the kernel's documented boundary, and then calls `project`, which only copies
// fixed-size values. Nothing after a successful seal allocates or throws.

#include "playback_settlement_internal.hpp"

#include <span>
#include <string>

namespace cuexis::playback::detail {
namespace {

// The owning dictionary projection. This is the only place the dictionary strings and the
// emission-path vectors are copied; it runs in `prepareBuffer` before the run starts.
auto projectDictionary(const judgement::SettlementDictionary& source)
    -> GameplaySettlementDictionary {
    GameplaySettlementDictionary dictionary;
    dictionary.phases.reserve(source.phases.size());
    for (const auto& phase : source.phases) {
        dictionary.phases.push_back(GameplaySettlementPhase{
            toPlaybackRequirement(phase.requirement), toPlaybackPhase(phase.phase)});
    }
    dictionary.grades = source.grades;
    return dictionary;
}

} // namespace

auto GameplaySettlementAccess::prepareBuffer(const PlaybackSession& session)
    -> core::Result<GameplaySettlementBuffer> {
    const auto& state = *session.state_;
    if (!state.ownerThread.isCurrent()) {
        return core::unexpected(ownerError("prepare_gameplay_settlement"));
    }
    if (state.operationActive) {
        return core::unexpected(reentryError("prepare_gameplay_settlement"));
    }
    if (!state.gameplay || state.gameplayContent.valid()) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    try {
        // `replay()` is a pre-seal read. It is used here, rather than on the advance path, to
        // distinguish a prepared owner from a faulted one without exposing the session's kernel.
        auto snapshot = judgement::detail::SessionAccess::replay(*state.gameplay);
        if (!snapshot) {
            return core::unexpected(std::move(snapshot.error()));
        }
        if (snapshot->state != judgement::runtime::AdvanceSessionState::prepared) {
            return core::unexpected(
                stateRejection(snapshot->state == judgement::runtime::AdvanceSessionState::faulted
                                   ? "faulted"
                                   : "not_prepared",
                               "the bound v3 advance run is not prepared"));
        }
        auto capacity = judgement::detail::SessionAccess::settlementCapacity(*state.gameplay);
        if (!capacity) {
            return core::unexpected(std::move(capacity.error()));
        }
        auto identity = judgement::detail::SessionAccess::preparedIdentity(*state.gameplay);
        if (!identity) {
            return core::unexpected(std::move(identity.error()));
        }
        auto dictionary = judgement::detail::SessionAccess::dictionary(*state.gameplay);
        if (!dictionary || *dictionary == nullptr) {
            return core::unexpected(
                stateRejection("not_prepared", "the bound v3 advance run has no dictionary"));
        }
        auto bufferState = std::make_unique<GameplaySettlementBufferState>();
        bufferState->sessionToken = state.sessionToken;
        bufferState->bindingGeneration = state.gameplayBindingGeneration;
        bufferState->run = GameplayRunKey{snapshot->run.sessionScope, snapshot->run.runEpoch};
        bufferState->preparedIdentity = std::string{*identity};
        bufferState->capacity = *capacity;
        bufferState->slots.assign(bufferState->capacity, judgement::SettlementEvent{});
        bufferState->dictionary = projectDictionary(**dictionary);
        // The event `phaseIndex` and `gradeIndex` are the dictionary indices; a dictionary that
        // does not line up with the settlement capacity would silently shift every fact.
        if (bufferState->dictionary.phases.size() != bufferState->capacity) {
            return core::unexpected(
                bufferRejection("dictionary_capacity",
                                "the prepared dictionary does not match the settlement capacity"));
        }
        return GameplaySettlementBuffer{std::move(bufferState)};
    } catch (...) {
        return core::unexpected(gameplayError("settlement buffer allocation failed"));
    }
}

auto GameplaySettlementAccess::validateBinding(PlaybackSession& session, GameplayRunKey run,
                                               GameplaySettlementBuffer& buffer)
    -> core::Result<GameplaySettlementBinding> {
    if (!session.state_) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    auto& state = *session.state_;
    if (!state.ownerThread.isCurrent()) {
        return core::unexpected(
            ownerRejection("wrong_thread", "the PlaybackSession belongs to another thread"));
    }
    if (state.operationActive) {
        return core::unexpected(
            ownerRejection("reentrant", "the PlaybackSession operation is already active"));
    }
    if (!state.gameplay || state.gameplayContent.valid()) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    // State and run are read from the single JudgementSession owner, never from a parallel
    // Playback field. This preflight is deliberately before the buffer/run/slot mutation path.
    auto owner = judgement::detail::SessionAccess::replay(*state.gameplay);
    if (!owner) {
        return core::unexpected(std::move(owner.error()));
    }
    if (owner->state == judgement::runtime::AdvanceSessionState::faulted) {
        return core::unexpected(stateRejection("faulted", "the bound v3 advance run is faulted"));
    }
    if (owner->state != judgement::runtime::AdvanceSessionState::prepared) {
        return core::unexpected(
            stateRejection("not_prepared", "the bound v3 advance run is not prepared"));
    }
    auto* bufferState = buffer.state_.get();
    if (bufferState == nullptr) {
        return core::unexpected(
            bufferRejection("empty_buffer", "the settlement buffer carries no state"));
    }
    const auto bound = judgement::RunKey{run.sessionScope, run.runEpoch};
    if (bound != owner->run) {
        return core::unexpected(runRejection("the advance call names another run"));
    }
    if (GameplayRunKey{owner->run.sessionScope, owner->run.runEpoch} != bufferState->run) {
        return core::unexpected(runRejection("the settlement buffer belongs to another run"));
    }
    if (bufferState->sessionToken != state.sessionToken) {
        return core::unexpected(
            bufferRejection("session_binding", "the settlement buffer belongs to another session"));
    }
    if (bufferState->bindingGeneration != state.gameplayBindingGeneration) {
        return core::unexpected(bufferRejection(
            "binding_generation", "the settlement buffer belongs to an older binding"));
    }
    auto identity = judgement::detail::SessionAccess::preparedIdentity(*state.gameplay);
    if (!identity) {
        return core::unexpected(std::move(identity.error()));
    }
    if (bufferState->preparedIdentity != *identity) {
        return core::unexpected(bufferRejection(
            "prepared_identity", "the settlement buffer belongs to another prepared run"));
    }
    auto capacity = judgement::detail::SessionAccess::settlementCapacity(*state.gameplay);
    if (!capacity) {
        return core::unexpected(std::move(capacity.error()));
    }
    if (bufferState->capacity != *capacity) {
        return core::unexpected(bufferRejection(
            "capacity", "the settlement buffer capacity differs from the prepared run"));
    }
    return GameplaySettlementBinding{state.gameplay.get(), bufferState, owner->run};
}

auto GameplaySettlementAccess::advance(PlaybackSession& session, GameplayTick horizon,
                                       GameplayRunKey run, GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceOutcome> {
    auto binding = validateBinding(session, run, buffer);
    if (!binding) {
        return core::unexpected(std::move(binding.error()));
    }
    auto& state = *session.state_;
    // From here the call is one session transaction: a reentrant call from the kernel's own test
    // hook observes the active operation instead of entering the run again.
    SessionOperation operation{state.operationActive};
    auto outcome =
        binding->session->advance(judgement::Tick{horizon.value}, binding->run,
                                  std::span<judgement::SettlementEvent>{binding->buffer->slots});
    if (!outcome) {
        // A pre-check rejection leaves the buffer's `written` range exactly as it was.
        return core::unexpected(std::move(outcome.error()));
    }
    // A successful run changes the kernel frontier, not the bind incarnation. Keeping this token
    // stable lets every buffer minted from the same bind continue to address the same owner while
    // an unload plus a later attach mints a new bind generation.
    if (state.compiledProjectionHistory) {
        const auto count = std::min(outcome->written, binding->buffer->slots.size());
        state.compiledProjectionHistory->append(std::span{binding->buffer->slots}.first(count),
                                                outcome->status);
    }
    state.bumpGeneration();
    return project(buffer, *outcome);
}

auto GameplaySettlementAccess::queryStopCut(const PlaybackSession& session)
    -> core::Result<GameplayStopCutQuery> {
    if (!session.state_) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    const auto& state = *session.state_;
    if (!state.ownerThread.isCurrent()) {
        return core::unexpected(ownerError("query_gameplay_stop_cut"));
    }
    if (state.operationActive) {
        return core::unexpected(reentryError("query_gameplay_stop_cut"));
    }
    if (!state.gameplay || state.gameplayContent.valid()) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    try {
        auto snapshot = judgement::detail::SessionAccess::replay(*state.gameplay);
        if (!snapshot) {
            return core::unexpected(std::move(snapshot.error()));
        }
        if (snapshot->state != judgement::runtime::AdvanceSessionState::prepared) {
            return core::unexpected(
                stateRejection(snapshot->state == judgement::runtime::AdvanceSessionState::faulted
                                   ? "faulted"
                                   : "not_prepared",
                               "the bound v3 advance run is not prepared"));
        }
        auto accepted = judgement::detail::SessionAccess::acceptedIngressThrough(*state.gameplay);
        if (!accepted) {
            return core::unexpected(std::move(accepted.error()));
        }
        GameplayStopCutQuery query;
        query.run = GameplayRunKey{snapshot->run.sessionScope, snapshot->run.runEpoch};
        if (*accepted) {
            query.acceptedThrough = (*accepted)->value();
        }
        return query;
    } catch (...) {
        return core::unexpected(gameplayError("Stop pre-check query failed"));
    }
}

auto GameplaySettlementAccess::advanceStopCut(PlaybackSession& session, const GameplayStopCut& cut,
                                              GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceOutcome> {
    auto binding = validateBinding(session, cut.run, buffer);
    if (!binding) {
        return core::unexpected(std::move(binding.error()));
    }
    auto& state = *session.state_;
    judgement::runtime::StopCut kernelCut;
    kernelCut.run = binding->run;
    if (cut.acceptedThrough) {
        kernelCut.acceptedThrough = judgement::runtime::IngressSequence{*cut.acceptedThrough};
    }
    kernelCut.cutoff = judgement::Tick{cut.cutoff.value};
    // From here the call is one session transaction, exactly like the ordinary advance path.
    SessionOperation operation{state.operationActive};
    auto outcome = binding->session->advanceStopCut(
        kernelCut, std::span<judgement::SettlementEvent>{binding->buffer->slots});
    if (!outcome) {
        // A pre-check or stale-bound rejection leaves the buffer's `written` range unchanged.
        return core::unexpected(std::move(outcome.error()));
    }
    if (state.compiledProjectionHistory) {
        const auto count = std::min(outcome->written, binding->buffer->slots.size());
        state.compiledProjectionHistory->append(std::span{binding->buffer->slots}.first(count),
                                                outcome->status);
    }
    state.bumpGeneration();
    return project(buffer, *outcome);
}

} // namespace cuexis::playback::detail

namespace cuexis::playback {

GameplaySettlementBuffer::GameplaySettlementBuffer(
    std::unique_ptr<detail::GameplaySettlementBufferState> state) noexcept
    : state_(std::move(state)) {}

GameplaySettlementBuffer::GameplaySettlementBuffer(GameplaySettlementBuffer&& other) noexcept
    : state_(std::move(other.state_)) {}

auto GameplaySettlementBuffer::operator=(GameplaySettlementBuffer&& other) noexcept
    -> GameplaySettlementBuffer& {
    if (this != &other) {
        state_ = std::move(other.state_);
    }
    return *this;
}

GameplaySettlementBuffer::~GameplaySettlementBuffer() noexcept = default;

auto GameplaySettlementBuffer::at(std::size_t index) const noexcept
    -> std::optional<GameplaySettlementEvent> {
    if (state_ == nullptr || index >= state_->written) {
        return std::nullopt;
    }
    return detail::toPlaybackEvent(state_->slots[index]);
}

auto GameplaySettlementBuffer::dictionary() const noexcept -> const GameplaySettlementDictionary& {
    if (state_ != nullptr) {
        return state_->dictionary;
    }
    // A moved-from buffer has no dictionary. The one-time construction of the empty value builds
    // two empty vectors, which a Debug STL implements with a container-proxy allocation; keeping it
    // off the live path is what makes the first `dictionary()` read of a valid buffer allocation
    // free. This branch is only reachable after the buffer was moved from.
    static const GameplaySettlementDictionary empty;
    return empty;
}

namespace experimental {

auto prepareGameplaySettlementBuffer(const PlaybackSession& session)
    -> core::Result<GameplaySettlementBuffer> {
    return detail::GameplaySettlementAccess::prepareBuffer(session);
}

auto advanceGameplay(PlaybackSession& session, GameplayTick advancementTick, GameplayRunKey run,
                     GameplaySettlementBuffer& buffer) -> core::Result<GameplayAdvanceOutcome> {
    return detail::GameplaySettlementAccess::advance(session, advancementTick, run, buffer);
}

auto queryGameplayStopCut(const PlaybackSession& session) -> core::Result<GameplayStopCutQuery> {
    return detail::GameplaySettlementAccess::queryStopCut(session);
}

auto advanceGameplayStopCut(PlaybackSession& session, const GameplayStopCut& cut,
                            GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceOutcome> {
    return detail::GameplaySettlementAccess::advanceStopCut(session, cut, buffer);
}

} // namespace experimental
} // namespace cuexis::playback
