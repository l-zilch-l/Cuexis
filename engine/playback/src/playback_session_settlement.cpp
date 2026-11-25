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
    if (!state.advanceKernel || !state.advancePrepared) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    const auto& kernel = *state.advanceKernel;
    const auto advanceState = kernel.state();
    if (advanceState != judgement::runtime::AdvanceSessionState::prepared) {
        return core::unexpected(stateRejection(
            advanceState == judgement::runtime::AdvanceSessionState::faulted ? "faulted"
                                                                             : "not_prepared",
            "the bound v3 advance run is not prepared"));
    }
    try {
        auto bufferState = std::make_unique<GameplaySettlementBufferState>();
        bufferState->sessionToken = state.sessionToken;
        bufferState->run = GameplayRunKey{state.advanceRun.sessionScope, state.advanceRun.runEpoch};
        bufferState->preparedIdentity = std::string{state.advancePrepared->identity()};
        bufferState->capacity = kernel.settlementCapacity();
        bufferState->slots.assign(bufferState->capacity, judgement::SettlementEvent{});
        bufferState->dictionary = projectDictionary(kernel.dictionary());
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

auto GameplaySettlementAccess::advance(PlaybackSession& session, GameplayTick horizon,
                                       GameplayRunKey run, GameplaySettlementBuffer& buffer)
    -> core::Result<GameplayAdvanceOutcome> {
    auto& state = *session.state_;
    if (!state.ownerThread.isCurrent()) {
        return core::unexpected(
            ownerRejection("wrong_thread", "the PlaybackSession belongs to another thread"));
    }
    if (state.operationActive) {
        return core::unexpected(
            ownerRejection("reentrant", "the PlaybackSession operation is already active"));
    }
    if (!state.advanceKernel || !state.advancePrepared) {
        return core::unexpected(
            stateRejection("not_prepared", "the session has no bound v3 advance run"));
    }
    const auto advanceState = state.advanceKernel->state();
    if (advanceState != judgement::runtime::AdvanceSessionState::prepared) {
        return core::unexpected(stateRejection(
            advanceState == judgement::runtime::AdvanceSessionState::faulted ? "faulted"
                                                                             : "not_prepared",
            "the bound v3 advance run refuses further calls"));
    }
    auto* bufferState = buffer.state_.get();
    if (bufferState == nullptr) {
        return core::unexpected(
            bufferRejection("empty_buffer", "the settlement buffer carries no state"));
    }
    // Run mismatch is reported before any buffer binding or kernel work, so a caller that names
    // another run never reaches the slots.
    const auto bound = judgement::RunKey{run.sessionScope, run.runEpoch};
    if (bound != state.advanceRun) {
        return core::unexpected(runRejection("the advance call names another run"));
    }
    if (GameplayRunKey{bound.sessionScope, bound.runEpoch} != bufferState->run) {
        return core::unexpected(runRejection("the settlement buffer belongs to another run"));
    }
    if (bufferState->sessionToken != state.sessionToken) {
        return core::unexpected(
            bufferRejection("session_binding", "the settlement buffer belongs to another session"));
    }
    if (bufferState->preparedIdentity != state.advancePrepared->identity()) {
        return core::unexpected(bufferRejection(
            "prepared_identity", "the settlement buffer belongs to another prepared run"));
    }
    if (bufferState->capacity != state.advanceKernel->settlementCapacity()) {
        return core::unexpected(bufferRejection(
            "capacity", "the settlement buffer capacity differs from the prepared run"));
    }
    // From here the call is one session transaction: a reentrant call from the kernel's own test
    // hook observes the active operation instead of entering the run again.
    SessionOperation operation{state.operationActive};
    auto summary =
        state.advanceKernel->advance(judgement::Tick{horizon.value}, bound,
                                     std::span<judgement::SettlementEvent>{bufferState->slots});
    if (!summary) {
        // A pre-check rejection leaves the buffer's `written` range exactly as it was.
        return core::unexpected(std::move(summary.error()));
    }
    const auto outcome = judgement::runtime::toAdvanceOutcome(*summary, bound);
    auto projected = project(buffer, outcome);
    state.bumpGeneration();
    return projected;
}

auto GameplaySettlementAccess::project(GameplaySettlementBuffer& buffer,
                                       const judgement::AdvanceOutcome& outcome) noexcept
    -> GameplayAdvanceOutcome {
    auto* state = buffer.state_.get();
    if (state == nullptr) {
        return GameplayAdvanceOutcome{};
    }
    // Defensive clamp: the kernel never reports more slots than the capacity, and the clamp keeps
    // an out-of-range `written` from ever exposing an unfilled slot.
    state->written = outcome.written < state->capacity ? outcome.written : state->capacity;
    GameplayAdvanceOutcome projected;
    projected.run = GameplayRunKey{outcome.run.sessionScope, outcome.run.runEpoch};
    projected.written = state->written;
    if (outcome.processedThrough) {
        projected.processedThrough = GameplayTick{outcome.processedThrough->value()};
    }
    projected.status = toPlaybackStatus(outcome.status);
    projected.fault = GameplayFaultCode{toPlaybackFaultStage(outcome.fault.stage),
                                        toPlaybackFaultReason(outcome.fault.reason)};
    if (outcome.score) {
        projected.score = GameplayNormalizedScoreResult{
            outcome.score->j,     outcome.score->jMax,  outcome.score->c,
            outcome.score->cMax,  outcome.score->mj,    outcome.score->mc,
            outcome.score->score, outcome.score->combo, outcome.score->maxCombo};
    }
    return projected;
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

} // namespace experimental
} // namespace cuexis::playback
