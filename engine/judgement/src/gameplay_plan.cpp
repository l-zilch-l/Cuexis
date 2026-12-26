#include "gameplay_plan_internal.hpp"

#include <cuexis/judgement/diagnostic.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>

namespace cuexis::judgement::ge_a1::detail {

auto addContext(core::Error& error, std::string_view key, std::string_view value) -> void {
    if (!value.empty())
        error.withContext(std::string{key}, std::string{value});
}

auto planError(std::string_view code, std::string_view category, std::string_view path,
               std::string_view summary, std::string_view expected, std::string_view actual,
               std::string_view capabilityId, std::string_view remediation,
               std::string_view requirementKind, std::string_view requirementIdentity)
    -> core::Error {
    auto error = toError(Diagnostic{
        .code = code,
        .category = category,
        .severity = "error",
        .faulted = false,
        .summary = summary,
        .context =
            DiagnosticContext{
                .fieldPath = DiagnosticFieldPath{.section = "judgement.gea1.plan", .path = path},
                .requirement = DiagnosticRequirementRef{.kind = requirementKind,
                                                        .identity = requirementIdentity},
                .identity = DiagnosticIdentityComponent{.component = {}, .token = {}},
                .budget = nullptr,
                .capabilityId = capabilityId,
                .remediation = remediation,
                .rawTime = {}},
    });
    addContext(error, "stage", "prepare");
    addContext(error, "phase", "preflight");
    addContext(error, "expected", expected);
    addContext(error, "actual", actual);
    return error;
}

auto operationError(std::string_view code, std::string_view category, std::string_view path,
                    std::string_view summary, const GeA1Operation& operation,
                    std::string_view expected, std::string_view actual,
                    std::string_view capabilityId, std::string_view remediation) -> core::Error {
    auto error =
        planError(code, category, path, summary, expected, actual, capabilityId, remediation);
    addContext(error, "operation.id", operation.id);
    addContext(error, "operation.rule", operation.ruleId);
    return error;
}

auto known(GeA1ValueType value) noexcept -> bool {
    switch (value) {
    case GeA1ValueType::boolean:
    case GeA1ValueType::timeMilliseconds:
    case GeA1ValueType::inputSample:
    case GeA1ValueType::stateValue:
    case GeA1ValueType::factToken:
    case GeA1ValueType::durationMilliseconds:
    case GeA1ValueType::observationDependency:
        return true;
    }
    return false;
}

auto known(GeA1EntityKind value) noexcept -> bool {
    return value == GeA1EntityKind::direct || value == GeA1EntityKind::cxt;
}

auto known(GeA1ScoringMode value) noexcept -> bool {
    return value == GeA1ScoringMode::unscored;
}

auto known(GeA1WindowShape value) noexcept -> bool {
    return value == GeA1WindowShape::halfOpen || value == GeA1WindowShape::singlePoint;
}

auto known(GeA1ResourceAccess value) noexcept -> bool {
    return value == GeA1ResourceAccess::observe || value == GeA1ResourceAccess::occupy;
}

auto known(GeA1ReadMode value) noexcept -> bool {
    return value == GeA1ReadMode::staticQuery || value == GeA1ReadMode::incrementalObserve;
}

auto known(GeA1MatchLabel value) noexcept -> bool {
    switch (value) {
    case GeA1MatchLabel::booleanTrue:
    case GeA1MatchLabel::booleanFalse:
    case GeA1MatchLabel::booleanGap:
    case GeA1MatchLabel::timeFound:
    case GeA1MatchLabel::timeEmpty:
    case GeA1MatchLabel::timeGap:
    case GeA1MatchLabel::stateOff:
    case GeA1MatchLabel::stateOn:
    case GeA1MatchLabel::stateGap:
        return true;
    }
    return false;
}

auto known(GeA1ValueSourceKind value) noexcept -> bool {
    return value == GeA1ValueSourceKind::result || value == GeA1ValueSourceKind::constant ||
           value == GeA1ValueSourceKind::label;
}

auto known(GeA1TimeSourceKind value) noexcept -> bool {
    return value == GeA1TimeSourceKind::ruleTime || value == GeA1TimeSourceKind::explicitTime ||
           value == GeA1TimeSourceKind::inputTime || value == GeA1TimeSourceKind::resultTime;
}

auto known(GeA1FactKind value) noexcept -> bool {
    switch (value) {
    case GeA1FactKind::regionState:
    case GeA1FactKind::targetOutcome:
    case GeA1FactKind::coverageOutcome:
    case GeA1FactKind::presentationFeedback:
        return true;
    }
    return false;
}

auto knownUnsupportedOperation(std::string_view token) noexcept -> bool {
    constexpr std::array<std::string_view, 5> knownTokens{"v1.script.call", "v1.host.callback",
                                                          "v1.random.draw", "v1.loop.unbounded",
                                                          "v1.requirement.dynamic"};
    return std::find(knownTokens.begin(), knownTokens.end(), token) != knownTokens.end();
}

auto entityIdentity(const GeA1Entity& entity) -> std::string {
    if (entity.kind == GeA1EntityKind::direct) {
        return "direct:" + entity.id;
    }
    if (entity.kind == GeA1EntityKind::cxt) {
        return "cxt:" + entity.cxtSchema + "/" + entity.cxtInstance;
    }
    return "invalid:" + entity.id;
}

auto valueKey(std::string_view entityIdentity, std::string_view resultId) -> std::string {
    return std::to_string(entityIdentity.size()) + ":" + std::string{entityIdentity} +
           std::string{resultId};
}

auto scopedValueKey(std::string_view entityIdentity, std::string_view scopeId,
                    std::string_view resultId) -> std::string {
    if (scopeId.empty())
        return valueKey(entityIdentity, resultId);
    return std::to_string(entityIdentity.size()) + ":" + std::string{entityIdentity} +
           std::to_string(scopeId.size()) + ":" + std::string{scopeId} + std::string{resultId};
}

auto checkedAdd(std::uint64_t& target, std::uint64_t amount, std::string_view path,
                std::string_view dimension) -> core::Result<void> {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    if (target > maximum - amount) {
        auto error =
            planError("gea1.plan.budget.overflow", kBudgetExceeded, path,
                      "a derived upper bound overflowed uint64", "<= UINT64_MAX", "overflow");
        addContext(error, "budget.dimension", dimension);
        return core::unexpected(std::move(error));
    }
    target += amount;
    return {};
}

auto checkedMultiply(std::uint64_t left, std::uint64_t right, std::string_view path,
                     std::string_view dimension) -> core::Result<std::uint64_t> {
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
    if (left != 0 && right > maximum / left) {
        auto error =
            planError("gea1.plan.budget.overflow", kBudgetExceeded, path,
                      "a derived memory bound overflowed uint64", "<= UINT64_MAX", "overflow");
        addContext(error, "budget.dimension", dimension);
        return core::unexpected(std::move(error));
    }
    return left * right;
}

auto addBudgetProduct(std::uint64_t& total, std::size_t count, std::uint64_t weight,
                      std::string_view path, GeA1BudgetDimension dimension) -> core::Result<void> {
    auto product = checkedMultiply(static_cast<std::uint64_t>(count), weight, path,
                                   budgetDimensionName(dimension));
    if (!product) {
        return core::unexpected(std::move(product.error()));
    }
    return checkedAdd(total, *product, path, budgetDimensionName(dimension));
}

auto makeFingerprint(const GeA1Plan& plan, const GeA1DerivedBounds& bounds,
                     const std::vector<GeA1Requirement>& requirements,
                     const std::vector<GeA1PremiseAssessment>& premises,
                     const std::vector<GeA1NormalizedAction>& trace) -> std::string {
    std::string canonical;
    const auto field = [&canonical](std::string_view key, std::string_view value) {
        canonical.append(key);
        canonical.push_back(':');
        canonical.append(std::to_string(value.size()));
        canonical.push_back(':');
        canonical.append(value);
        canonical.push_back(';');
    };
    const auto number = [&field](std::string_view key, std::int64_t value) {
        field(key, std::to_string(value));
    };
    const auto unsignedNumber = [&field](std::string_view key, std::uint64_t value) {
        field(key, std::to_string(value));
    };
    const auto optionalNumber = [&](std::string_view key,
                                    const std::optional<std::int64_t>& value) {
        if (value)
            number(key, *value);
        else
            field(key, "<missing>");
    };
    const auto appendTimeOperand = [&](std::string_view role, const GeA1TimeOperand& operand) {
        const auto prefix = std::string{role};
        field(prefix + ".value", operand.valueId);
        optionalNumber(prefix + ".constant", operand.constantMs);
        unsignedNumber(prefix + ".type", static_cast<std::uint64_t>(operand.type));
    };
    const auto appendValueSource = [&](std::string_view role, const GeA1ValueSource& source) {
        const auto prefix = std::string{role};
        unsignedNumber(prefix + ".kind", static_cast<std::uint64_t>(source.kind));
        field(prefix + ".result", source.resultId);
        unsignedNumber(prefix + ".type", static_cast<std::uint64_t>(source.type));
        optionalNumber(prefix + ".constant", source.constantValue);
        if (source.label)
            unsignedNumber(prefix + ".label", static_cast<std::uint64_t>(*source.label));
        else
            field(prefix + ".label", "<missing>");
    };
    const auto appendTimeSource = [&](std::string_view role, const GeA1TimeSource& source) {
        const auto prefix = std::string{role};
        unsignedNumber(prefix + ".kind", static_cast<std::uint64_t>(source.kind));
        field(prefix + ".reference", source.reference);
        optionalNumber(prefix + ".explicit", source.explicitMs);
    };
    const auto appendOperation = [&](const GeA1Operation& operation) {
        field("op.id", operation.id);
        field("op.rule", operation.ruleId);
        field("op.entity", operation.entityId);
        number("op.time", operation.logicalTimeMs);
        unsignedNumber("op.work", operation.workUnits);
        field("op.resource", operation.resourceId);
        unsignedNumber("op.access", static_cast<std::uint64_t>(operation.resourceAccess));
        std::visit(
            Overloaded{[&](const GeA1ReadInput& value) {
                           field("instr", "read_input");
                           field("port", value.portId);
                           unsignedNumber("type", static_cast<std::uint64_t>(value.type));
                           unsignedNumber("shape", static_cast<std::uint64_t>(value.shape));
                           number("start", value.startMs);
                           number("end", value.endMs);
                           unsignedNumber("density", value.maxObservations);
                           unsignedNumber("disorder", value.maxOutOfOrder);
                           unsignedNumber("lag", value.confirmationLagMs);
                       },
                       [&](const GeA1ReadState& value) {
                           field("instr", "read_state");
                           field("state", value.stateId);
                           field("result", value.resultId);
                           unsignedNumber("type", static_cast<std::uint64_t>(value.type));
                           unsignedNumber("shape", static_cast<std::uint64_t>(value.shape));
                           number("start", value.startMs);
                           number("end", value.endMs);
                       },
                       [&](const GeA1WriteState& value) {
                           field("instr", "write_state");
                           field("state", value.stateId);
                           unsignedNumber("type", static_cast<std::uint64_t>(value.type));
                           appendValueSource("payload", value.value);
                           appendTimeSource("time_source", value.logicalTime);
                       },
                       [&](const GeA1CommitFact& value) {
                           field("instr", "commit_fact");
                           field("fact", value.factId);
                           field("role", value.semanticRole);
                           unsignedNumber("fact_kind", static_cast<std::uint64_t>(value.kind));
                           unsignedNumber("type", static_cast<std::uint64_t>(value.payloadType));
                           unsignedNumber("ordinal", value.publicationOrdinal);
                           appendValueSource("payload", value.payload);
                           appendTimeSource("time_source", value.logicalTime);
                       },
                       [&](const GeA1EmitFeedback& value) {
                           field("instr", "emit_feedback");
                           field("feedback", value.feedbackId);
                           field("fact", value.factId);
                           field("role", value.semanticRole);
                           unsignedNumber("ordinal", value.publicationOrdinal);
                       },
                       [&](const GeA1ScoreUpdate& value) {
                           field("instr", "score_update");
                           number("delta", value.delta);
                       },
                       [&](const GeA1CallRule& value) {
                           field("instr", "call_rule");
                           field("callee", value.ruleId);
                       },
                       [&](const GeA1UnsupportedOperation& value) {
                           field("instr", "unsupported");
                           field("token", value.token);
                       },
                       [&](const GeA1Observe& value) {
                           field("instr", "observe");
                           field("query", value.queryId);
                           auto portIds = value.portIds;
                           std::sort(portIds.begin(), portIds.end());
                           for (const auto& portId : portIds)
                               field("port", portId);
                           unsignedNumber("type", static_cast<std::uint64_t>(value.eventType));
                           unsignedNumber("shape", static_cast<std::uint64_t>(value.shape));
                           number("start", value.startMs);
                           number("end", value.endMs);
                           unsignedNumber("density", value.maxObservations);
                           unsignedNumber("disorder", value.maxOutOfOrder);
                           unsignedNumber("lag", value.confirmationLagMs);
                           unsignedNumber("read_mode", static_cast<std::uint64_t>(value.readMode));
                       },
                       [&](const GeA1AtLeast& value) {
                           field("instr", "at_least");
                           field("result", value.resultId);
                           field("query", value.queryId);
                           optionalNumber("threshold", value.threshold);
                       },
                       [&](const GeA1Exactly& value) {
                           field("instr", "exactly");
                           field("result", value.resultId);
                           field("query", value.queryId);
                           optionalNumber("threshold", value.threshold);
                       },
                       [&](const GeA1EarliestTime& value) {
                           field("instr", "earliest_time");
                           field("result", value.resultId);
                           field("query", value.queryId);
                           optionalNumber("candidate", value.candidateTimeMs);
                           auto coverage = value.coverage;
                           std::sort(coverage.begin(), coverage.end(),
                                     [](const auto& left, const auto& right) {
                                         return left.portId < right.portId;
                                     });
                           for (const auto& entry : coverage) {
                               field("coverage_port", entry.portId);
                               number("coverage_start", entry.prefixStartMs);
                               number("coverage_end", entry.prefixEndMs);
                               number("coverage_boundary", entry.confirmationBoundaryMs);
                               field("coverage_premise", entry.premiseKey);
                           }
                       },
                       [&](const GeA1Subtract& value) {
                           field("instr", "subtract");
                           field("result", value.resultId);
                           appendTimeOperand("minuend", value.minuend);
                           appendTimeOperand("target", value.target);
                       },
                       [&](const GeA1Match& value) {
                           field("instr", "match");
                           field("value", value.valueId);
                           unsignedNumber("type", static_cast<std::uint64_t>(value.type));
                       }},
            operation.instruction);
    };
    field("identity", plan.identity);
    field("execution_spec", plan.versions.executionSpec);
    field("verification_spec", plan.versions.verificationSpec);
    field("binding_spec", plan.versions.artifactBindingSpec);
    field("quantization_spec", plan.versions.quantizationSpec);
    field("input_spec", plan.versions.inputConfigurationSpec);
    field("replay_spec", plan.versions.replaySpec);
    unsignedNumber("scoring", static_cast<std::uint64_t>(plan.scoringMode));
    for (const auto& entity : plan.body.entities) {
        field("entity.id", entity.id);
        unsignedNumber("entity.kind", static_cast<std::uint64_t>(entity.kind));
        field("entity.schema", entity.cxtSchema);
        field("entity.instance", entity.cxtInstance);
    }
    for (const auto& port : plan.body.ports) {
        field("port.id", port.id);
        unsignedNumber("port.type", static_cast<std::uint64_t>(port.type));
        field("port.premise", port.externalPremiseKey);
    }
    for (const auto& state : plan.body.states) {
        field("state.id", state.id);
        field("state.entity", state.entityId);
        field("state.slot", state.slot);
        unsignedNumber("state.type", static_cast<std::uint64_t>(state.type));
        field("state.writer", state.writerRuleId);
        number("state.available", state.availableAtMs);
        auto labels = state.matchLabels;
        std::sort(labels.begin(), labels.end(), [](auto left, auto right) {
            return static_cast<unsigned>(left) < static_cast<unsigned>(right);
        });
        for (const auto label : labels)
            unsignedNumber("state.match_label", static_cast<std::uint64_t>(label));
    }
    for (const auto& resource : plan.body.resources) {
        field("resource.id", resource.id);
        unsignedNumber("resource.capacity", resource.capacity);
        field("resource.premise", resource.externalPremiseKey);
    }
    auto predicates = plan.body.predicates;
    std::sort(predicates.begin(), predicates.end(),
              [](const auto& left, const auto& right) { return left.id < right.id; });
    for (const auto& predicate : predicates) {
        field("predicate.id", predicate.id);
        field("predicate.entity", predicate.entityId);
        field("predicate.value", predicate.valueId);
        unsignedNumber("predicate.label", static_cast<std::uint64_t>(predicate.label));
    }
    for (const auto& rule : plan.body.namedRules) {
        field("named_rule", rule.id);
        for (const auto& operation : rule.operations)
            appendOperation(operation);
    }
    for (const auto& block : plan.body.blocks) {
        field("block", block.id);
        for (const auto& operation : block.operations)
            appendOperation(operation);
        std::vector<const GeA1BranchEdge*> edges;
        edges.reserve(block.branches.size());
        for (const auto& edge : block.branches)
            edges.push_back(&edge);
        std::sort(edges.begin(), edges.end(), [](const auto* left, const auto* right) {
            if (left->label != right->label)
                return static_cast<unsigned>(left->label) < static_cast<unsigned>(right->label);
            if (left->predicateId != right->predicateId)
                return left->predicateId < right->predicateId;
            if (left->targetBlockId != right->targetBlockId)
                return left->targetBlockId < right->targetBlockId;
            if (left->terminal != right->terminal)
                return left->terminal < right->terminal;
            return left->id < right->id;
        });
        for (const auto* edge : edges) {
            field("edge.id", edge->id);
            field("edge.target", edge->targetBlockId);
            field("edge.predicate", edge->predicateId);
            unsignedNumber("edge.label", static_cast<std::uint64_t>(edge->label));
            unsignedNumber("edge.terminal", edge->terminal ? 1U : 0U);
        }
    }
    field("entry", plan.body.entryBlockId);
    for (const auto& requirement : requirements) {
        field("requirement.kind", requirement.kind);
        field("requirement.id", requirement.id);
    }
    for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
        const auto dimension = static_cast<GeA1BudgetDimension>(index);
        unsignedNumber(budgetDimensionName(dimension), bounds.values[index]);
    }
    for (const auto& premise : premises) {
        field("premise.key", premise.key);
        unsignedNumber("premise.required", premise.requiredValue);
        unsignedNumber("premise.target", premise.targetValue);
        field("premise.source", premise.source);
    }
    for (const auto& action : trace) {
        field("trace.block", action.blockId);
        field("trace.entity", action.entityIdentity);
        field("trace.kind", action.kind);
        field("trace.semantic", action.semanticId);
        field("trace.instruction", action.instructionId);
        field("trace.operation", action.operationId);
        field("trace.rule", action.ruleId);
        field("trace.source_path", action.sourcePath);
        field("trace.expansion_path", action.expansionPath);
        unsignedNumber("trace.expansion_ordinal", action.expansionOrdinal);
        field("trace.fact", action.factId);
        number("trace.logical_time", action.logicalTimeMs);
        unsignedNumber("trace.type", static_cast<std::uint64_t>(action.type));
        unsignedNumber("trace.shape", static_cast<std::uint64_t>(action.shape));
        number("trace.start", action.startMs);
        number("trace.end", action.endMs);
        unsignedNumber("trace.ordinal", action.publicationOrdinal);
        field("trace.result", action.resultId);
        field("trace.definition", action.definitionSource);
        field("trace.comparison", action.comparison);
        optionalNumber("trace.threshold", action.threshold);
        optionalNumber("trace.target", action.targetTimeMs);
        field("trace.matched", action.matchedValueId);
        if (action.readMode)
            unsignedNumber("trace.read_mode", static_cast<std::uint64_t>(*action.readMode));
        else
            field("trace.read_mode", "<missing>");
        if (action.eventType)
            unsignedNumber("trace.event_type", static_cast<std::uint64_t>(*action.eventType));
        else
            field("trace.event_type", "<missing>");
        unsignedNumber("trace.max_observations", action.maxObservations);
        unsignedNumber("trace.max_out_of_order", action.maxOutOfOrder);
        unsignedNumber("trace.confirmation_lag", action.confirmationLagMs);
        for (const auto& premise : action.coveragePremises)
            field("trace.coverage_premise", premise);
        if (action.valueSource)
            appendValueSource("trace.payload", *action.valueSource);
        else
            field("trace.payload", "<missing>");
        if (action.logicalTimeSource)
            appendTimeSource("trace.time_source", *action.logicalTimeSource);
        else
            field("trace.time_source", "<missing>");
        optionalNumber("trace.result_minimum", action.resultMinimumTimeMs);
        optionalNumber("trace.result_maximum", action.resultMaximumTimeMs);
        optionalNumber("trace.result_minimum_duration", action.resultMinimumDurationMs);
        optionalNumber("trace.result_maximum_duration", action.resultMaximumDurationMs);
        optionalNumber("trace.earliest_candidate", action.earliestCandidateTimeMs);
        for (const auto& coverage : action.earliestCoverage) {
            field("trace.earliest_port", coverage.portId);
            number("trace.earliest_prefix_start", coverage.prefixStartMs);
            number("trace.earliest_prefix_end", coverage.prefixEndMs);
            number("trace.earliest_confirmation", coverage.confirmationBoundaryMs);
            field("trace.earliest_premise", coverage.premiseKey);
        }
        if (action.resultCanBeFound)
            field("trace.result_can_be_found", *action.resultCanBeFound ? "1" : "0");
        else
            field("trace.result_can_be_found", "<missing>");
        for (const auto& operand : action.operands) {
            field("trace.operand.role", operand.role);
            field("trace.operand.reference", operand.reference);
            unsignedNumber("trace.operand.type", static_cast<std::uint64_t>(operand.type));
            optionalNumber("trace.operand.constant", operand.constantMs);
        }
        for (const auto& branch : action.matchBranches) {
            field("trace.branch.predicate", branch.predicateId);
            field("trace.branch.predicate_entity", branch.predicateEntityIdentity);
            field("trace.branch.predicate_value", branch.predicateValueId);
            unsignedNumber("trace.branch.predicate_label",
                           static_cast<std::uint64_t>(branch.predicateLabel));
            unsignedNumber("trace.branch.label", static_cast<std::uint64_t>(branch.label));
            field("trace.branch.target", branch.targetBlockId);
            unsignedNumber("trace.branch.terminal", branch.terminal ? 1U : 0U);
        }
    }
    std::uint64_t hash{14695981039346656037ULL};
    for (const unsigned char byte : canonical) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    constexpr std::string_view digits{"0123456789abcdef"};
    std::string token{"gea1.candidate.fnv1a64:"};
    token.reserve(token.size() + 16U);
    for (int shift = 60; shift >= 0; shift -= 4)
        token.push_back(digits[(hash >> static_cast<unsigned>(shift)) & 0x0FU]);
    return token;
}

