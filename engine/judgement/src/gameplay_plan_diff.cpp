#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace cuexis::judgement::ge_a1 {

namespace {

auto sameQueryMetadata(const GeA1NormalizedAction& left, const GeA1NormalizedAction& right)
    -> bool {
    return left.readMode == right.readMode && left.eventType == right.eventType &&
           left.maxObservations == right.maxObservations &&
           left.maxOutOfOrder == right.maxOutOfOrder &&
           left.confirmationLagMs == right.confirmationLagMs &&
           left.coveragePremises == right.coveragePremises &&
           left.earliestCandidateTimeMs == right.earliestCandidateTimeMs &&
           left.earliestCoverage == right.earliestCoverage &&
           left.resultMinimumTimeMs == right.resultMinimumTimeMs &&
           left.resultMaximumTimeMs == right.resultMaximumTimeMs &&
           left.resultMinimumDurationMs == right.resultMinimumDurationMs &&
           left.resultMaximumDurationMs == right.resultMaximumDurationMs &&
           left.resultCanBeFound == right.resultCanBeFound;
}

auto sameDirectCxtAction(const GeA1NormalizedAction& left, const GeA1NormalizedAction& right)
    -> bool {
    return left.blockId == right.blockId && left.kind == right.kind &&
           left.semanticId == right.semanticId && left.logicalTimeMs == right.logicalTimeMs &&
           left.type == right.type && left.shape == right.shape && left.startMs == right.startMs &&
           left.endMs == right.endMs && left.publicationOrdinal == right.publicationOrdinal &&
           left.comparison == right.comparison && left.threshold == right.threshold &&
           left.targetTimeMs == right.targetTimeMs && sameQueryMetadata(left, right);
}

auto sameNamedInlineAction(const GeA1NormalizedAction& left, const GeA1NormalizedAction& right)
    -> bool {
    return left.blockId == right.blockId && left.entityIdentity == right.entityIdentity &&
           left.operationId == right.operationId && left.ruleId == right.ruleId &&
           left.expansionOrdinal == right.expansionOrdinal && left.kind == right.kind &&
           left.semanticId == right.semanticId && left.instructionId == right.instructionId &&
           left.factId == right.factId && left.logicalTimeMs == right.logicalTimeMs &&
           left.type == right.type && left.shape == right.shape && left.startMs == right.startMs &&
           left.endMs == right.endMs && left.publicationOrdinal == right.publicationOrdinal &&
           left.resultId == right.resultId && left.definitionSource == right.definitionSource &&
           left.comparison == right.comparison && left.threshold == right.threshold &&
           left.targetTimeMs == right.targetTimeMs && left.matchedValueId == right.matchedValueId &&
           sameQueryMetadata(left, right) && left.valueSource == right.valueSource &&
           left.logicalTimeSource == right.logicalTimeSource && left.operands == right.operands &&
           left.matchBranches == right.matchBranches;
}

auto describeAction(const GeA1NormalizedAction& action) -> std::string {
    std::string result = action.blockId + "/" + action.kind + ":" + action.semanticId + "@" +
                         std::to_string(action.logicalTimeMs) + "[" +
                         std::to_string(action.startMs) + "," + std::to_string(action.endMs) + ")";
    if (!action.resultId.empty())
        result += " result=" + action.resultId;
    if (action.threshold)
        result += " threshold=" + std::to_string(*action.threshold);
    if (action.targetTimeMs)
        result += " target=" + std::to_string(*action.targetTimeMs);
    if (action.eventType)
        result += " event_type=" + std::to_string(static_cast<unsigned>(*action.eventType));
    if (!action.matchedValueId.empty())
        result += " value=" + action.matchedValueId;
    for (const auto& operand : action.operands) {
        result += " " + operand.role + "=";
        if (operand.constantMs)
            result += std::to_string(*operand.constantMs);
        else
            result += operand.reference;
    }
    for (const auto& branch : action.matchBranches) {
        result += " " + branch.predicateId + "->" +
                  (branch.terminal ? std::string{"<terminal>"} : branch.targetBlockId);
    }
    return result;
}

auto sameBranchMapping(const GeA1NormalizedBlock& left, const GeA1NormalizedBlock& right) -> bool {
    return std::is_permutation(left.branches.begin(), left.branches.end(), right.branches.begin(),
                               right.branches.end(),
                               [](const auto& leftBranch, const auto& rightBranch) {
                                   return leftBranch.id == rightBranch.id &&
                                          leftBranch.targetBlockId == rightBranch.targetBlockId &&
                                          leftBranch.predicateId == rightBranch.predicateId &&
                                          leftBranch.label == rightBranch.label &&
                                          leftBranch.terminal == rightBranch.terminal;
                               });
}

auto sameOperandBinding(const GeA1NormalizedOperand& left, const GeA1NormalizedOperand& right,
                        std::string_view leftEntity, std::string_view rightEntity,
                        const std::unordered_map<std::string, std::size_t>& leftDefinitions,
                        const std::unordered_map<std::string, std::size_t>& rightDefinitions)
    -> bool {
    if (left.role != right.role || left.type != right.type || left.constantMs != right.constantMs)
        return false;
    return detail::sameReferenceBinding(left.role, left.reference, right.reference, leftEntity,
                                        rightEntity, leftDefinitions, rightDefinitions);
}

auto sameValueSource(const std::optional<GeA1ValueSource>& left,
                     const std::optional<GeA1ValueSource>& right, std::string_view leftEntity,
                     std::string_view rightEntity,
                     const std::unordered_map<std::string, std::size_t>& leftDefinitions,
                     const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool {
    if (left.has_value() != right.has_value())
        return false;
    if (!left)
        return true;
    if (left->kind != right->kind || left->type != right->type ||
        left->constantValue != right->constantValue || left->label != right->label)
        return false;
    if (left->kind == GeA1ValueSourceKind::result)
        return detail::sameReferenceBinding("payload", left->resultId, right->resultId, leftEntity,
                                            rightEntity, leftDefinitions, rightDefinitions);
    return left->resultId.empty() && right->resultId.empty();
}

auto sameTimeSource(const std::optional<GeA1TimeSource>& left,
                    const std::optional<GeA1TimeSource>& right, std::string_view leftEntity,
                    std::string_view rightEntity,
                    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
                    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool {
    if (left.has_value() != right.has_value())
        return false;
    if (!left)
        return true;
    if (left->kind != right->kind || left->explicitMs != right->explicitMs)
        return false;
    if (left->kind == GeA1TimeSourceKind::inputTime || left->kind == GeA1TimeSourceKind::resultTime)
        return detail::sameReferenceBinding("time", left->reference, right->reference, leftEntity,
                                            rightEntity, leftDefinitions, rightDefinitions);
    return left->reference.empty() && right->reference.empty();
}

auto valueAction(const GeA1NormalizedAction& action) -> bool {
    return !action.resultId.empty() || !action.operands.empty() || !action.matchedValueId.empty() ||
           !action.matchBranches.empty() || action.valueSource.has_value() ||
           action.logicalTimeSource.has_value() || action.readMode.has_value() ||
           action.eventType.has_value() || action.maxObservations != 0 ||
           action.maxOutOfOrder != 0 || action.confirmationLagMs != 0 ||
           !action.coveragePremises.empty() || action.resultMinimumTimeMs.has_value() ||
           action.resultMaximumTimeMs.has_value() || action.resultMinimumDurationMs.has_value() ||
           action.resultMaximumDurationMs.has_value() ||
           action.earliestCandidateTimeMs.has_value() || !action.earliestCoverage.empty() ||
           action.resultCanBeFound.has_value();
}

auto sameNamedInlineValueAction(
    const GeA1NormalizedAction& left, const GeA1NormalizedAction& right,
    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool {
    if (left.blockId != right.blockId || left.entityIdentity != right.entityIdentity ||
        left.operationId != right.operationId || left.ruleId != right.ruleId ||
        left.expansionOrdinal != right.expansionOrdinal || left.kind != right.kind ||
        left.semanticId != right.semanticId || left.logicalTimeMs != right.logicalTimeMs ||
        left.type != right.type || left.shape != right.shape || left.startMs != right.startMs ||
        left.endMs != right.endMs || left.publicationOrdinal != right.publicationOrdinal ||
        left.definitionSource != right.definitionSource || left.comparison != right.comparison ||
        left.threshold != right.threshold || left.targetTimeMs != right.targetTimeMs ||
        !sameQueryMetadata(left, right) || left.resultId.empty() != right.resultId.empty() ||
        left.matchedValueId.empty() != right.matchedValueId.empty() ||
        left.operands.size() != right.operands.size() ||
        !detail::sameNamedInlineMatchBranches(left.matchBranches, right.matchBranches,
                                              left.entityIdentity, right.entityIdentity,
                                              leftDefinitions, rightDefinitions))
        return false;
    if ((left.kind == "state.read" || left.kind == "state.write") &&
        left.instructionId != right.instructionId)
        return false;
    if ((left.kind == "fact.commit" || left.kind == "feedback.emit") &&
        (left.instructionId != right.instructionId || left.factId != right.factId))
        return false;
    if (!sameValueSource(left.valueSource, right.valueSource, left.entityIdentity,
                         right.entityIdentity, leftDefinitions, rightDefinitions) ||
        !sameTimeSource(left.logicalTimeSource, right.logicalTimeSource, left.entityIdentity,
                        right.entityIdentity, leftDefinitions, rightDefinitions))
        return false;
    for (std::size_t index = 0; index < left.operands.size(); ++index) {
        if (!sameOperandBinding(left.operands[index], right.operands[index], left.entityIdentity,
                                right.entityIdentity, leftDefinitions, rightDefinitions))
            return false;
    }
    if (!left.matchedValueId.empty() &&
        !detail::sameReferenceBinding("value", left.matchedValueId, right.matchedValueId,
                                      left.entityIdentity, right.entityIdentity, leftDefinitions,
                                      rightDefinitions))
        return false;
    return true;
}

struct FactClosure final {
    bool valid{true};
    std::unordered_map<std::string, std::size_t> owners;
    std::vector<std::optional<std::size_t>> feedbackOwners;
};

auto collectFactClosure(const std::vector<const GeA1NormalizedAction*>& actions) -> FactClosure {
    FactClosure closure;
    closure.feedbackOwners.resize(actions.size());
    for (std::size_t index = 0; index < actions.size(); ++index) {
        const auto& action = *actions[index];
        if (action.kind != "fact.commit")
            continue;
        if (action.factId.empty() || !closure.owners.emplace(action.factId, index).second)
            closure.valid = false;
    }
    for (std::size_t index = 0; index < actions.size(); ++index) {
        const auto& action = *actions[index];
        if (action.kind != "feedback.emit")
            continue;
        const auto owner = closure.owners.find(action.factId);
        if (owner == closure.owners.end()) {
            closure.valid = false;
            continue;
        }
        if (actions[owner->second]->entityIdentity != action.entityIdentity)
            closure.valid = false;
        closure.feedbackOwners[index] = owner->second;
    }
    return closure;
}

auto sameDirectCxtTrace(const std::vector<const GeA1NormalizedAction*>& left,
                        const std::vector<const GeA1NormalizedAction*>& right,
                        const FactClosure& leftFacts, const FactClosure& rightFacts) -> bool {
    if (left.size() != right.size() || !leftFacts.valid || !rightFacts.valid ||
        leftFacts.feedbackOwners.size() != rightFacts.feedbackOwners.size())
        return false;
    std::unordered_map<std::string, std::size_t> leftDefinitions;
    std::unordered_map<std::string, std::size_t> rightDefinitions;
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (!left[index]->resultId.empty() &&
            !leftDefinitions
                 .emplace(detail::valueKey(left[index]->entityIdentity, left[index]->resultId),
                          index)
                 .second)
            return false;
        if (!right[index]->resultId.empty() &&
            !rightDefinitions
                 .emplace(detail::valueKey(right[index]->entityIdentity, right[index]->resultId),
                          index)
                 .second)
            return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (leftFacts.feedbackOwners[index] != rightFacts.feedbackOwners[index])
            return false;
        const auto& a = *left[index];
        const auto& b = *right[index];
        if (!sameDirectCxtAction(a, b) || a.resultId.empty() != b.resultId.empty() ||
            a.operands.size() != b.operands.size() ||
            a.matchedValueId.empty() != b.matchedValueId.empty() ||
            !sameValueSource(a.valueSource, b.valueSource, a.entityIdentity, b.entityIdentity,
                             leftDefinitions, rightDefinitions) ||
            !sameTimeSource(a.logicalTimeSource, b.logicalTimeSource, a.entityIdentity,
                            b.entityIdentity, leftDefinitions, rightDefinitions))
            return false;
        for (std::size_t operand = 0; operand < a.operands.size(); ++operand) {
            if (!sameOperandBinding(a.operands[operand], b.operands[operand], a.entityIdentity,
                                    b.entityIdentity, leftDefinitions, rightDefinitions))
                return false;
        }
        if (!a.matchedValueId.empty() &&
            !detail::sameReferenceBinding("value", a.matchedValueId, b.matchedValueId,
                                          a.entityIdentity, b.entityIdentity, leftDefinitions,
                                          rightDefinitions))
            return false;
        if (!detail::sameDirectCxtMatchBranches(a.matchBranches, b.matchBranches, a.entityIdentity,
                                                b.entityIdentity, leftDefinitions,
                                                rightDefinitions))
            return false;
    }
    return true;
}

auto actionMismatchAspect(const GeA1NormalizedAction& left, const GeA1NormalizedAction& right)
    -> std::string_view {
    if ((left.kind == "state.read" || left.kind == "state.write") &&
        left.semanticId != right.semanticId)
        return "state_identity";
    if (left.eventType != right.eventType)
        return "event_type";
    if (left.threshold != right.threshold || left.comparison != right.comparison)
        return "threshold";
    if (left.targetTimeMs != right.targetTimeMs)
        return "target";
    if (left.resultMinimumTimeMs != right.resultMinimumTimeMs ||
        left.resultMaximumTimeMs != right.resultMaximumTimeMs ||
        left.resultMinimumDurationMs != right.resultMinimumDurationMs ||
        left.resultMaximumDurationMs != right.resultMaximumDurationMs ||
        left.resultCanBeFound != right.resultCanBeFound)
        return "result_range";
    if (left.maxObservations != right.maxObservations ||
        left.maxOutOfOrder != right.maxOutOfOrder ||
        left.confirmationLagMs != right.confirmationLagMs ||
        left.coveragePremises != right.coveragePremises ||
        left.earliestCandidateTimeMs != right.earliestCandidateTimeMs ||
        left.earliestCoverage != right.earliestCoverage)
        return "query_coverage";
    if (left.readMode != right.readMode)
        return "read_mode";
    if (left.shape != right.shape || left.startMs != right.startMs || left.endMs != right.endMs)
        return "query_range";
    if (left.valueSource != right.valueSource)
        return "payload_source";
    if (left.logicalTimeSource != right.logicalTimeSource)
        return "time_source";
    if ((left.kind == "state.read" || left.kind == "state.write") &&
        left.instructionId != right.instructionId)
        return "state_identity";
    if (left.kind == "feedback.emit" &&
        (left.instructionId != right.instructionId || left.factId != right.factId))
        return "feedback_identity";
    if (left.kind == "fact.commit" &&
        (left.instructionId != right.instructionId || left.factId != right.factId))
        return "fact_identity";
    if (left.operands != right.operands || left.matchedValueId != right.matchedValueId)
        return "value_reference";
    if (left.matchBranches != right.matchBranches)
        return "match_branch";
    if (left.resultId != right.resultId)
        return "value_definition";
    return "semantic_trace";
}

} // namespace

auto diffDirectAndCxt(const PreparedGeA1Plan& plan) -> core::Result<GeA1DiffResult> try {
    GeA1DiffResult result;
    const auto& summary = plan.summary();
    std::vector<const GeA1NormalizedAction*> directActions;
    std::vector<const GeA1NormalizedAction*> cxtActions;
    std::unordered_set<std::string> directIdentities;
    std::unordered_set<std::string> cxtIdentities;
    for (const auto& action : summary.semanticTrace) {
        if (action.entityIdentity.starts_with("direct:")) {
            directActions.push_back(&action);
            directIdentities.insert(action.entityIdentity);
        } else if (action.entityIdentity.starts_with("cxt:")) {
            cxtActions.push_back(&action);
            cxtIdentities.insert(action.entityIdentity);
        }
    }
    if (directActions.empty() || cxtActions.empty()) {
        result.mismatches.push_back(GeA1DiffMismatch{
            "binding", std::to_string(directActions.size()), std::to_string(cxtActions.size())});
    }
    bool disjointIdentities = !directIdentities.empty() && !cxtIdentities.empty();
    for (const auto& identity : directIdentities) {
        if (cxtIdentities.contains(identity)) {
            disjointIdentities = false;
            result.mismatches.push_back(GeA1DiffMismatch{"identity", identity, identity});
        }
    }

    std::unordered_set<std::string> stateScopeKeys;
    std::unordered_map<std::string, std::unordered_set<GeA1EntityKind>> slotKinds;
    std::unordered_map<std::string, std::string> stateSlots;
    bool scopesDistinct = true;
    for (const auto& scope : summary.stateScopes) {
        const auto key = scope.entityIdentity + "/" + scope.slot;
        if (!stateScopeKeys.insert(key).second) {
            scopesDistinct = false;
            result.mismatches.push_back(GeA1DiffMismatch{"state_scope", key, key});
        }
        slotKinds[scope.slot].insert(scope.entityKind);
        stateSlots.emplace(scope.entityIdentity + "\n" + scope.stateId, scope.slot);
    }
    bool sharedSlotHasBothKinds = false;
    for (const auto& [slot, kinds] : slotKinds) {
        (void)slot;
        if (kinds.contains(GeA1EntityKind::direct) && kinds.contains(GeA1EntityKind::cxt))
            sharedSlotHasBothKinds = true;
    }
    result.stateIsolationVerified = scopesDistinct && sharedSlotHasBothKinds;
    if (!result.stateIsolationVerified) {
        result.mismatches.push_back(
            GeA1DiffMismatch{"state_isolation", scopesDistinct ? "no_shared_slot" : "duplicate",
                             sharedSlotHasBothKinds ? "shared_slot" : "no_shared_slot"});
    }

    const auto stateBindingsValid = [&](const std::vector<const GeA1NormalizedAction*>& actions) {
        for (const auto* action : actions) {
            if (action->kind != "state.read" && action->kind != "state.write")
                continue;
            const auto state =
                stateSlots.find(action->entityIdentity + "\n" + action->instructionId);
            if (state == stateSlots.end() || state->second != action->semanticId)
                return false;
        }
        return true;
    };
    const bool statesAligned = stateBindingsValid(directActions) && stateBindingsValid(cxtActions);

    const auto leftFacts = collectFactClosure(directActions);
    const auto rightFacts = collectFactClosure(cxtActions);
    bool feedbackAligned = leftFacts.feedbackOwners.size() == rightFacts.feedbackOwners.size();
    for (std::size_t index = 0; feedbackAligned && index < leftFacts.feedbackOwners.size(); ++index)
        feedbackAligned = leftFacts.feedbackOwners[index] == rightFacts.feedbackOwners[index];

    std::unordered_map<std::string, std::size_t> leftDefinitions;
    std::unordered_map<std::string, std::size_t> rightDefinitions;
    bool definitionsValid = directActions.size() == cxtActions.size();
    for (std::size_t index = 0; definitionsValid && index < directActions.size(); ++index) {
        const auto& left = *directActions[index];
        const auto& right = *cxtActions[index];
        if (left.resultId.empty() != right.resultId.empty())
            definitionsValid = false;
        if (!left.resultId.empty() &&
            !leftDefinitions.emplace(detail::valueKey(left.entityIdentity, left.resultId), index)
                 .second)
            definitionsValid = false;
        if (!right.resultId.empty() &&
            !rightDefinitions.emplace(detail::valueKey(right.entityIdentity, right.resultId), index)
                 .second)
            definitionsValid = false;
    }

    bool referencesAligned = definitionsValid;
    for (std::size_t index = 0;
         referencesAligned && index < directActions.size() && index < cxtActions.size(); ++index) {
        const auto& left = *directActions[index];
        const auto& right = *cxtActions[index];
        if (left.operands.size() != right.operands.size() ||
            left.matchedValueId.empty() != right.matchedValueId.empty() ||
            !sameValueSource(left.valueSource, right.valueSource, left.entityIdentity,
                             right.entityIdentity, leftDefinitions, rightDefinitions) ||
            !sameTimeSource(left.logicalTimeSource, right.logicalTimeSource, left.entityIdentity,
                            right.entityIdentity, leftDefinitions, rightDefinitions))
            referencesAligned = false;
        for (std::size_t operand = 0; referencesAligned && operand < left.operands.size();
             ++operand)
            referencesAligned = sameOperandBinding(left.operands[operand], right.operands[operand],
                                                   left.entityIdentity, right.entityIdentity,
                                                   leftDefinitions, rightDefinitions);
        if (referencesAligned && !left.matchedValueId.empty())
            referencesAligned = detail::sameReferenceBinding(
                "value", left.matchedValueId, right.matchedValueId, left.entityIdentity,
                right.entityIdentity, leftDefinitions, rightDefinitions);
    }

    const bool normalizedTraceAligned =
        directActions.size() == cxtActions.size() &&
        sameDirectCxtTrace(directActions, cxtActions, leftFacts, rightFacts);
    const bool publicationOrderAligned = detail::directCxtPublicationOrderAligned(summary);
    result.identityDistinctionVerified = disjointIdentities && statesAligned && leftFacts.valid &&
                                         rightFacts.valid && feedbackAligned && definitionsValid &&
                                         referencesAligned && normalizedTraceAligned &&
                                         publicationOrderAligned;

    if (directActions.size() != cxtActions.size()) {
        result.mismatches.push_back(GeA1DiffMismatch{"semantic_trace.size",
                                                     std::to_string(directActions.size()),
                                                     std::to_string(cxtActions.size())});
    } else if (!normalizedTraceAligned) {
        std::string aspect{"value_reference"};
        std::string leftDescription{"direct"};
        std::string rightDescription{"cxt"};
        if (!leftFacts.valid || !rightFacts.valid) {
            aspect = "fact_identity";
        } else if (!feedbackAligned) {
            aspect = "feedback_identity";
            for (std::size_t index = 0; index < leftFacts.feedbackOwners.size(); ++index) {
                if (leftFacts.feedbackOwners[index] == rightFacts.feedbackOwners[index])
                    continue;
                leftDescription = describeAction(*directActions[index]);
                rightDescription = describeAction(*cxtActions[index]);
                break;
            }
        } else if (!statesAligned) {
            aspect = "state_identity";
        } else {
            for (std::size_t index = 0; index < directActions.size(); ++index) {
                const auto& left = *directActions[index];
                const auto& right = *cxtActions[index];
                if (!sameDirectCxtAction(left, right)) {
                    aspect = std::string{actionMismatchAspect(left, right)};
                    leftDescription = describeAction(left);
                    rightDescription = describeAction(right);
                    break;
                }
                if (!sameValueSource(left.valueSource, right.valueSource, left.entityIdentity,
                                     right.entityIdentity, leftDefinitions, rightDefinitions)) {
                    aspect = "payload_source";
                    leftDescription = describeAction(left);
                    rightDescription = describeAction(right);
                    break;
                }
                if (!sameTimeSource(left.logicalTimeSource, right.logicalTimeSource,
                                    left.entityIdentity, right.entityIdentity, leftDefinitions,
                                    rightDefinitions)) {
                    aspect = "time_source";
                    leftDescription = describeAction(left);
                    rightDescription = describeAction(right);
                    break;
                }
                bool sameOperands = left.operands.size() == right.operands.size();
                for (std::size_t operand = 0; sameOperands && operand < left.operands.size();
                     ++operand)
                    sameOperands = sameOperandBinding(
                        left.operands[operand], right.operands[operand], left.entityIdentity,
                        right.entityIdentity, leftDefinitions, rightDefinitions);
                if (!sameOperands ||
                    (!left.matchedValueId.empty() &&
                     !detail::sameReferenceBinding(
                         "value", left.matchedValueId, right.matchedValueId, left.entityIdentity,
                         right.entityIdentity, leftDefinitions, rightDefinitions))) {
                    aspect = "value_reference";
                    leftDescription = describeAction(left);
                    rightDescription = describeAction(right);
                    break;
                }
                if (!detail::sameDirectCxtMatchBranches(left.matchBranches, right.matchBranches,
                                                        left.entityIdentity, right.entityIdentity,
                                                        leftDefinitions, rightDefinitions)) {
                    aspect = "match_branch";
                    leftDescription = describeAction(left);
                    rightDescription = describeAction(right);
                    break;
                }
            }
        }
        result.mismatches.push_back(GeA1DiffMismatch{aspect, leftDescription, rightDescription});
    }
    if (!publicationOrderAligned) {
        result.mismatches.push_back(GeA1DiffMismatch{"publication_order",
                                                     "interleaved direct/CXT side effects",
                                                     "matched per-block offsets"});
    }
    result.equivalent = result.mismatches.empty() && result.identityDistinctionVerified &&
                        result.stateIsolationVerified;
    return result;
} catch (const std::exception&) {
    return core::unexpected(detail::diffFailure(
        "/diff/direct-cxt", "the candidate direct/CXT differential could not complete"));
} catch (...) {
    return core::unexpected(detail::diffFailure(
        "/diff/direct-cxt", "the candidate direct/CXT differential failed at its boundary"));
}

auto diffNamedAndInline(const PreparedGeA1Plan& named, const PreparedGeA1Plan& inlinePlan)
    -> core::Result<GeA1DiffResult> try {
    GeA1DiffResult result;
    const auto& left = named.summary();
    const auto& right = inlinePlan.summary();
    bool identitiesMatch = true;

    if (left.semanticTrace.size() != right.semanticTrace.size()) {
        identitiesMatch = false;
        result.mismatches.push_back(GeA1DiffMismatch{"semantic_trace.size",
                                                     std::to_string(left.semanticTrace.size()),
                                                     std::to_string(right.semanticTrace.size())});
    } else {
        std::unordered_map<std::string, std::size_t> leftDefinitions;
        std::unordered_map<std::string, std::size_t> rightDefinitions;
        bool uniqueDefinitions{true};
        for (std::size_t index = 0; index < left.semanticTrace.size(); ++index) {
            const auto& a = left.semanticTrace[index];
            const auto& b = right.semanticTrace[index];
            if (!a.resultId.empty() &&
                !leftDefinitions.emplace(detail::valueKey(a.entityIdentity, a.resultId), index)
                     .second)
                uniqueDefinitions = false;
            if (!b.resultId.empty() &&
                !rightDefinitions.emplace(detail::valueKey(b.entityIdentity, b.resultId), index)
                     .second)
                uniqueDefinitions = false;
        }
        if (!uniqueDefinitions) {
            identitiesMatch = false;
            result.mismatches.push_back(
                GeA1DiffMismatch{"semantic_trace", "duplicate result definition", "invalid"});
        }
        for (std::size_t index = 0; index < left.semanticTrace.size(); ++index) {
            const auto& a = left.semanticTrace[index];
            const auto& b = right.semanticTrace[index];
            if (a.resultId.empty() != b.resultId.empty())
                identitiesMatch = false;
            if ((a.kind == "state.read" || a.kind == "state.write") &&
                a.instructionId != b.instructionId)
                identitiesMatch = false;
            if ((a.kind == "fact.commit" || a.kind == "feedback.emit") &&
                (a.instructionId != b.instructionId || a.factId != b.factId))
                identitiesMatch = false;
            if (a.operands.size() != b.operands.size())
                identitiesMatch = false;
            for (std::size_t operand = 0;
                 operand < a.operands.size() && operand < b.operands.size(); ++operand)
                identitiesMatch =
                    identitiesMatch &&
                    sameOperandBinding(a.operands[operand], b.operands[operand], a.entityIdentity,
                                       b.entityIdentity, leftDefinitions, rightDefinitions);
            if (a.matchedValueId.empty() != b.matchedValueId.empty())
                identitiesMatch = false;
            if (!a.matchedValueId.empty())
                identitiesMatch = identitiesMatch &&
                                  detail::sameReferenceBinding(
                                      "value", a.matchedValueId, b.matchedValueId, a.entityIdentity,
                                      b.entityIdentity, leftDefinitions, rightDefinitions);
            identitiesMatch =
                identitiesMatch &&
                sameValueSource(a.valueSource, b.valueSource, a.entityIdentity, b.entityIdentity,
                                leftDefinitions, rightDefinitions) &&
                sameTimeSource(a.logicalTimeSource, b.logicalTimeSource, a.entityIdentity,
                               b.entityIdentity, leftDefinitions, rightDefinitions);
            const bool leftValue = valueAction(a);
            const bool rightValue = valueAction(b);
            const bool same =
                uniqueDefinitions && leftValue == rightValue &&
                (leftValue ? sameNamedInlineValueAction(a, b, leftDefinitions, rightDefinitions)
                           : sameNamedInlineAction(a, b));
            if (same)
                continue;
            const bool publication = a.kind == "fact.commit" || a.kind == "feedback.emit" ||
                                     b.kind == "fact.commit" || b.kind == "feedback.emit";
            const bool sameCore = a.blockId == b.blockId && a.entityIdentity == b.entityIdentity &&
                                  a.kind == b.kind && a.semanticId == b.semanticId &&
                                  a.logicalTimeMs == b.logicalTimeMs && a.type == b.type &&
                                  a.readMode == b.readMode && a.eventType == b.eventType &&
                                  a.shape == b.shape && a.startMs == b.startMs &&
                                  a.endMs == b.endMs;
            const bool sameIdentity = a.instructionId == b.instructionId && a.factId == b.factId;
            const bool sameOrdinal = a.publicationOrdinal == b.publicationOrdinal;
            const std::string_view aspect =
                !sameCore ? actionMismatchAspect(a, b)
                          : (!sameIdentity && publication
                                 ? std::string_view{"fact_identity"}
                                 : (!sameOrdinal ? std::string_view{"publication_order"}
                                                 : actionMismatchAspect(a, b)));
            result.mismatches.push_back(
                GeA1DiffMismatch{std::string{aspect}, describeAction(a), describeAction(b)});
            break;
        }
    }

    if (left.entryBlockId != right.entryBlockId) {
        result.mismatches.push_back(
            GeA1DiffMismatch{"branch_reconnection", left.entryBlockId, right.entryBlockId});
    }
    std::unordered_map<std::string, const GeA1NormalizedBlock*> rightBlocks;
    for (const auto& block : right.controlFlow) {
        if (block.id.empty() || !rightBlocks.emplace(block.id, &block).second) {
            return core::unexpected(detail::diffFailure(
                "/diff/controlFlow",
                "the prepared control-flow summary contains a duplicate block"));
        }
    }
    if (left.controlFlow.size() != right.controlFlow.size()) {
        result.mismatches.push_back(GeA1DiffMismatch{"branch_reconnection",
                                                     std::to_string(left.controlFlow.size()),
                                                     std::to_string(right.controlFlow.size())});
    }
    for (const auto& block : left.controlFlow) {
        const auto other = rightBlocks.find(block.id);
        if (other == rightBlocks.end() || !sameBranchMapping(block, *other->second)) {
            result.mismatches.push_back(
                GeA1DiffMismatch{"branch_reconnection", block.id,
                                 other == rightBlocks.end() ? "<missing>" : other->first});
            break;
        }
    }

    std::unordered_map<std::string, std::size_t> interner;
    std::size_t nextSignature{0};
    auto leftPublicationOrder = detail::publicationOrderSignature(left, interner, nextSignature);
    if (!leftPublicationOrder)
        return core::unexpected(std::move(leftPublicationOrder.error()));
    auto rightPublicationOrder = detail::publicationOrderSignature(right, interner, nextSignature);
    if (!rightPublicationOrder)
        return core::unexpected(std::move(rightPublicationOrder.error()));
    if (*leftPublicationOrder != *rightPublicationOrder) {
        result.mismatches.push_back(GeA1DiffMismatch{"publication_order",
                                                     std::to_string(*leftPublicationOrder),
                                                     std::to_string(*rightPublicationOrder)});
    }

    bool sameScopes = left.stateScopes.size() == right.stateScopes.size();
    for (std::size_t index = 0; sameScopes && index < left.stateScopes.size(); ++index) {
        const auto& a = left.stateScopes[index];
        const auto& b = right.stateScopes[index];
        sameScopes = a.entityIdentity == b.entityIdentity && a.entityKind == b.entityKind &&
                     a.entityId == b.entityId && a.stateId == b.stateId && a.slot == b.slot;
    }
    if (!sameScopes) {
        result.mismatches.push_back(GeA1DiffMismatch{"state_scopes",
                                                     std::to_string(left.stateScopes.size()),
                                                     std::to_string(right.stateScopes.size())});
    }
    result.stateIsolationVerified = sameScopes;

    bool samePremises = left.premises.size() == right.premises.size();
    for (std::size_t index = 0; samePremises && index < left.premises.size(); ++index) {
        const auto& a = left.premises[index];
        const auto& b = right.premises[index];
        samePremises = a.key == b.key && a.requiredValue == b.requiredValue &&
                       a.targetValue == b.targetValue && a.source == b.source;
    }
    if (!samePremises) {
        result.mismatches.push_back(GeA1DiffMismatch{"external_premises",
                                                     std::to_string(left.premises.size()),
                                                     std::to_string(right.premises.size())});
    }
    result.identityDistinctionVerified = identitiesMatch && sameScopes;
    result.equivalent = result.mismatches.empty() && identitiesMatch && !left.semanticTrace.empty();
    return result;
} catch (const std::exception&) {
    return core::unexpected(detail::diffFailure(
        "/diff/named-inline", "the candidate named/inline differential could not complete"));
} catch (...) {
    return core::unexpected(detail::diffFailure(
        "/diff/named-inline", "the candidate named/inline differential failed at its boundary"));
}

} // namespace cuexis::judgement::ge_a1
