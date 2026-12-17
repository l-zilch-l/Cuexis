#pragma once

#include <cuexis/playback/execution_control.hpp>

namespace cuexis::playback::detail {

// Only a successful step from this operation and target can discharge a participant.
[[nodiscard]] inline auto matchingStep(const ControlReceipt& proof, Participant participant,
                                       StepPhase phase) noexcept -> const StepReceipt* {
    const auto slot = static_cast<unsigned>(participant);
    const auto index = static_cast<unsigned>(phase);
    if (slot >= proof.steps.size() || index >= proof.steps[slot].size())
        return nullptr;
    const auto& step = proof.steps[slot][index];
    if (!step || step->status != StepStatus::applied ||
        step->request.target != proof.request.target ||
        step->request.key.operationId != proof.request.operationId ||
        step->request.key.participant != participant || step->request.key.phase != phase ||
        step->request.key.sessionScope != proof.request.context.sessionScope)
        return nullptr;
    return &*step;
}

struct RetirementEvidence final {
    bool captureCleared;
    bool audioCleared;
};

// Session authority and ledger replay remain local to each caller.
[[nodiscard]] inline auto retirementEvidence(const ControlReceipt& proof) noexcept
    -> RetirementEvidence {
    const bool captureCleared =
        !proof.request.participants[0] ||
        matchingStep(proof, Participant::capture, StepPhase::cut) != nullptr;
    const bool audioCleared = [&] {
        if (!proof.request.participants[2])
            return true;
        const auto* isolation = matchingStep(proof, Participant::audio, StepPhase::isolate);
        return matchingStep(proof, Participant::audio, StepPhase::stop) != nullptr && isolation &&
               isolation->effects.callbackIsolated;
    }();
    return {captureCleared, audioCleared};
}

} // namespace cuexis::playback::detail