auto validateWindow(const GeA1Operation& operation, GeA1WindowShape shape, std::int64_t start,
                    std::int64_t end, std::int64_t logicalTime, bool strictEarlier,
                    std::string_view path) -> core::Result<void> {
    if (!known(shape)) {
        return core::unexpected(operationError("gea1.plan.type.unknown", kInvalidRelation, path,
                                               "the query window shape is not known", operation));
    }
    bool future{false};
    if (shape == GeA1WindowShape::halfOpen) {
        if (start > end) {
            return core::unexpected(operationError(
                "gea1.plan.query.window", kInvalidRelation, path,
                "a half-open query window cannot run backwards", operation, "start <= end",
                std::to_string(start) + " > " + std::to_string(end)));
        }
        // [end, end) is empty and closes immediately. For state reads the open right endpoint may
        // equal the calling logical time because every member remains strictly earlier.
        future = end > logicalTime;
    } else {
        if (start != end) {
            return core::unexpected(
                operationError("gea1.plan.query.window", kInvalidRelation, path,
                               "a single-point query must name exactly one point", operation,
                               "start == end", "invalid"));
        }
        future = strictEarlier ? start >= logicalTime : start > logicalTime;
    }
    if (future) {
        return core::unexpected(operationError(
            "gea1.plan.query.future", kInvalidRelation, path,
            strictEarlier ? "a state query cannot reach its calling logical time"
                          : "a static input query cannot extend past the calling logical time",
            operation,
            strictEarlier ? (shape == GeA1WindowShape::halfOpen ? "end <= logicalTime"
                                                                : "point < logicalTime")
                          : (shape == GeA1WindowShape::halfOpen ? "end <= logicalTime"
                                                                : "point <= logicalTime"),
            std::to_string(shape == GeA1WindowShape::halfOpen ? end : start) + " vs " +
                std::to_string(logicalTime)));
    }
    return {};
}

