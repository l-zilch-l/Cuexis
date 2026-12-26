#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

auto buildSummary(const GeA1Plan& plan, const GeA1TargetConfiguration& target,
                  GeA1ValidationContext context) -> core::Result<GeA1PreflightSummary> {
    const auto& entities = context.entities;
    const auto& ports = context.ports;
    const auto& states = context.states;
    const auto& resources = context.resources;
    const auto& blockIndex = context.blockIndex;
    const auto& entityIdentities = context.entityIdentities;
    const auto factCount = context.factCount;
    auto& expanded = context.expanded;
    if (expanded.size() != plan.body.blocks.size()) {
        auto expandedPlan = expandFinitePlan(plan, context, target.maxExpansionOperations);
        if (!expandedPlan)
            return core::unexpected(std::move(expandedPlan.error()));
        expanded = std::move(*expandedPlan);
    }
    std::array<bool, kGeA1BudgetDimensionCount> limitSeen{};
    std::array<std::uint64_t, kGeA1BudgetDimensionCount> limitValues{};
    for (const auto& limit : target.limits) {
        const auto index = budgetIndex(limit.dimension);
        if (index >= kGeA1BudgetDimensionCount) {
            return core::unexpected(
                planError("gea1.plan.target.invalid", kInvalidRelation, "/target/limits",
                          "the target config names an unknown budget dimension"));
        }
        if (limitSeen[index]) {
            return core::unexpected(
                planError("gea1.plan.target.invalid", kInvalidRelation,
                          "/target/limits/" + std::string{budgetDimensionName(limit.dimension)},
                          "the target config lists one budget dimension twice"));
        }
        limitSeen[index] = true;
        limitValues[index] = limit.limit;
    }

    std::vector<std::optional<GeA1DerivedBounds>> memo(plan.body.blocks.size());
    const auto addOperationCost = [&](const GeA1Operation& operation, GeA1DerivedBounds& local,
                                      std::string_view path) -> core::Result<void> {
        const auto add = [&](GeA1BudgetDimension dimension,
                             std::uint64_t amount) -> core::Result<void> {
            return checkedAdd(local.values[budgetIndex(dimension)], amount, path,
                              budgetDimensionName(dimension));
        };
        if (auto result = add(GeA1BudgetDimension::operations, 1U); !result)
            return result;
        if (auto result = add(GeA1BudgetDimension::advanceWork, operation.workUnits); !result)
            return result;
        return std::visit(
            Overloaded{
                [&](const GeA1ReadInput& read) -> core::Result<void> {
                    if (auto result = add(GeA1BudgetDimension::inputDensity, read.maxObservations);
                        !result)
                        return result;
                    if (auto result = add(GeA1BudgetDimension::inputDisorder, read.maxOutOfOrder);
                        !result)
                        return result;
                    if (auto result =
                            add(GeA1BudgetDimension::confirmationLag, read.confirmationLagMs);
                        !result)
                        return result;
                    return add(GeA1BudgetDimension::pendingReceipts, read.maxObservations);
                },
                [&](const GeA1ReadState&) -> core::Result<void> { return {}; },
                [&](const GeA1WriteState&) -> core::Result<void> {
                    if (auto result = add(GeA1BudgetDimension::stateHistory, 1U); !result)
                        return result;
                    return add(GeA1BudgetDimension::snapshotMemory,
                               target.memoryModel.snapshotSlotBytes);
                },
                [&](const GeA1CommitFact&) -> core::Result<void> {
                    if (auto result = add(GeA1BudgetDimension::pendingEvents, 1U); !result)
                        return result;
                    return add(GeA1BudgetDimension::snapshotMemory,
                               target.memoryModel.snapshotSlotBytes);
                },
                [&](const GeA1EmitFeedback&) -> core::Result<void> {
                    return add(GeA1BudgetDimension::pendingEvents, 1U);
                },
                [&](const GeA1ScoreUpdate&) -> core::Result<void> { return {}; },
                [&](const GeA1CallRule&) -> core::Result<void> { return {}; },
                [&](const GeA1UnsupportedOperation&) -> core::Result<void> { return {}; },
                [&](const GeA1Observe& observe) -> core::Result<void> {
                    if (auto result =
                            add(GeA1BudgetDimension::inputDensity, observe.maxObservations);
                        !result)
                        return result;
                    if (auto result =
                            add(GeA1BudgetDimension::inputDisorder, observe.maxOutOfOrder);
                        !result)
                        return result;
                    if (auto result =
                            add(GeA1BudgetDimension::confirmationLag, observe.confirmationLagMs);
                        !result)
                        return result;
                    return add(GeA1BudgetDimension::pendingReceipts, observe.maxObservations);
                },
                [&](const GeA1AtLeast&) -> core::Result<void> { return {}; },
                [&](const GeA1Exactly&) -> core::Result<void> { return {}; },
                [&](const GeA1EarliestTime&) -> core::Result<void> { return {}; },
                [&](const GeA1Subtract&) -> core::Result<void> { return {}; },
                [&](const GeA1Match&) -> core::Result<void> { return {}; }},
            operation.instruction);
    };

    //  Resolve the DAG with explicit post-order frames and memoized per-block costs. This keeps
    //  deep acyclic block chains bounded by heap storage instead of the host call stack.
    const auto entryIndex = blockIndex.at(plan.body.entryBlockId);
    struct SolveFrame final {
        std::size_t index;
        std::size_t nextBranch;
    };
    std::vector<std::uint8_t> solveState(plan.body.blocks.size(), 0);
    std::vector<SolveFrame> solveFrames;
    std::vector<std::size_t> postOrder;
    postOrder.reserve(plan.body.blocks.size());
    solveFrames.push_back(SolveFrame{entryIndex, 0});
    solveState[entryIndex] = 1;
    while (!solveFrames.empty()) {
        auto& frame = solveFrames.back();
        const auto& block = plan.body.blocks[frame.index];
        if (frame.nextBranch < block.branches.size()) {
            const auto& branch = block.branches[frame.nextBranch++];
            if (branch.terminal)
                continue;
            const auto successorIndex = blockIndex.at(branch.targetBlockId);
            if (solveState[successorIndex] == 1) {
                return core::unexpected(
                    planError("gea1.plan.control.cycle", kNonTerminatingSource,
                              "/body/blocks/" + block.id + "/branches/" + branch.id,
                              "the finite execution body contains a control-flow cycle"));
            }
            if (solveState[successorIndex] == 0) {
                solveState[successorIndex] = 1;
                solveFrames.push_back(SolveFrame{successorIndex, 0});
            }
            continue;
        }
        solveState[frame.index] = 2;
        postOrder.push_back(frame.index);
        solveFrames.pop_back();
    }

    for (const auto index : postOrder) {
        const auto& block = plan.body.blocks[index];
        GeA1DerivedBounds local{};
        const auto path = "/body/blocks/" + block.id + "/budget";
        for (const auto& site : expanded[index]) {
            const auto* operation = site.operation;
            if (auto result = addOperationCost(*operation, local, path); !result)
                return core::unexpected(std::move(result.error()));
        }
        local.values[budgetIndex(GeA1BudgetDimension::backlog)] = 0;
        if (auto result = checkedAdd(local.values[budgetIndex(GeA1BudgetDimension::backlog)],
                                     local.values[budgetIndex(GeA1BudgetDimension::pendingEvents)],
                                     path, budgetDimensionName(GeA1BudgetDimension::backlog));
            !result)
            return core::unexpected(std::move(result.error()));
        if (auto result =
                checkedAdd(local.values[budgetIndex(GeA1BudgetDimension::backlog)],
                           local.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)], path,
                           budgetDimensionName(GeA1BudgetDimension::backlog));
            !result)
            return core::unexpected(std::move(result.error()));

        if (block.branches.empty()) {
            memo[index] = local;
            continue;
        }
        GeA1DerivedBounds worst{};
        bool haveWorst{false};
        for (const auto& branch : block.branches) {
            if (branch.terminal) {
                GeA1DerivedBounds candidate{};
                candidate.values = local.values;
                if (!haveWorst) {
                    worst = candidate;
                    haveWorst = true;
                } else {
                    for (std::size_t dimension = 0; dimension < kGeA1BudgetDimensionCount;
                         ++dimension)
                        worst.values[dimension] =
                            std::max(worst.values[dimension], candidate.values[dimension]);
                }
                continue;
            }
            const auto& successor = memo[blockIndex.at(branch.targetBlockId)];
            if (!successor) {
                return core::unexpected(
                    planError("gea1.plan.preparation_failed", kInvalidRelation, path,
                              "the bounded block budget solver did not resolve a successor"));
            }
            GeA1DerivedBounds candidate{};
            for (std::size_t dimension = 0; dimension < kGeA1BudgetDimensionCount; ++dimension) {
                auto value = local.values[dimension];
                const auto name = budgetDimensionName(static_cast<GeA1BudgetDimension>(dimension));
                if (auto sum = checkedAdd(value, successor->values[dimension], path, name); !sum)
                    return core::unexpected(std::move(sum.error()));
                candidate.values[dimension] = value;
            }
            if (!haveWorst) {
                worst = candidate;
                haveWorst = true;
            } else {
                for (std::size_t dimension = 0; dimension < kGeA1BudgetDimensionCount; ++dimension)
                    worst.values[dimension] =
                        std::max(worst.values[dimension], candidate.values[dimension]);
            }
        }
        memo[index] = worst;
    }

    const auto& computedBoundsEntry = memo[entryIndex];
    if (!computedBoundsEntry) {
        return core::unexpected(
            planError("gea1.plan.preparation_failed", kInvalidRelation, "/body/blocks",
                      "the bounded block budget solver did not produce an entry result"));
    }
    auto computedBounds = *computedBoundsEntry;
    computedBounds.values[budgetIndex(GeA1BudgetDimension::entities)] =
        static_cast<std::uint64_t>(entities.size());

    std::size_t rawOperationCount{0};
    for (const auto& rule : plan.body.namedRules)
        rawOperationCount += rule.operations.size();
    for (const auto& block : plan.body.blocks)
        rawOperationCount += block.operations.size();
    std::size_t edgeCount{0};
    for (const auto& block : plan.body.blocks)
        edgeCount += block.branches.size();

    computedBounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 0;
    const auto addPrepareMemory = [&](std::size_t count,
                                      std::uint64_t bytes) -> core::Result<void> {
        return addBudgetProduct(
            computedBounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)], count, bytes,
            "/budget/prepareMemory", GeA1BudgetDimension::prepareMemory);
    };
    if (auto result = addPrepareMemory(entities.size(), target.memoryModel.entityBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(ports.size(), target.memoryModel.portBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(states.size(), target.memoryModel.stateBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(resources.size(), target.memoryModel.resourceBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(rawOperationCount, target.memoryModel.operationBytes);
        !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(edgeCount, target.memoryModel.branchBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addPrepareMemory(factCount, target.memoryModel.factBytes); !result)
        return core::unexpected(std::move(result.error()));

    computedBounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 0;
    const auto addProductMemory = [&](std::size_t count,
                                      std::uint64_t bytes) -> core::Result<void> {
        return addBudgetProduct(
            computedBounds.values[budgetIndex(GeA1BudgetDimension::productMemory)], count, bytes,
            "/budget/productMemory", GeA1BudgetDimension::productMemory);
    };
    if (auto result = addProductMemory(rawOperationCount, target.memoryModel.operationBytes);
        !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addProductMemory(edgeCount, target.memoryModel.branchBytes); !result)
        return core::unexpected(std::move(result.error()));
    if (auto result = addProductMemory(factCount, target.memoryModel.factBytes); !result)
        return core::unexpected(std::move(result.error()));

    for (std::size_t dimension = 0; dimension < kGeA1BudgetDimensionCount; ++dimension) {
        if (computedBounds.values[dimension] !=
            plan.evidence.declaredUpperBounds.values[dimension]) {
            const auto name = budgetDimensionName(static_cast<GeA1BudgetDimension>(dimension));
            return core::unexpected(planError(
                "gea1.plan.evidence.bound_mismatch", kInvalidRelation,
                "/evidence/declaredUpperBounds/" + std::string{name},
                "a declaration in the verification evidence differs from the bound recomputed "
                "from every branch of the execution body",
                std::to_string(computedBounds.values[dimension]),
                std::to_string(plan.evidence.declaredUpperBounds.values[dimension])));
        }
    }

    std::vector<GeA1BudgetAssessment> budgetAssessments;
    budgetAssessments.reserve(kGeA1BudgetDimensionCount);
    for (std::size_t dimension = 0; dimension < kGeA1BudgetDimensionCount; ++dimension) {
        const auto enumValue = static_cast<GeA1BudgetDimension>(dimension);
        const auto name = budgetDimensionName(enumValue);
        if (!limitSeen[dimension]) {
            return core::unexpected(planError(
                "gea1.plan.budget.limit_missing", kInvalidRelation,
                "/target/limits/" + std::string{name},
                "the target configuration does not set a limit for this bounded dimension"));
        }
        const auto computed = computedBounds.values[dimension];
        const auto limit = limitValues[dimension];
        if (computed > limit) {
            auto error = planError("gea1.plan.budget.exceeded", kBudgetExceeded,
                                   "/target/limits/" + std::string{name},
                                   "the body-derived worst-case upper bound exceeds the finite "
                                   "target limit",
                                   std::to_string(limit), std::to_string(computed));
            addContext(error, "budget.dimension", name);
            addContext(error, "budget.limit", std::to_string(limit));
            addContext(error, "budget.computed", std::to_string(computed));
            return core::unexpected(std::move(error));
        }
        budgetAssessments.push_back(GeA1BudgetAssessment{
            enumValue, computed, limit,
            computed == limit ? GeA1BudgetVerdict::atLimit : GeA1BudgetVerdict::withinLimit});
    }

    std::vector<GeA1StateScope> stateScopesOut;
    stateScopesOut.reserve(plan.body.states.size());
    for (const auto& state : plan.body.states) {
        const auto entity = entities.at(state.entityId);
        stateScopesOut.push_back(GeA1StateScope{entityIdentities.at(state.entityId), entity->kind,
                                                entity->id, state.id, state.slot});
    }

    std::vector<GeA1NormalizedBlock> controlFlow;
    controlFlow.reserve(plan.body.blocks.size());
    for (const auto& block : plan.body.blocks)
        controlFlow.push_back(GeA1NormalizedBlock{block.id, block.branches});

    std::vector<GeA1NormalizedAction> trace;
    const auto definitionSource = [](const GeA1Operation& operation) {
        return "operation:" + operation.id + "@rule:" + operation.ruleId;
    };
    for (std::size_t blockPos = 0; blockPos < plan.body.blocks.size(); ++blockPos) {
        for (const auto& site : expanded[blockPos]) {
            const auto* operation = site.operation;
            GeA1NormalizedAction action{};
            action.blockId = plan.body.blocks[blockPos].id;
            if (!operation->entityId.empty())
                action.entityIdentity = entityIdentities.at(operation->entityId);
            action.operationId = operation->id;
            action.ruleId = operation->ruleId;
            action.sourcePath = site.sourcePath;
            action.expansionPath = site.expansionPath;
            action.expansionOrdinal = site.expansionOrdinal;
            action.logicalTimeMs = operation->logicalTimeMs;
            std::visit(
                Overloaded{
                    [&](const GeA1ReadInput& read) {
                        action.kind = "input.read";
                        action.semanticId = read.portId;
                        action.instructionId = read.portId;
                        action.type = read.type;
                        action.shape = read.shape;
                        action.startMs = read.startMs;
                        action.endMs = read.endMs;
                    },
                    [&](const GeA1ReadState& read) {
                        action.kind = "state.read";
                        action.semanticId = states.at(read.stateId)->slot;
                        action.instructionId = read.stateId;
                        action.type = read.type;
                        action.shape = read.shape;
                        action.startMs = read.startMs;
                        action.endMs = read.endMs;
                        action.resultId = read.resultId;
                        if (!read.resultId.empty())
                            action.definitionSource = definitionSource(*operation);
                    },
                    [&](const GeA1WriteState& write) {
                        action.kind = "state.write";
                        action.semanticId = states.at(write.stateId)->slot;
                        action.instructionId = write.stateId;
                        action.type = write.type;
                        action.valueSource = write.value;
                        action.logicalTimeSource = write.logicalTime;
                    },
                    [&](const GeA1CommitFact& commit) {
                        action.kind = "fact.commit";
                        action.semanticId = commit.semanticRole;
                        action.instructionId = commit.factId;
                        action.factId = commit.factId;
                        action.type = commit.payloadType;
                        action.publicationOrdinal = commit.publicationOrdinal;
                        action.valueSource = commit.payload;
                        action.logicalTimeSource = commit.logicalTime;
                    },
                    [&](const GeA1EmitFeedback& feedback) {
                        action.kind = "feedback.emit";
                        action.semanticId = feedback.semanticRole;
                        action.instructionId = feedback.feedbackId;
                        action.factId = feedback.factId;
                        action.type = GeA1ValueType::factToken;
                        action.publicationOrdinal = feedback.publicationOrdinal;
                    },
                    [&](const GeA1ScoreUpdate&) {}, [&](const GeA1CallRule&) {},
                    [&](const GeA1UnsupportedOperation&) {},
                    [&](const GeA1Observe& observe) {
                        action.kind = "query.observe";
                        action.semanticId = "observe";
                        action.instructionId = observe.queryId;
                        action.type = GeA1ValueType::observationDependency;
                        action.shape = observe.shape;
                        action.startMs = observe.startMs;
                        action.endMs = observe.endMs;
                        action.resultId = observe.queryId;
                        action.definitionSource = definitionSource(*operation);
                        action.readMode = observe.readMode;
                        action.eventType = observe.eventType;
                        action.maxObservations = observe.maxObservations;
                        action.maxOutOfOrder = observe.maxOutOfOrder;
                        action.confirmationLagMs = observe.confirmationLagMs;
                        auto ports = observe.portIds;
                        std::sort(ports.begin(), ports.end());
                        action.operands.reserve(ports.size());
                        for (const auto& portId : ports) {
                            const auto& port = *context.ports.at(portId);
                            action.operands.push_back(
                                GeA1NormalizedOperand{"port", portId, port.type, std::nullopt});
                            action.coveragePremises.push_back(port.externalPremiseKey);
                        }
                        std::sort(action.coveragePremises.begin(), action.coveragePremises.end());
                        action.coveragePremises.erase(std::unique(action.coveragePremises.begin(),
                                                                  action.coveragePremises.end()),
                                                      action.coveragePremises.end());
                    },
                    [&](const GeA1AtLeast& compare) {
                        action.kind = "bool.at_least";
                        action.semanticId = "at_least";
                        action.instructionId = compare.resultId;
                        action.type = GeA1ValueType::boolean;
                        action.resultId = compare.resultId;
                        action.definitionSource = definitionSource(*operation);
                        action.comparison = "at_least";
                        action.threshold = compare.threshold;
                        action.operands.push_back(GeA1NormalizedOperand{
                            "query", compare.queryId, GeA1ValueType::observationDependency,
                            std::nullopt});
                    },
                    [&](const GeA1Exactly& compare) {
                        action.kind = "bool.exactly";
                        action.semanticId = "exactly";
                        action.instructionId = compare.resultId;
                        action.type = GeA1ValueType::boolean;
                        action.resultId = compare.resultId;
                        action.definitionSource = definitionSource(*operation);
                        action.comparison = "exactly";
                        action.threshold = compare.threshold;
                        action.operands.push_back(GeA1NormalizedOperand{
                            "query", compare.queryId, GeA1ValueType::observationDependency,
                            std::nullopt});
                    },
                    [&](const GeA1EarliestTime& earliest) {
                        action.kind = "time.earliest";
                        action.semanticId = "earliest_time";
                        action.instructionId = earliest.resultId;
                        action.type = GeA1ValueType::timeMilliseconds;
                        action.resultId = earliest.resultId;
                        action.definitionSource = definitionSource(*operation);
                        action.operands.push_back(GeA1NormalizedOperand{
                            "query", earliest.queryId, GeA1ValueType::observationDependency,
                            std::nullopt});
                        action.earliestCandidateTimeMs = earliest.candidateTimeMs;
                        action.earliestCoverage = earliest.coverage;
                        std::sort(action.earliestCoverage.begin(), action.earliestCoverage.end(),
                                  [](const auto& left, const auto& right) {
                                      return left.portId < right.portId;
                                  });
                        for (const auto& coverage : action.earliestCoverage) {
                            action.coveragePremises.push_back(coverage.premiseKey);
                        }
                        std::sort(action.coveragePremises.begin(), action.coveragePremises.end());
                        action.coveragePremises.erase(std::unique(action.coveragePremises.begin(),
                                                                  action.coveragePremises.end()),
                                                      action.coveragePremises.end());
                        const auto definition = context.valueDefinitions.find(
                            scopedValueKey(action.entityIdentity, site.scopeId, earliest.resultId));
                        if (definition != context.valueDefinitions.end()) {
                            action.resultMinimumTimeMs = definition->second.minimumTimeMs;
                            action.resultMaximumTimeMs = definition->second.maximumTimeMs;
                            action.resultCanBeFound = definition->second.canBeFound;
                        }
                    },
                    [&](const GeA1Subtract& subtract) {
                        action.kind = "duration.subtract";
                        action.semanticId = "subtract";
                        action.instructionId = subtract.resultId;
                        action.type = GeA1ValueType::durationMilliseconds;
                        action.resultId = subtract.resultId;
                        action.definitionSource = definitionSource(*operation);
                        action.operands.push_back(GeA1NormalizedOperand{
                            "minuend", subtract.minuend.valueId, subtract.minuend.type,
                            subtract.minuend.constantMs});
                        action.operands.push_back(GeA1NormalizedOperand{
                            "target", subtract.target.valueId, subtract.target.type,
                            subtract.target.constantMs});
                        action.targetTimeMs = subtract.target.constantMs;
                        const auto definition = context.valueDefinitions.find(
                            scopedValueKey(action.entityIdentity, site.scopeId, subtract.resultId));
                        if (definition != context.valueDefinitions.end()) {
                            action.resultMinimumDurationMs = definition->second.minimumDurationMs;
                            action.resultMaximumDurationMs = definition->second.maximumDurationMs;
                        }
                    },
                    [&](const GeA1Match& match) {
                        action.kind = "control.match";
                        action.semanticId = "match";
                        action.instructionId = match.valueId;
                        action.type = match.type;
                        action.matchedValueId = match.valueId;
                        action.operands.push_back(GeA1NormalizedOperand{"value", match.valueId,
                                                                        match.type, std::nullopt});
                        const auto& branches = plan.body.blocks[blockPos].branches;
                        action.matchBranches.reserve(branches.size());
                        for (const auto& branch : branches) {
                            const auto predicate = context.predicates.find(branch.predicateId);
                            if (predicate == context.predicates.end())
                                continue;
                            const auto entityIdentity =
                                entityIdentities.find(predicate->second->entityId);
                            action.matchBranches.push_back(GeA1NormalizedMatchBranch{
                                branch.predicateId,
                                entityIdentity == entityIdentities.end() ? std::string{}
                                                                         : entityIdentity->second,
                                predicate->second->valueId, predicate->second->label, branch.label,
                                branch.targetBlockId, branch.terminal});
                        }
                        std::sort(action.matchBranches.begin(), action.matchBranches.end(),
                                  [](const auto& left, const auto& right) {
                                      if (left.label != right.label)
                                          return static_cast<unsigned>(left.label) <
                                                 static_cast<unsigned>(right.label);
                                      if (left.predicateId != right.predicateId)
                                          return left.predicateId < right.predicateId;
                                      if (left.targetBlockId != right.targetBlockId)
                                          return left.targetBlockId < right.targetBlockId;
                                      return left.terminal < right.terminal;
                                  });
                    }},
                operation->instruction);
            if (!action.kind.empty())
                trace.push_back(std::move(action));
        }
    }

    GeA1PreflightSummary summary;
    summary.planIdentity = plan.identity;
    summary.versions = plan.versions;
    summary.scoringMode = plan.scoringMode;
    summary.scoreProduced = false;
    summary.debugMappingPresent = plan.debugMapping.has_value();
    summary.requirements = std::move(context.requirements);
    summary.upperBounds = computedBounds;
    summary.premises = std::move(context.premises);
    summary.budgets = std::move(budgetAssessments);
    summary.stateScopes = std::move(stateScopesOut);
    summary.predicates = plan.body.predicates;
    std::sort(summary.predicates.begin(), summary.predicates.end(),
              [](const auto& left, const auto& right) { return left.id < right.id; });
    summary.entryBlockId = plan.body.entryBlockId;
    summary.controlFlow = std::move(controlFlow);
    summary.semanticTrace = std::move(trace);
    summary.candidateFingerprint = makeFingerprint(plan, summary.upperBounds, summary.requirements,
                                                   summary.premises, summary.semanticTrace);
    return summary;
}

} // namespace cuexis::judgement::ge_a1::detail
