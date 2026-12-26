#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

namespace cuexis::judgement::ge_a1::detail {

auto validatePlan(const GeA1Plan& plan, const GeA1TargetConfiguration& target)
    -> core::Result<GeA1ValidationContext> {
    if (auto versions = validateVersions(plan.versions, false, "/versions"); !versions)
        return core::unexpected(std::move(versions.error()));
    if (auto versions = validateVersions(target.versions, true, "/target/versions"); !versions)
        return core::unexpected(std::move(versions.error()));
    if (auto targetShape = validateTargetShape(target); !targetShape)
        return core::unexpected(std::move(targetShape.error()));
    if (plan.identity.empty()) {
        return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation, "/identity",
                                          "the plan identity must be nonempty"));
    }
    if (!known(plan.scoringMode)) {
        return core::unexpected(planError("gea1.plan.score.forbidden", kCapabilityDisabled,
                                          "/scoringMode",
                                          "the GE-A1 candidate model supports only unscored "
                                          "plans"));
    }

    std::unordered_map<std::string, const GeA1Entity*> entities;
    std::unordered_map<std::string, std::string> entityIdentities;
    std::unordered_set<std::string> entityIdentitySet;
    for (const auto& entity : plan.body.entities) {
        if (entity.id.empty() ||
            entity.kind != GeA1EntityKind::direct && entity.kind != GeA1EntityKind::cxt) {
            return core::unexpected(
                planError("gea1.plan.duplicate_id", kInvalidRelation, "/body/entities",
                          "an entity declaration needs a nonempty id and a known binding kind"));
        }
        if (entity.kind == GeA1EntityKind::direct &&
            (!entity.cxtSchema.empty() || !entity.cxtInstance.empty())) {
            return core::unexpected(
                planError("gea1.plan.duplicate_id", kInvalidRelation, "/body/entities/" + entity.id,
                          "a direct entity cannot carry CXT schema or instance identity"));
        }
        if (entity.kind == GeA1EntityKind::cxt &&
            (entity.cxtSchema.empty() || entity.cxtInstance.empty())) {
            return core::unexpected(
                planError("gea1.plan.duplicate_id", kInvalidRelation, "/body/entities/" + entity.id,
                          "a CXT entity needs both schema and instance identity"));
        }
        const auto identity = entityIdentity(entity);
        if (!entities.emplace(entity.id, &entity).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/entities/" + entity.id,
                                              "two entities declare the same id"));
        }
        if (!entityIdentitySet.insert(identity).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/entities/" + entity.id,
                                              "two entities resolve to the same stable identity"));
        }
        entityIdentities.emplace(entity.id, identity);
    }

    std::unordered_map<std::string, const GeA1InputPort*> ports;
    for (const auto& port : plan.body.ports) {
        if (port.id.empty() || !known(port.type) || port.externalPremiseKey.empty()) {
            return core::unexpected(
                planError("gea1.plan.type.unknown", kInvalidRelation, "/body/ports/" + port.id,
                          "a port needs an id, known value type and external premise key"));
        }
        if (!ports.emplace(port.id, &port).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/ports/" + port.id,
                                              "two ports declare the same id"));
        }
    }

    std::unordered_map<std::string, const GeA1State*> states;
    std::unordered_set<std::string> stateScopes;
    for (const auto& state : plan.body.states) {
        if (state.id.empty() || state.slot.empty() || state.writerRuleId.empty() ||
            !known(state.type)) {
            return core::unexpected(
                planError("gea1.plan.state.missing", kInvalidRelation, "/body/states/" + state.id,
                          "a state declaration needs id, slot, writer rule and known type"));
        }
        if (!entities.contains(state.entityId)) {
            return core::unexpected(planError("gea1.plan.state.missing", kInvalidRelation,
                                              "/body/states/" + state.id,
                                              "the state names an unknown entity"));
        }
        if (!states.emplace(state.id, &state).second) {
            return core::unexpected(planError("gea1.plan.state.duplicate", kInvalidRelation,
                                              "/body/states/" + state.id,
                                              "two states declare the same id"));
        }
        const auto scope = entityIdentities.at(state.entityId) + "/" + state.slot;
        if (!stateScopes.insert(scope).second) {
            return core::unexpected(
                planError("gea1.plan.state.duplicate", kInvalidRelation, "/body/states/" + state.id,
                          "two states resolve to the same entity and state slot"));
        }
    }

    std::unordered_map<std::string, const GeA1Resource*> resources;
    for (const auto& resource : plan.body.resources) {
        if (resource.id.empty() || resource.capacity == 0 || resource.externalPremiseKey.empty()) {
            return core::unexpected(planError(
                "gea1.plan.resource.capacity", kInvalidRelation, "/body/resources/" + resource.id,
                "a resource needs an id, positive capacity and external premise key"));
        }
        if (!resources.emplace(resource.id, &resource).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/resources/" + resource.id,
                                              "two resources declare the same id"));
        }
    }

    auto predicates = collectPredicates(plan, entities);
    if (!predicates)
        return core::unexpected(std::move(predicates.error()));

    std::unordered_map<std::string, const GeA1NamedRule*> namedRules;
    std::unordered_set<std::string> operationIds;
    for (const auto& rule : plan.body.namedRules) {
        if (rule.id.empty() || !namedRules.emplace(rule.id, &rule).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/namedRules/" + rule.id,
                                              "a named rule needs a unique nonempty id"));
        }
        for (const auto& operation : rule.operations) {
            if (operation.id.empty() || !operationIds.insert(operation.id).second) {
                return core::unexpected(
                    planError("gea1.plan.duplicate_id", kInvalidRelation,
                              "/body/namedRules/" + rule.id + "/operations/" + operation.id,
                              "every operation needs a unique nonempty id"));
            }
        }
    }

    std::unordered_map<std::string, std::size_t> blockIndex;
    std::unordered_set<std::string> branchIds;
    for (std::size_t index = 0; index < plan.body.blocks.size(); ++index) {
        const auto& block = plan.body.blocks[index];
        if (block.id.empty() || !blockIndex.emplace(block.id, index).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/blocks/" + block.id,
                                              "a block needs a unique nonempty id"));
        }
        for (const auto& operation : block.operations) {
            if (operation.id.empty() || !operationIds.insert(operation.id).second) {
                return core::unexpected(
                    planError("gea1.plan.duplicate_id", kInvalidRelation,
                              "/body/blocks/" + block.id + "/operations/" + operation.id,
                              "every operation needs a unique nonempty id"));
            }
        }
    }
    if (!blockIndex.contains(plan.body.entryBlockId)) {
        return core::unexpected(planError("gea1.plan.entry.missing", kInvalidRelation,
                                          "/body/entryBlockId",
                                          "the execution body entry block is absent"));
    }
    for (const auto& block : plan.body.blocks) {
        for (const auto& branch : block.branches) {
            if (branch.id.empty() || !branchIds.insert(branch.id).second) {
                return core::unexpected(
                    planError("gea1.plan.duplicate_id", kInvalidRelation,
                              "/body/blocks/" + block.id + "/branches/" + branch.id,
                              "every branch edge needs a unique nonempty id"));
            }
            if (branch.terminal) {
                if (!branch.targetBlockId.empty()) {
                    return core::unexpected(
                        planError("gea1.plan.match.termination", kInvalidRelation,
                                  "/body/blocks/" + block.id + "/branches/" + branch.id,
                                  "a terminal branch cannot also name a successor block"));
                }
            } else if (!blockIndex.contains(branch.targetBlockId)) {
                return core::unexpected(
                    planError("gea1.plan.target.missing", kInvalidRelation,
                              "/body/blocks/" + block.id + "/branches/" + branch.id,
                              "a branch edge names a block outside the execution body"));
            }
        }
    }

    //  Named-call graph: every named rule, including one no branch calls, is checked for unknown
    //  callees and recursion. A cycle is never treated as a runtime loop. Explicit frames keep
    //  deep acyclic call chains independent of the host call stack.
    std::unordered_map<std::string, std::uint8_t> callColor;
    struct RuleVisitFrame final {
        const GeA1NamedRule* rule;
        std::size_t nextOperation;
    };
    for (const auto& rootRule : plan.body.namedRules) {
        if (callColor[rootRule.id] == 2)
            continue;
        std::vector<RuleVisitFrame> frames;
        frames.push_back(RuleVisitFrame{&rootRule, 0});
        callColor[rootRule.id] = 1;
        while (!frames.empty()) {
            auto& frame = frames.back();
            if (frame.nextOperation < frame.rule->operations.size()) {
                const auto& operation = frame.rule->operations[frame.nextOperation++];
                const auto* call = std::get_if<GeA1CallRule>(&operation.instruction);
                if (call == nullptr)
                    continue;
                const auto targetRule = namedRules.find(call->ruleId);
                if (call->ruleId.empty() || targetRule == namedRules.end()) {
                    return core::unexpected(operationError(
                        "gea1.plan.operation.unknown", kUnknownCapability,
                        "/body/namedRules/" + frame.rule->id + "/operations/" + operation.id,
                        "a named call targets an unknown rule", operation, {}, call->ruleId,
                        call->ruleId, "review.unknown_call"));
                }
                const auto color = callColor[targetRule->second->id];
                if (color == 1) {
                    return core::unexpected(operationError(
                        "gea1.plan.operation.recursion", kNonTerminatingSource,
                        "/body/namedRules/" + frame.rule->id + "/operations/" + operation.id,
                        "named calls form a recursion cycle", operation, "acyclic call graph",
                        "cycle"));
                }
                if (color == 0) {
                    callColor[targetRule->second->id] = 1;
                    frames.push_back(RuleVisitFrame{targetRule->second, 0});
                }
                continue;
            }
            callColor[frame.rule->id] = 2;
            frames.pop_back();
        }
    }

    //  CFG cycle and reachability checks. Every declared block must participate in the body; a
    //  branch that will not run in this local test is still traversed and counted. Explicit frames
    //  prevent deep acyclic graphs from depending on the host call stack.
    std::vector<std::uint8_t> blockColor(plan.body.blocks.size(), 0);
    struct BlockVisitFrame final {
        std::size_t index;
        std::size_t nextBranch;
    };
    std::vector<BlockVisitFrame> blockFrames;
    const auto entryIndex = blockIndex.at(plan.body.entryBlockId);
    blockFrames.push_back(BlockVisitFrame{entryIndex, 0});
    blockColor[entryIndex] = 1;
    while (!blockFrames.empty()) {
        auto& frame = blockFrames.back();
        const auto& block = plan.body.blocks[frame.index];
        if (frame.nextBranch < block.branches.size()) {
            const auto& branch = block.branches[frame.nextBranch++];
            if (branch.terminal)
                continue;
            const auto targetIndex = blockIndex.at(branch.targetBlockId);
            if (blockColor[targetIndex] == 1) {
                return core::unexpected(
                    planError("gea1.plan.control.cycle", kNonTerminatingSource,
                              "/body/blocks/" + block.id + "/branches/" + branch.id,
                              "the finite execution body contains a control-flow cycle"));
            }
            if (blockColor[targetIndex] == 0) {
                blockColor[targetIndex] = 1;
                blockFrames.push_back(BlockVisitFrame{targetIndex, 0});
            }
            continue;
        }
        blockColor[frame.index] = 2;
        blockFrames.pop_back();
    }
    for (std::size_t index = 0; index < plan.body.blocks.size(); ++index) {
        if (blockColor[index] == 0) {
            return core::unexpected(planError(
                "gea1.plan.control.unreachable", kInvalidRelation,
                "/body/blocks/" + plan.body.blocks[index].id,
                "an execution block is unreachable; prove it removed or retain it in the body"));
        }
    }

    std::unordered_set<std::string> writtenStates;
    std::unordered_set<std::string> factIds;
    std::unordered_set<std::string> feedbackIds;
    std::map<std::string, std::set<std::string>> resourceOccupants;
    std::map<std::string, std::uint64_t> premiseNeed;
    for (const auto& [resourceId, resource] : resources) {
        (void)resourceId;
        auto& needed = premiseNeed[resource->externalPremiseKey];
        needed = std::max(needed, resource->capacity);
    }

    const auto validateOperation = [&](const GeA1Operation& operation,
                                       const std::string& path) -> core::Result<void> {
        if (operation.id.empty() || operation.ruleId.empty()) {
            return core::unexpected(
                operationError("gea1.plan.duplicate_id", kInvalidRelation, path,
                               "an operation needs nonempty id and rule owner tokens", operation));
        }
        if (!operation.entityId.empty() && !entities.contains(operation.entityId)) {
            return core::unexpected(operationError(
                "gea1.plan.state.missing", kInvalidRelation, path,
                "an operation names an entity outside the execution body", operation));
        }
        if (!known(operation.resourceAccess)) {
            return core::unexpected(operationError("gea1.plan.type.unknown", kInvalidRelation, path,
                                                   "the resource access kind is not known",
                                                   operation));
        }
        if (operation.resourceAccess == GeA1ResourceAccess::occupy &&
            operation.resourceId.empty()) {
            return core::unexpected(
                operationError("gea1.plan.resource.missing", kInvalidRelation, path,
                               "an exclusive resource operation needs a declared resource",
                               operation, "nonempty resource id", "empty"));
        }
        if (!operation.resourceId.empty()) {
            const auto resource = resources.find(operation.resourceId);
            if (resource == resources.end()) {
                return core::unexpected(
                    operationError("gea1.plan.resource.missing", kInvalidRelation, path,
                                   "an operation requires an undeclared resource", operation, {},
                                   operation.resourceId));
            }
            if (operation.resourceAccess == GeA1ResourceAccess::occupy)
                resourceOccupants[operation.resourceId].insert(operation.ruleId);
        }

        return std::visit(
            Overloaded{
                [&](const GeA1ReadInput& read) -> core::Result<void> {
                    if (!known(read.type)) {
                        return core::unexpected(operationError(
                            "gea1.plan.type.unknown", kInvalidRelation, path,
                            "the input read names an unknown value type", operation));
                    }
                    const auto port = ports.find(read.portId);
                    if (port == ports.end()) {
                        return core::unexpected(
                            operationError("gea1.plan.type.port_missing", kInvalidRelation, path,
                                           "an input read names an undeclared logical port",
                                           operation, {}, read.portId));
                    }
                    if (read.type != port->second->type) {
                        return core::unexpected(operationError(
                            "gea1.plan.type.port", kInvalidRelation, path,
                            "an input read type differs from its port declaration", operation,
                            std::to_string(static_cast<unsigned>(port->second->type)),
                            std::to_string(static_cast<unsigned>(read.type))));
                    }
                    if (auto window =
                            validateWindow(operation, read.shape, read.startMs, read.endMs,
                                           operation.logicalTimeMs, false, path);
                        !window)
                        return core::unexpected(std::move(window.error()));
                    auto& needed = premiseNeed[port->second->externalPremiseKey];
                    needed = std::max(needed, read.maxObservations);
                    needed = std::max(needed, read.maxOutOfOrder);
                    needed = std::max(needed, read.confirmationLagMs);
                    return {};
                },
                [&](const GeA1ReadState& read) -> core::Result<void> {
                    if (!known(read.type)) {
                        return core::unexpected(operationError(
                            "gea1.plan.type.unknown", kInvalidRelation, path,
                            "the state read names an unknown value type", operation));
                    }
                    const auto state = states.find(read.stateId);
                    if (state == states.end()) {
                        return core::unexpected(operationError(
                            "gea1.plan.state.missing", kInvalidRelation, path,
                            "a state read names an undeclared state", operation, {}, read.stateId));
                    }
                    if (read.type != state->second->type) {
                        return core::unexpected(operationError(
                            "gea1.plan.state.type", kInvalidRelation, path,
                            "a state read type differs from its declaration", operation,
                            std::to_string(static_cast<unsigned>(state->second->type)),
                            std::to_string(static_cast<unsigned>(read.type))));
                    }
                    if (operation.entityId.empty() ||
                        operation.entityId != state->second->entityId) {
                        return core::unexpected(
                            operationError("gea1.plan.state.scope", kInvalidRelation, path,
                                           "a rule cannot read another entity's state scope",
                                           operation, state->second->entityId, operation.entityId));
                    }
                    if (auto window =
                            validateWindow(operation, read.shape, read.startMs, read.endMs,
                                           operation.logicalTimeMs, true, path);
                        !window)
                        return core::unexpected(std::move(window.error()));
                    if (auto timing =
                            validateStateReadTiming(operation, path, read, *state->second);
                        !timing)
                        return core::unexpected(std::move(timing.error()));
                    return {};
                },
                [&](const GeA1WriteState& write) -> core::Result<void> {
                    if (!known(write.type)) {
                        return core::unexpected(operationError(
                            "gea1.plan.type.unknown", kInvalidRelation, path,
                            "the state write names an unknown value type", operation));
                    }
                    const auto state = states.find(write.stateId);
                    if (state == states.end()) {
                        return core::unexpected(
                            operationError("gea1.plan.state.missing", kInvalidRelation, path,
                                           "a state write names an undeclared state", operation, {},
                                           write.stateId));
                    }
                    if (write.type != state->second->type) {
                        return core::unexpected(operationError(
                            "gea1.plan.state.type", kInvalidRelation, path,
                            "a state write type differs from its declaration", operation,
                            std::to_string(static_cast<unsigned>(state->second->type)),
                            std::to_string(static_cast<unsigned>(write.type))));
                    }
                    if (operation.entityId.empty() ||
                        operation.entityId != state->second->entityId) {
                        return core::unexpected(
                            operationError("gea1.plan.state.scope", kInvalidRelation, path,
                                           "a rule cannot write another entity's state scope",
                                           operation, state->second->entityId, operation.entityId));
                    }
                    if (operation.ruleId != state->second->writerRuleId) {
                        return core::unexpected(operationError(
                            "gea1.plan.state.multiple_writers", kInvalidRelation, path,
                            "a state has more than one writing rule", operation,
                            state->second->writerRuleId, operation.ruleId));
                    }
                    if (operation.logicalTimeMs != state->second->availableAtMs) {
                        return core::unexpected(operationError(
                            "gea1.plan.state.write_time", kInvalidRelation, path,
                            "a state write time differs from its declared decision time", operation,
                            std::to_string(state->second->availableAtMs),
                            std::to_string(operation.logicalTimeMs)));
                    }
                    if (auto valid =
                            validateStateWriteSources(operation, path, write, *state->second);
                        !valid)
                        return core::unexpected(std::move(valid.error()));
                    writtenStates.insert(state->second->id);
                    return {};
                },
                [&](const GeA1CommitFact& commit) -> core::Result<void> {
                    if (commit.factId.empty() || commit.semanticRole.empty() ||
                        !known(commit.kind) || !known(commit.payloadType)) {
                        return core::unexpected(operationError(
                            "gea1.plan.fact.missing", kInvalidRelation, path,
                            "a committed fact needs an id and known fact/type tokens", operation));
                    }
                    if (operation.entityId.empty()) {
                        return core::unexpected(
                            operationError("gea1.plan.state.scope", kInvalidRelation, path,
                                           "a committed fact needs an owning entity scope",
                                           operation, "nonempty entity id", "empty"));
                    }
                    if (!factIds.insert(commit.factId).second) {
                        return core::unexpected(
                            operationError("gea1.plan.fact.duplicate", kInvalidRelation, path,
                                           "two commits declare the same fact identity", operation,
                                           {}, commit.factId));
                    }
                    if (auto valid = validateCommitFactSources(operation, path, commit); !valid)
                        return core::unexpected(std::move(valid.error()));
                    return {};
                },
                [&](const GeA1EmitFeedback& feedback) -> core::Result<void> {
                    if (feedback.feedbackId.empty() || feedback.factId.empty() ||
                        feedback.semanticRole.empty()) {
                        return core::unexpected(operationError(
                            "gea1.plan.fact.missing", kInvalidRelation, path,
                            "feedback needs a nonempty feedback id and published fact id",
                            operation));
                    }
                    if (operation.entityId.empty()) {
                        return core::unexpected(
                            operationError("gea1.plan.state.scope", kInvalidRelation, path,
                                           "feedback needs an owning entity scope", operation,
                                           "nonempty entity id", "empty"));
                    }
                    if (!feedbackIds.insert(feedback.feedbackId).second) {
                        return core::unexpected(
                            operationError("gea1.plan.fact.duplicate", kInvalidRelation, path,
                                           "two feedback operations declare the same id", operation,
                                           {}, feedback.feedbackId));
                    }
                    return {};
                },
                [&](const GeA1ScoreUpdate&) -> core::Result<void> {
                    return core::unexpected(operationError(
                        "gea1.plan.score.forbidden", kCapabilityDisabled, path,
                        "the unscored GE-A1 candidate does not accept a scoring operation",
                        operation));
                },
                [&](const GeA1CallRule& call) -> core::Result<void> {
                    if (call.ruleId.empty() || !namedRules.contains(call.ruleId)) {
                        return core::unexpected(operationError(
                            "gea1.plan.operation.unknown", kUnknownCapability, path,
                            "a call operation names an unknown named rule", operation, {},
                            call.ruleId, call.ruleId, "review.unknown_call"));
                    }
                    if (operation.workUnits != 0) {
                        return core::unexpected(operationError(
                            "gea1.plan.operation.unsupported", kCapabilityDisabled, path,
                            "a transparent named call cannot hide work outside its inline body",
                            operation, "0", std::to_string(operation.workUnits),
                            "gea1.call.transparent", "inline expansion"));
                    }
                    return {};
                },
                [&](const GeA1UnsupportedOperation& unsupported) -> core::Result<void> {
                    if (knownUnsupportedOperation(unsupported.token)) {
                        return core::unexpected(operationError(
                            "gea1.plan.operation.unsupported", kCapabilityDisabled, path,
                            "the operation is known but outside the accepted candidate entry set",
                            operation, "supported finite operation", unsupported.token,
                            unsupported.token, "GE-B"));
                    }
                    return core::unexpected(operationError(
                        "gea1.plan.operation.unknown", kUnknownCapability, path,
                        "the operation token is not known", operation, {}, unsupported.token,
                        unsupported.token, "review.unknown_operation"));
                },
                [&](const GeA1Observe&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                },
                [&](const GeA1AtLeast&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                },
                [&](const GeA1Exactly&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                },
                [&](const GeA1EarliestTime&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                },
                [&](const GeA1Subtract&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                },
                [&](const GeA1Match&) -> core::Result<void> {
                    return validateFiniteInstruction(operation, ports, path);
                }},
            operation.instruction);
    };

    for (const auto& rule : plan.body.namedRules) {
        for (std::size_t index = 0; index < rule.operations.size(); ++index) {
            const auto& operation = rule.operations[index];
            const auto path =
                "/body/namedRules/" + rule.id + "/operations/" + std::to_string(index);
            if (auto valid = validateOperation(operation, path); !valid)
                return core::unexpected(std::move(valid.error()));
        }
    }
    for (const auto& block : plan.body.blocks) {
        for (std::size_t index = 0; index < block.operations.size(); ++index) {
            const auto& operation = block.operations[index];
            const auto path = "/body/blocks/" + block.id + "/operations/" + std::to_string(index);
            if (auto valid = validateOperation(operation, path); !valid)
                return core::unexpected(std::move(valid.error()));
        }
    }

    GeA1ValidationContext valueContext;
    valueContext.entities = entities;
    valueContext.entityIdentities = entityIdentities;
    valueContext.ports = ports;
    valueContext.states = states;
    valueContext.predicates = *predicates;
    valueContext.resources = resources;
    valueContext.namedRules = namedRules;
    valueContext.blockIndex = blockIndex;
    auto finiteValues =
        validateFiniteValues(plan, valueContext, target.maxExpansionOperations, premiseNeed);
    if (!finiteValues)
        return core::unexpected(std::move(finiteValues.error()));

    //  Every named rule retained in the delivery body must be reachable from a block. Unused
    //  rules cannot be silently excluded from worst-case accounting; removal belongs to the
    //  producer, after proving unreachability.
    std::unordered_set<std::string> usedNamedRules;
    std::vector<const GeA1NamedRule*> pendingRules;
    const auto markUsedRule = [&](const std::string& ruleId) {
        const auto rule = namedRules.find(ruleId);
        if (rule == namedRules.end())
            return;
        if (usedNamedRules.insert(ruleId).second)
            pendingRules.push_back(rule->second);
    };
    for (const auto& block : plan.body.blocks) {
        for (const auto& operation : block.operations) {
            if (const auto* call = std::get_if<GeA1CallRule>(&operation.instruction))
                markUsedRule(call->ruleId);
        }
    }
    while (!pendingRules.empty()) {
        const auto* rule = pendingRules.back();
        pendingRules.pop_back();
        for (const auto& operation : rule->operations) {
            if (const auto* call = std::get_if<GeA1CallRule>(&operation.instruction))
                markUsedRule(call->ruleId);
        }
    }
    for (const auto& rule : plan.body.namedRules) {
        if (!usedNamedRules.contains(rule.id)) {
            return core::unexpected(planError(
                "gea1.plan.control.unreachable", kInvalidRelation, "/body/namedRules/" + rule.id,
                "an uncalled named rule remains in the delivery body; remove it after proving "
                "unreachability or reach it from a block"));
        }
    }

    for (const auto& state : plan.body.states) {
        if (!writtenStates.contains(state.id)) {
            return core::unexpected(planError(
                "gea1.plan.state.unwritten", kInvalidRelation, "/body/states/" + state.id,
                "a declared state has no writing operation anywhere in the delivery body"));
        }
    }
    for (const auto& resource : plan.body.resources) {
        const auto owners = resourceOccupants.find(resource.id);
        const std::size_t ownersCount =
            owners == resourceOccupants.end() ? 0U : owners->second.size();
        if (ownersCount > resource.capacity) {
            return core::unexpected(planError(
                "gea1.plan.resource.capacity", kInvalidRelation, "/body/resources/" + resource.id,
                "exclusive resource claims exceed the declared resource capacity",
                std::to_string(resource.capacity), std::to_string(ownersCount)));
        }
    }
    for (const auto& port : plan.body.ports)
        premiseNeed.try_emplace(port.externalPremiseKey, 0U);

    std::vector<GeA1Requirement> computedRequirements;
    const auto addRequirement = [&](std::string_view kind, std::string_view id) {
        if (!id.empty())
            computedRequirements.push_back(GeA1Requirement{std::string{kind}, std::string{id}});
    };
    for (const auto& entity : plan.body.entities)
        addRequirement("entity", entityIdentities.at(entity.id));
    for (const auto& port : plan.body.ports)
        addRequirement("port", port.id);
    for (const auto& state : plan.body.states)
        addRequirement("state", state.id);
    for (const auto& predicate : plan.body.predicates)
        addRequirement("predicate", predicate.id);
    for (const auto& resource : plan.body.resources)
        addRequirement("resource", resource.id);
    for (const auto& rule : plan.body.namedRules) {
        addRequirement("rule", rule.id);
        for (const auto& operation : rule.operations)
            addRequirement("operation", operation.id);
    }
    for (const auto& block : plan.body.blocks) {
        addRequirement("block", block.id);
        for (const auto& branch : block.branches)
            addRequirement("branch", branch.id);
        for (const auto& operation : block.operations)
            addRequirement("operation", operation.id);
    }
    for (const auto& factId : factIds)
        addRequirement("fact", factId);
    for (const auto& [key, need] : premiseNeed) {
        (void)need;
        addRequirement("premise", key);
    }
    std::sort(computedRequirements.begin(), computedRequirements.end());
    computedRequirements.erase(
        std::unique(computedRequirements.begin(), computedRequirements.end()),
        computedRequirements.end());

    auto declaredRequirements = plan.evidence.requirements;
    std::sort(declaredRequirements.begin(), declaredRequirements.end());
    if (std::adjacent_find(declaredRequirements.begin(), declaredRequirements.end()) !=
        declaredRequirements.end()) {
        return core::unexpected(planError(
            "gea1.plan.evidence.requirement.mismatch", kIdentityClosureIncomplete,
            "/evidence/requirements", "the verification evidence repeats a requirement claim",
            "unique requirement set", "duplicate requirement", {}, {}, "requirement", "set"));
    }
    if (computedRequirements != declaredRequirements) {
        std::string expected;
        std::string actual;
        for (const auto& requirement : computedRequirements) {
            if (!std::binary_search(declaredRequirements.begin(), declaredRequirements.end(),
                                    requirement)) {
                expected = requirement.kind + ":" + requirement.id;
                actual = "<missing>";
                break;
            }
        }
        if (expected.empty()) {
            for (const auto& requirement : declaredRequirements) {
                if (!std::binary_search(computedRequirements.begin(), computedRequirements.end(),
                                        requirement)) {
                    expected = "<absent>";
                    actual = requirement.kind + ":" + requirement.id;
                    break;
                }
            }
        }
        return core::unexpected(planError(
            "gea1.plan.evidence.requirement.mismatch", kIdentityClosureIncomplete,
            "/evidence/requirements",
            "the verification evidence does not match the requirements recomputed from every "
            "execution branch",
            expected, actual));
    }

    std::unordered_map<std::string, const GeA1ExternalPremise*> evidencePremises;
    for (const auto& premise : plan.evidence.externalPremises) {
        if (premise.key.empty() || premise.unit.empty() || premise.source.empty()) {
            return core::unexpected(
                planError("gea1.plan.external_premise.invalid", kInvalidRelation,
                          "/evidence/externalPremises",
                          "an external premise needs key, unit and product source tokens"));
        }
        if (!evidencePremises.emplace(premise.key, &premise).second) {
            return core::unexpected(
                planError("gea1.plan.external_premise.duplicate", kInvalidRelation,
                          "/evidence/externalPremises/" + premise.key,
                          "the product declaration lists one external premise twice"));
        }
    }
    std::unordered_map<std::string, std::uint64_t> targetFacts;
    for (const auto& fact : target.facts) {
        if (fact.key.empty() || !targetFacts.emplace(fact.key, fact.value).second) {
            return core::unexpected(planError("gea1.plan.target.invalid", kInvalidRelation,
                                              "/target/facts/" + fact.key,
                                              "target facts need unique nonempty keys"));
        }
    }
    for (const auto& [key, needed] : premiseNeed) {
        if (!evidencePremises.contains(key)) {
            return core::unexpected(planError(
                "gea1.plan.external_premise.missing", kInvalidRelation,
                "/evidence/externalPremises/" + key,
                "the execution body depends on an external premise the product did not declare"));
        }
        const auto& premise = *evidencePremises.at(key);
        if (premise.requiredValue < needed) {
            return core::unexpected(planError(
                "gea1.plan.external_premise.claim_insufficient", kInvalidRelation,
                "/evidence/externalPremises/" + key,
                "the declared external premise is weaker than the body-derived requirement",
                std::to_string(needed), std::to_string(premise.requiredValue)));
        }
    }
    std::vector<GeA1PremiseAssessment> premiseAssessments;
    premiseAssessments.reserve(evidencePremises.size());
    for (const auto& premise : plan.evidence.externalPremises) {
        const auto targetFact = targetFacts.find(premise.key);
        if (targetFact == targetFacts.end()) {
            return core::unexpected(
                planError("gea1.plan.external_premise.target_missing", kUnknownCapability,
                          "/target/facts/" + premise.key,
                          "the target configuration cannot verify a declared external premise"));
        }
        if (targetFact->second < premise.requiredValue) {
            return core::unexpected(planError(
                "gea1.plan.external_premise.target_insufficient", kInvalidRelation,
                "/target/facts/" + premise.key,
                "the target configuration does not meet the declared external premise",
                std::to_string(premise.requiredValue), std::to_string(targetFact->second)));
        }
        premiseAssessments.push_back(GeA1PremiseAssessment{premise.key, premise.requiredValue,
                                                           targetFact->second, premise.source});
    }
    std::sort(premiseAssessments.begin(), premiseAssessments.end(),
              [](const auto& left, const auto& right) { return left.key < right.key; });

    GeA1ValidationContext context;
    context.entities = std::move(entities);
    context.entityIdentities = std::move(entityIdentities);
    context.ports = std::move(ports);
    context.states = std::move(states);
    context.predicates = std::move(*predicates);
    context.resources = std::move(resources);
    context.namedRules = std::move(namedRules);
    context.blockIndex = std::move(blockIndex);
    context.requirements = std::move(computedRequirements);
    context.premises = std::move(premiseAssessments);
    context.valueDefinitions = std::move(*finiteValues);
    context.expanded = std::move(valueContext.expanded);
    context.factCount = factIds.size();
    return context;
}

} // namespace cuexis::judgement::ge_a1::detail