auto validateVersions(const GeA1PlanVersions& versions, bool target, std::string_view prefix)
    -> core::Result<void> {
    const auto check = [&](std::string_view field, const std::string& actual,
                           std::string_view expected) -> core::Result<void> {
        if (actual == expected)
            return {};
        const auto code =
            target ? "gea1.plan.target_version.unsupported" : "gea1.plan.version.unsupported";
        const auto path = std::string{prefix} + "." + std::string{field};
        return core::unexpected(planError(code, kAmbiguousMigration, path,
                                          "the candidate plan or target names an unsupported "
                                          "version for one independently identified layer",
                                          expected, actual));
    };
    if (auto result = check("executionSpec", versions.executionSpec, kExecutionSpec); !result)
        return result;
    if (auto result = check("verificationSpec", versions.verificationSpec, kVerificationSpec);
        !result)
        return result;
    if (auto result =
            check("artifactBindingSpec", versions.artifactBindingSpec, kArtifactBindingSpec);
        !result)
        return result;
    if (auto result = check("quantizationSpec", versions.quantizationSpec, kQuantizationSpec);
        !result)
        return result;
    if (auto result = check("inputConfigurationSpec", versions.inputConfigurationSpec,
                            kInputConfigurationSpec);
        !result)
        return result;
    return check("replaySpec", versions.replaySpec, kReplaySpec);
}

