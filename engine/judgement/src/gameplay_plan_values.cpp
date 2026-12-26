#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <exception>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

namespace {

auto valueError(const GeA1Operation& operation, std::string_view path, std::string_view code,
                std::string_view summary, std::string_view expected = {},
                std::string_view actual = {}) -> core::Error {
    return operationError(code, kInvalidRelation, path, summary, operation, expected, actual);
}

} // namespace

auto validateFiniteInstruction(const GeA1Operation& operation,
                               const std::unordered_map<std::string, const GeA1InputPort*>& ports,
                               std::string_view path) -> core::Result<void> {
    if (const auto* observe = std::get_if<GeA1Observe>(&operation.instruction)) {
        if (observe->queryId.empty()) {
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "Observe needs an explicit query result reference",
                                               "nonempty query id", "empty"));
        }
        if (!known(observe->eventType)) {
            return core::unexpected(valueError(operation, path, "gea1.plan.type.unknown",
                                               "Observe names an unknown event type"));
        }
        if (observe->portIds.empty()) {
            return core::unexpected(valueError(operation, path, "gea1.plan.type.port_missing",
                                               "Observe needs at least one logical input port",
                                               "nonempty port set", "empty"));
        }
        std::unordered_set<std::string> seenPorts;
        for (const auto& portId : observe->portIds) {
            if (portId.empty() || !seenPorts.insert(portId).second) {
                return core::unexpected(
                    valueError(operation, path, "gea1.plan.duplicate_id",
                               "Observe lists an empty or duplicate logical port",
                               "unique nonempty port id", portId));
            }
            const auto port = ports.find(portId);
            if (port == ports.end()) {
                return core::unexpected(valueError(operation, path, "gea1.plan.type.port_missing",
                                                   "Observe names an undeclared logical port",
                                                   "declared port", portId));
            }
            if (port->second->type != observe->eventType) {
                return core::unexpected(
                    valueError(operation, path, "gea1.plan.type.port",
                               "Observe event type differs from its port declaration",
                               std::to_string(static_cast<unsigned>(port->second->type)),
                               std::to_string(static_cast<unsigned>(observe->eventType))));
            }
        }
        if (!known(observe->readMode)) {
            return core::unexpected(valueError(operation, path, "gea1.plan.type.unknown",
                                               "Observe names an unknown read mode"));
        }
        if (observe->readMode == GeA1ReadMode::staticQuery) {
            auto window = validateWindow(operation, observe->shape, observe->startMs,
                                         observe->endMs, operation.logicalTimeMs, false, path);
            if (!window)
                return core::unexpected(std::move(window.error()));
        } else if (!known(observe->shape)) {
            return core::unexpected(valueError(operation, path, "gea1.plan.type.unknown",
                                               "the observation window shape is not known"));
        } else if (observe->shape == GeA1WindowShape::halfOpen) {
            if (observe->startMs > observe->endMs) {
                return core::unexpected(valueError(
                    operation, path, "gea1.plan.query.window",
                    "a half-open observation window cannot run backwards", "start <= end",
                    std::to_string(observe->startMs) + " > " + std::to_string(observe->endMs)));
            }
        } else if (observe->startMs != observe->endMs) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.query.window",
                           "a single-point observation must name exactly one point", "start == end",
                           "invalid"));
        }
        return {};
    }
    if (const auto* compare = std::get_if<GeA1AtLeast>(&operation.instruction)) {
        if (compare->resultId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "AtLeast needs an explicit result reference",
                                               "nonempty result id", "empty"));
        if (!compare->threshold) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.condition.threshold_missing",
                "AtLeast needs an explicit threshold", "non-negative integer", "missing"));
        }
        if (*compare->threshold < 0) {
            return core::unexpected(valueError(operation, path,
                                               "gea1.plan.condition.threshold_invalid",
                                               "a count threshold cannot be negative", ">= 0",
                                               std::to_string(*compare->threshold)));
        }
        if (compare->queryId.empty()) {
            return core::unexpected(valueError(operation, path, "gea1.plan.query.unbound",
                                               "AtLeast names an unbound observation query",
                                               "Observe result", "empty"));
        }
        return {};
    }
    if (const auto* compare = std::get_if<GeA1Exactly>(&operation.instruction)) {
        if (compare->resultId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "Exactly needs an explicit result reference",
                                               "nonempty result id", "empty"));
        if (!compare->threshold) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.condition.threshold_missing",
                "Exactly needs an explicit threshold", "non-negative integer", "missing"));
        }
        if (*compare->threshold < 0) {
            return core::unexpected(valueError(operation, path,
                                               "gea1.plan.condition.threshold_invalid",
                                               "a count threshold cannot be negative", ">= 0",
                                               std::to_string(*compare->threshold)));
        }
        if (compare->queryId.empty()) {
            return core::unexpected(valueError(operation, path, "gea1.plan.query.unbound",
                                               "Exactly names an unbound observation query",
                                               "Observe result", "empty"));
        }
        return {};
    }
    if (const auto* earliest = std::get_if<GeA1EarliestTime>(&operation.instruction)) {
        if (earliest->resultId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "EarliestTime needs an explicit result reference",
                                               "nonempty result id", "empty"));
        if (earliest->queryId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.query.unbound",
                                               "EarliestTime names an unbound observation query",
                                               "Observe result", "empty"));
        if (!earliest->candidateTimeMs || earliest->coverage.empty()) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.earliest.coverage_missing",
                "EarliestTime needs an explicit candidate and per-port prefix coverage proof",
                "candidate and coverage", "missing"));
        }
        std::unordered_set<std::string> coveredPorts;
        for (const auto& coverage : earliest->coverage) {
            if (coverage.portId.empty() || coverage.premiseKey.empty() ||
                !coveredPorts.insert(coverage.portId).second) {
                return core::unexpected(
                    valueError(operation, path, "gea1.plan.earliest.coverage_port",
                               "EarliestTime coverage needs unique ports and explicit premise keys",
                               "unique port and premise key", coverage.portId));
            }
            if (coverage.prefixStartMs > coverage.prefixEndMs ||
                coverage.prefixEndMs != *earliest->candidateTimeMs) {
                return core::unexpected(valueError(
                    operation, path, "gea1.plan.earliest.coverage_prefix",
                    "EarliestTime coverage must describe the prefix ending at its candidate",
                    "[lo, candidate)",
                    std::to_string(coverage.prefixStartMs) + ".." +
                        std::to_string(coverage.prefixEndMs)));
            }
            if (coverage.confirmationBoundaryMs != *earliest->candidateTimeMs) {
                return core::unexpected(
                    valueError(operation, path, "gea1.plan.earliest.coverage_boundary",
                               "EarliestTime coverage must require W[p] >= candidate",
                               std::to_string(*earliest->candidateTimeMs),
                               std::to_string(coverage.confirmationBoundaryMs)));
            }
        }
        return {};
    }
    if (const auto* subtract = std::get_if<GeA1Subtract>(&operation.instruction)) {
        if (subtract->resultId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "Subtract needs an explicit result reference",
                                               "nonempty result id", "empty"));
        for (const auto* operand : {&subtract->minuend, &subtract->target}) {
            if (!known(operand->type)) {
                return core::unexpected(
                    valueError(operation, path, "gea1.plan.type.unknown",
                               "Subtract names an unknown operand type", "timeMilliseconds",
                               std::to_string(static_cast<unsigned>(operand->type))));
            }
            if (operand->type != GeA1ValueType::timeMilliseconds) {
                return core::unexpected(valueError(
                    operation, path, "gea1.plan.value.type_mismatch",
                    "Subtract operands must have Time type",
                    std::to_string(static_cast<unsigned>(GeA1ValueType::timeMilliseconds)),
                    std::to_string(static_cast<unsigned>(operand->type))));
            }
        }
        if (subtract->minuend.constantMs)
            return core::unexpected(
                valueError(operation, path, "gea1.plan.value.operand",
                           "Subtract minuend must reference an EarliestTime Found result",
                           "result reference", "constant"));
        if (subtract->minuend.valueId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "Subtract minuend reference is empty",
                                               "nonempty result id", "empty"));
        const bool hasTargetReference = !subtract->target.valueId.empty();
        const bool hasTargetConstant = subtract->target.constantMs.has_value();
        if (!hasTargetReference && !hasTargetConstant)
            return core::unexpected(valueError(operation, path, "gea1.plan.value.target_missing",
                                               "Subtract needs an explicit target time",
                                               "result reference or constant", "missing"));
        if (hasTargetReference && hasTargetConstant)
            return core::unexpected(
                valueError(operation, path, "gea1.plan.value.operand",
                           "Subtract target cannot be both a reference and a constant",
                           "exactly one target source", "both"));
        return {};
    }
    if (const auto* match = std::get_if<GeA1Match>(&operation.instruction)) {
        if (!known(match->type)) {
            return core::unexpected(valueError(operation, path, "gea1.plan.type.unknown",
                                               "Match names an unknown value type"));
        }
        if (match->valueId.empty())
            return core::unexpected(valueError(operation, path, "gea1.plan.value.reference_missing",
                                               "Match needs an explicit value reference",
                                               "nonempty value id", "empty"));
        return {};
    }
    return core::unexpected(
        valueError(operation, path, "gea1.plan.type.unknown",
                   "finite value validation received an unsupported operation"));
}