auto validateTargetShape(const GeA1TargetConfiguration& target) -> core::Result<void> {
    if (target.name.empty()) {
        return core::unexpected(planError("gea1.plan.target.invalid", kInvalidRelation,
                                          "/target/name", "the target configuration needs a name"));
    }
    if (target.maxExpansionOperations == 0) {
        return core::unexpected(planError(
            "gea1.plan.target.invalid", kInvalidRelation, "/target/maxExpansionOperations",
            "the finite expansion guard must be positive", "> 0", "0"));
    }
    const auto& model = target.memoryModel;
    if (model.entityBytes == 0 || model.portBytes == 0 || model.stateBytes == 0 ||
        model.resourceBytes == 0 || model.operationBytes == 0 || model.branchBytes == 0 ||
        model.factBytes == 0 || model.snapshotSlotBytes == 0) {
        return core::unexpected(
            planError("gea1.plan.target.invalid", kInvalidRelation, "/target/memoryModel",
                      "every candidate memory-model term must be configured as a positive value"));
    }
    return {};
}

} // namespace cuexis::judgement::ge_a1::detail

namespace cuexis::judgement::ge_a1 {

auto preparePlan(const GeA1Plan& plan, const GeA1TargetConfiguration& target)
    -> core::Result<PreparedGeA1Plan> try {
    auto validated = detail::validatePlan(plan, target);
    if (!validated)
        return core::unexpected(std::move(validated.error()));
    auto summary = detail::buildSummary(plan, target, std::move(*validated));
    if (!summary)
        return core::unexpected(std::move(summary.error()));
    auto storage = std::make_shared<const GeA1PreflightSummary>(std::move(*summary));
    return PreparedGeA1Plan{std::move(storage)};
} catch (const std::exception&) {
    return core::unexpected(detail::planError(
        "gea1.plan.preparation_failed", detail::kInvalidRelation, "/prepare",
        "candidate plan preparation could not allocate its owning preflight result"));
} catch (...) {
    return core::unexpected(
        detail::planError("gea1.plan.preparation_failed", detail::kInvalidRelation, "/prepare",
                          "candidate plan preparation failed at its owning boundary"));
}

auto prepareInto(GeA1PlanPublication& publication, const GeA1Plan& plan,
                 const GeA1TargetConfiguration& target) -> core::Result<void> {
    auto prepared = preparePlan(plan, target);
    if (!prepared)
        return core::unexpected(std::move(prepared.error()));
    publication.active_ = std::move(*prepared);
    return {};
}

} // namespace cuexis::judgement::ge_a1