auto validateFiniteValues(const GeA1Plan& plan, GeA1ValidationContext& context,
                          std::uint64_t maxExpansionOperations,
                          std::map<std::string, std::uint64_t>& premiseNeed)
    -> core::Result<std::unordered_map<std::string, GeA1ResultDefinition>> try {
    auto expanded = expandFinitePlan(plan, context, maxExpansionOperations);
    if (!expanded)
        return core::unexpected(std::move(expanded.error()));
    context.expanded = std::move(*expanded);

    std::unordered_map<std::string, GeA1ResultDefinition> definitions;
    std::unordered_map<std::string, const GeA1State*> stateByResultKey;
    const auto registerDefinition =
        [&](const GeA1ExpandedSite& site, const GeA1Operation& operation,
            const std::string& identity, const std::string& resultId, std::string kind,
            GeA1ValueType type, std::string queryId = {},
            std::optional<std::int64_t> threshold = std::nullopt) -> core::Result<std::string> {
        const auto& path = site.sourcePath;
        if (identity.empty()) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.value.scope",
                           "a finite value definition needs a declared owning entity scope",
                           "declared entity", operation.entityId));
        }
        if (resultId.empty()) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.value.reference_missing",
                           "a value-producing operation needs an explicit result reference",
                           "nonempty id", "empty"));
        }
        const auto key = scopedValueKey(identity, site.scopeId, resultId);
        if (definitions.contains(key)) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.value.duplicate_definition",
                "two result definitions share the same instance, call scope and result id",
                "unique definition for " + resultId, "duplicate"));
        }
        GeA1ResultDefinition definition;
        definition.resultId = resultId;
        definition.entityIdentity = identity;
        definition.scopeId = site.scopeId;
        definition.operationId = operation.id;
        definition.ruleId = operation.ruleId;
        definition.kind = std::move(kind);
        definition.type = type;
        definition.path = site.sourcePath;
        definition.expansionPath = site.expansionPath;
        definition.queryId = std::move(queryId);
        definition.threshold = threshold;
        definitions.emplace(key, std::move(definition));
        return key;
    };

    for (std::size_t blockPos = 0; blockPos < context.expanded.size(); ++blockPos) {
        for (const auto& site : context.expanded[blockPos]) {
            const auto& operation = *site.operation;
            const auto identityResult = [&]() -> core::Result<std::string> {
                if (operation.entityId.empty()) {
                    return core::unexpected(
                        valueError(operation, site.sourcePath, "gea1.plan.value.scope",
                                   "a finite value operation needs an owning instance scope",
                                   "declared entity", "empty"));
                }
                const auto entity = context.entityIdentities.find(operation.entityId);
                if (entity == context.entityIdentities.end()) {
                    return core::unexpected(
                        valueError(operation, site.sourcePath, "gea1.plan.value.scope",
                                   "a finite value operation names an unknown entity",
                                   "declared entity", operation.entityId));
                }
                return entity->second;
            };
            if (const auto* observe = std::get_if<GeA1Observe>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                auto key =
                    registerDefinition(site, operation, *identity, observe->queryId, "observe",
                                       GeA1ValueType::observationDependency, observe->queryId);
                if (!key)
                    return core::unexpected(std::move(key.error()));
                const bool hasNonemptyWindow = observe->shape == GeA1WindowShape::singlePoint ||
                                               observe->startMs < observe->endMs;
                const bool hasFoundValue = hasNonemptyWindow && observe->maxObservations > 0U;
                auto& definition = definitions.at(*key);
                definition.canBeFound = hasFoundValue;
                definition.maxObservations = observe->maxObservations;
                definition.queryShape = observe->shape;
                definition.queryStartMs = observe->startMs;
                definition.queryEndMs = observe->endMs;
                definition.queryPortIds = observe->portIds;
                std::sort(definition.queryPortIds.begin(), definition.queryPortIds.end());
                if (hasFoundValue) {
                    definition.minimumTimeMs = observe->startMs;
                    definition.maximumTimeMs = observe->shape == GeA1WindowShape::singlePoint
                                                   ? observe->startMs
                                                   : observe->endMs - 1;
                }
                for (const auto& portId : observe->portIds) {
                    const auto& port = *context.ports.at(portId);
                    auto& needed = premiseNeed[port.externalPremiseKey];
                    needed = std::max(needed, observe->maxObservations);
                    needed = std::max(needed, observe->maxOutOfOrder);
                    needed = std::max(needed, observe->confirmationLagMs);
                }
            } else if (const auto* atLeast = std::get_if<GeA1AtLeast>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                auto key = registerDefinition(site, operation, *identity, atLeast->resultId,
                                              "at_least", GeA1ValueType::boolean, atLeast->queryId,
                                              atLeast->threshold);
                if (!key)
                    return core::unexpected(std::move(key.error()));
            } else if (const auto* exactly = std::get_if<GeA1Exactly>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                auto key = registerDefinition(site, operation, *identity, exactly->resultId,
                                              "exactly", GeA1ValueType::boolean, exactly->queryId,
                                              exactly->threshold);
                if (!key)
                    return core::unexpected(std::move(key.error()));
            } else if (const auto* earliest =
                           std::get_if<GeA1EarliestTime>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                auto key = registerDefinition(site, operation, *identity, earliest->resultId,
                                              "earliest_time", GeA1ValueType::timeMilliseconds,
                                              earliest->queryId);
                if (!key)
                    return core::unexpected(std::move(key.error()));
            } else if (const auto* subtract = std::get_if<GeA1Subtract>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                auto key = registerDefinition(site, operation, *identity, subtract->resultId,
                                              "subtract", GeA1ValueType::durationMilliseconds);
                if (!key)
                    return core::unexpected(std::move(key.error()));
            } else if (const auto* read = std::get_if<GeA1ReadState>(&operation.instruction)) {
                auto identity = identityResult();
                if (!identity)
                    return core::unexpected(std::move(identity.error()));
                if (read->resultId.empty())
                    continue;
                const auto state = context.states.find(read->stateId);
                if (state == context.states.end()) {
                    return core::unexpected(
                        operationError("gea1.plan.state.missing", kInvalidRelation, site.sourcePath,
                                       "a state read result names an undeclared state", operation,
                                       {}, read->stateId));
                }
                if (read->type != state->second->type) {
                    return core::unexpected(operationError(
                        "gea1.plan.state.type", kInvalidRelation, site.sourcePath,
                        "a state read result type differs from its declaration", operation,
                        std::to_string(static_cast<unsigned>(state->second->type)),
                        std::to_string(static_cast<unsigned>(read->type))));
                }
                auto key = registerDefinition(site, operation, *identity, read->resultId,
                                              "state_read", read->type);
                if (!key)
                    return core::unexpected(std::move(key.error()));
                stateByResultKey.emplace(*key, state->second);
            }
        }
    }

    if (auto paths = validateFiniteValuePaths(plan, context, stateByResultKey, definitions); !paths)
        return core::unexpected(std::move(paths.error()));

    return definitions;
} catch (const std::exception&) {
    return core::unexpected(
        planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                  "finite value preflight could not allocate its validation state"));
} catch (...) {
    return core::unexpected(planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                                      "finite value preflight failed at its owning boundary"));
}

} // namespace cuexis::judgement::ge_a1::detail
