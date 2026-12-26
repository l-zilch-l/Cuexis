#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <exception>
#include <limits>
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

using StringSet = std::unordered_set<std::string>;
using Bindings = std::unordered_map<std::string, std::string>;

struct FactAvailability final {
    std::string entityIdentity;
    std::uint64_t ordinal{0};
};

struct PathState final {
    StringSet defined;
    StringSet found;
    StringSet provenQueries;
    StringSet availableStates;
    Bindings bindings;
    StringSet ambiguousBindings;
    std::unordered_map<std::string, FactAvailability> facts;
    std::unordered_map<std::string, std::uint64_t> lastPublication;
};

auto valueError(const GeA1Operation& operation, std::string_view path, std::string_view code,
                std::string_view summary, std::string_view expected = {},
                std::string_view actual = {}) -> core::Error {
    return operationError(code, kInvalidRelation, path, summary, operation, expected, actual);
}

auto checkedDifference(std::int64_t left, std::int64_t right, std::int64_t& result) noexcept
    -> bool {
    constexpr auto minimum = std::numeric_limits<std::int64_t>::min();
    constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
    if ((right > 0 && left < minimum + right) || (right < 0 && left > maximum + right))
        return false;
    result = left - right;
    return true;
}

auto intersectStrings(StringSet& target, const StringSet& incoming) -> void {
    for (auto it = target.begin(); it != target.end();) {
        if (incoming.contains(*it))
            ++it;
        else
            it = target.erase(it);
    }
}

auto mergePathState(std::optional<PathState>& pending, PathState incoming) -> void {
    if (!pending) {
        pending = std::move(incoming);
        return;
    }
    intersectStrings(pending->defined, incoming.defined);
    intersectStrings(pending->found, incoming.found);
    intersectStrings(pending->provenQueries, incoming.provenQueries);
    intersectStrings(pending->availableStates, incoming.availableStates);
    for (auto it = pending->bindings.begin(); it != pending->bindings.end();) {
        const auto other = incoming.bindings.find(it->first);
        if (other != incoming.bindings.end() && other->second == it->second)
            ++it;
        else
            it = pending->bindings.erase(it);
    }
    for (const auto& key : incoming.ambiguousBindings) {
        pending->ambiguousBindings.insert(key);
        pending->bindings.erase(key);
    }
    for (auto it = pending->facts.begin(); it != pending->facts.end();) {
        const auto other = incoming.facts.find(it->first);
        if (other != incoming.facts.end() &&
            other->second.entityIdentity == it->second.entityIdentity &&
            other->second.ordinal == it->second.ordinal)
            ++it;
        else
            it = pending->facts.erase(it);
    }
    for (const auto& [entity, ordinal] : incoming.lastPublication) {
        auto& current = pending->lastPublication[entity];
        current = std::max(current, ordinal);
    }
}

auto validateEarliestProof(const GeA1Operation& operation, std::string_view path,
                           const GeA1EarliestTime& earliest,
                           const GeA1ResultDefinition& queryDefinition,
                           const GeA1ValidationContext& context) -> core::Result<void> {
    if (!earliest.candidateTimeMs || earliest.coverage.empty()) {
        return core::unexpected(valueError(
            operation, path, "gea1.plan.earliest.coverage_missing",
            "EarliestTime needs an explicit candidate and per-port prefix coverage proof",
            "candidate and coverage", "missing"));
    }
    std::unordered_map<std::string, const GeA1EarliestPortCoverage*> covered;
    for (const auto& coverage : earliest.coverage) {
        if (coverage.portId.empty() || coverage.premiseKey.empty() ||
            !covered.emplace(coverage.portId, &coverage).second) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.earliest.coverage_port",
                           "EarliestTime coverage needs unique ports and explicit premise keys",
                           "unique port and premise key", coverage.portId));
        }
    }
    if (covered.size() < queryDefinition.queryPortIds.size()) {
        return core::unexpected(valueError(
            operation, path, "gea1.plan.earliest.coverage_missing",
            "EarliestTime coverage omits a port required by its Observe query",
            std::to_string(queryDefinition.queryPortIds.size()), std::to_string(covered.size())));
    }
    if (covered.size() != queryDefinition.queryPortIds.size()) {
        return core::unexpected(valueError(
            operation, path, "gea1.plan.earliest.coverage_port",
            "EarliestTime coverage contains a port unrelated to its Observe query",
            std::to_string(queryDefinition.queryPortIds.size()), std::to_string(covered.size())));
    }
    for (const auto& portId : queryDefinition.queryPortIds) {
        if (!covered.contains(portId)) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.earliest.coverage_port",
                           "EarliestTime coverage port set differs from its Observe query",
                           "declared Observe ports", portId));
        }
    }
    const auto candidate = *earliest.candidateTimeMs;
    const bool candidateInDomain = queryDefinition.canBeFound && queryDefinition.minimumTimeMs &&
                                   queryDefinition.maximumTimeMs &&
                                   candidate >= *queryDefinition.minimumTimeMs &&
                                   candidate <= *queryDefinition.maximumTimeMs;
    if (!candidateInDomain) {
        return core::unexpected(
            valueError(operation, path, "gea1.plan.earliest.coverage_candidate",
                       "EarliestTime candidate lies outside the reachable Observe time domain",
                       queryDefinition.minimumTimeMs && queryDefinition.maximumTimeMs
                           ? std::to_string(*queryDefinition.minimumTimeMs) + ".." +
                                 std::to_string(*queryDefinition.maximumTimeMs)
                           : "nonempty Found domain",
                       std::to_string(candidate)));
    }
    for (const auto& [portId, coverage] : covered) {
        if (coverage->prefixStartMs != queryDefinition.queryStartMs ||
            coverage->prefixEndMs != candidate) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.earliest.coverage_prefix",
                "EarliestTime coverage must prove the prefix from query start to candidate",
                std::to_string(queryDefinition.queryStartMs) + ".." + std::to_string(candidate),
                std::to_string(coverage->prefixStartMs) + ".." +
                    std::to_string(coverage->prefixEndMs)));
        }
        if (coverage->confirmationBoundaryMs != candidate) {
            return core::unexpected(valueError(
                operation, path, "gea1.plan.earliest.coverage_boundary",
                "EarliestTime coverage must require the port confirmation boundary at candidate",
                std::to_string(candidate), std::to_string(coverage->confirmationBoundaryMs)));
        }
        const auto port = context.ports.find(portId);
        if (port == context.ports.end() ||
            coverage->premiseKey != port->second->externalPremiseKey) {
            return core::unexpected(
                valueError(operation, path, "gea1.plan.earliest.coverage_premise",
                           "EarliestTime coverage names a different external premise than its port",
                           port == context.ports.end() ? std::string{"declared port"}
                                                       : port->second->externalPremiseKey,
                           coverage->premiseKey));
        }
    }
    return {};
}

} // namespace

auto validateFiniteValuePaths(
    const GeA1Plan& plan, const GeA1ValidationContext& context,
    const std::unordered_map<std::string, const GeA1State*>& stateByResultKey,
    std::unordered_map<std::string, GeA1ResultDefinition>& definitions) -> core::Result<void> try {

    std::vector<std::size_t> indegree(plan.body.blocks.size(), 0);
    for (const auto& block : plan.body.blocks) {
        for (const auto& branch : block.branches) {
            if (!branch.terminal)
                ++indegree[context.blockIndex.at(branch.targetBlockId)];
        }
    }
    const auto entryIndex = context.blockIndex.at(plan.body.entryBlockId);
    std::deque<std::size_t> queue;
    queue.push_back(entryIndex);
    std::vector<std::optional<PathState>> pending(plan.body.blocks.size());
    pending[entryIndex] = PathState{};
    std::size_t processed{0};

    while (!queue.empty()) {
        const auto index = queue.front();
        queue.pop_front();
        ++processed;
        if (!pending[index]) {
            return core::unexpected(
                planError("gea1.plan.preparation_failed", kInvalidRelation,
                          "/body/blocks/" + plan.body.blocks[index].id,
                          "the finite value pass could not resolve incoming path availability"));
        }
        PathState state = std::move(*pending[index]);
        const auto& block = plan.body.blocks[index];
        const GeA1Operation* matchOperation{nullptr};
        std::string matchKey;
        std::string matchResultKind;
        std::string matchQueryKey;
        std::optional<std::int64_t> matchThreshold;
        GeA1ValueType matchType{GeA1ValueType::boolean};
        struct ScopeFrame final {
            std::string scopeId;
            Bindings savedBindings;
            StringSet savedAmbiguous;
        };
        std::vector<ScopeFrame> scopes;
        const auto leaveScope = [&] {
            auto frame = std::move(scopes.back());
            scopes.pop_back();
            auto childBindings = std::move(state.bindings);
            auto childAmbiguous = std::move(state.ambiguousBindings);
            state.bindings = std::move(frame.savedBindings);
            state.ambiguousBindings = std::move(frame.savedAmbiguous);
            for (const auto& publicKey : childAmbiguous) {
                state.ambiguousBindings.insert(publicKey);
                state.bindings.erase(publicKey);
            }
            for (const auto& [publicKey, scopedKey] : childBindings) {
                if (childAmbiguous.contains(publicKey))
                    continue;
                if (state.ambiguousBindings.contains(publicKey)) {
                    state.bindings.erase(publicKey);
                    continue;
                }
                const auto inserted = state.bindings.emplace(publicKey, scopedKey);
                if (!inserted.second && inserted.first->second != scopedKey) {
                    state.bindings.erase(inserted.first);
                    state.ambiguousBindings.insert(publicKey);
                }
            }
        };
        const auto isAncestorScope = [](std::string_view ancestor, std::string_view descendant) {
            if (ancestor.empty())
                return true;
            return descendant == ancestor ||
                   (descendant.size() > ancestor.size() && descendant.starts_with(ancestor) &&
                    descendant[ancestor.size()] == '/');
        };

        for (const auto& site : context.expanded[index]) {
            while (!scopes.empty() && !isAncestorScope(scopes.back().scopeId, site.scopeId))
                leaveScope();
            if (!site.scopeId.empty() &&
                (scopes.empty() || scopes.back().scopeId != site.scopeId)) {
                scopes.push_back(ScopeFrame{site.scopeId, state.bindings, state.ambiguousBindings});
            }
            const auto& operation = *site.operation;
            const auto& path = site.sourcePath;
            const auto identityEntry = context.entityIdentities.find(operation.entityId);
            const std::string identity = identityEntry == context.entityIdentities.end()
                                             ? std::string{}
                                             : identityEntry->second;

            const auto resolve = [&](std::string_view resultId, std::string_view purpose,
                                     std::string_view missingCode) -> core::Result<std::string> {
                if (identity.empty()) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.scope",
                                   "a value reference needs a declared owning entity scope",
                                   "declared entity", operation.entityId));
                }
                if (!site.scopeId.empty()) {
                    const auto localKey = scopedValueKey(identity, site.scopeId, resultId);
                    if (definitions.contains(localKey)) {
                        if (state.defined.contains(localKey))
                            return localKey;
                        return core::unexpected(
                            valueError(operation, path, "gea1.plan.value.before_definition",
                                       "a scoped value is referenced before every path defines it",
                                       purpose, resultId));
                    }
                }
                const auto publicKey = valueKey(identity, resultId);
                if (state.ambiguousBindings.contains(publicKey)) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.value.ambiguous_binding",
                        "a named-call return is bound by more than one call instance in this scope",
                        purpose, resultId));
                }
                const auto binding = state.bindings.find(publicKey);
                if (binding != state.bindings.end()) {
                    if (state.defined.contains(binding->second))
                        return binding->second;
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.before_definition",
                                   "a value binding is not defined on every incoming path", purpose,
                                   resultId));
                }
                if (definitions.contains(publicKey)) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.before_definition",
                                   "a value is referenced before every execution path defines it",
                                   purpose, resultId));
                }
                bool sameIdentity{false};
                bool otherIdentity{false};
                for (const auto& [key, definition] : definitions) {
                    (void)key;
                    if (definition.resultId != resultId)
                        continue;
                    if (definition.entityIdentity == identity)
                        sameIdentity = true;
                    else
                        otherIdentity = true;
                }
                if (sameIdentity) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.before_definition",
                                   "a scoped value is not bound on the current execution path",
                                   purpose, resultId));
                }
                if (otherIdentity) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.value.scope",
                        "a value reference crosses entity instance scopes", identity, resultId));
                }
                return core::unexpected(
                    valueError(operation, path, std::string{missingCode},
                               "a finite value reference is not declared in this entity instance",
                               purpose, resultId));
            };

            const auto insertResult = [&](std::string_view resultId) -> core::Result<std::string> {
                if (identity.empty()) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.scope",
                                   "a result definition needs a declared owning entity scope",
                                   "declared entity", operation.entityId));
                }
                const auto key = scopedValueKey(identity, site.scopeId, resultId);
                if (!definitions.contains(key)) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.preparation_failed",
                                   "the finite value pass did not register a result definition",
                                   "registered", resultId));
                }
                if (!state.defined.insert(key).second) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.duplicate_definition",
                                   "a result is defined more than once along one execution path",
                                   "one definition source", resultId));
                }
                state.bindings[valueKey(identity, resultId)] = key;
                return key;
            };

            const auto observationDefinition =
                [&](std::string_view queryId) -> core::Result<std::string> {
                auto queryKey = resolve(queryId, "observation query", "gea1.plan.query.unbound");
                if (!queryKey)
                    return core::unexpected(std::move(queryKey.error()));
                const auto& query = definitions.at(*queryKey);
                if (query.kind != "observe" || query.type != GeA1ValueType::observationDependency) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.value.type_mismatch",
                        "a query reference must name an Observe result",
                        std::to_string(static_cast<unsigned>(GeA1ValueType::observationDependency)),
                        std::to_string(static_cast<unsigned>(query.type))));
                }
                return *queryKey;
            };

            const auto validateTimeReference = [&](const GeA1TimeSource& source,
                                                   std::string_view purpose) -> core::Result<void> {
                if (source.kind == GeA1TimeSourceKind::inputTime) {
                    auto queryKey = observationDefinition(source.reference);
                    if (!queryKey)
                        return core::unexpected(std::move(queryKey.error()));
                    if (!definitions.at(*queryKey).canBeFound ||
                        !state.provenQueries.contains(*queryKey)) {
                        return core::unexpected(valueError(
                            operation, path, "gea1.plan.value.found_required",
                            "an input-time source needs a Found proof on every reachable path",
                            purpose, source.reference));
                    }
                } else if (source.kind == GeA1TimeSourceKind::resultTime) {
                    auto resultKey =
                        resolve(source.reference, purpose, "gea1.plan.time.reference_missing");
                    if (!resultKey)
                        return core::unexpected(std::move(resultKey.error()));
                    const auto& definition = definitions.at(*resultKey);
                    if (definition.type != GeA1ValueType::timeMilliseconds) {
                        return core::unexpected(valueError(
                            operation, path, "gea1.plan.time.type_mismatch",
                            "a result logical-time source must name a Time result",
                            std::to_string(static_cast<unsigned>(GeA1ValueType::timeMilliseconds)),
                            std::to_string(static_cast<unsigned>(definition.type))));
                    }
                    if (!state.found.contains(*resultKey)) {
                        return core::unexpected(
                            valueError(operation, path, "gea1.plan.value.found_required",
                                       "a result-time source must be Found on every reachable path",
                                       purpose, source.reference));
                    }
                }
                return {};
            };

            if (const auto* observe = std::get_if<GeA1Observe>(&operation.instruction)) {
                if (auto valid = insertResult(observe->queryId); !valid)
                    return core::unexpected(std::move(valid.error()));
            } else if (const auto* atLeast = std::get_if<GeA1AtLeast>(&operation.instruction)) {
                auto queryKey = observationDefinition(atLeast->queryId);
                if (!queryKey)
                    return core::unexpected(std::move(queryKey.error()));
                const auto& query = definitions.at(*queryKey);
                if (!atLeast->threshold || *atLeast->threshold < 0)
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.condition.threshold_invalid",
                                   "AtLeast threshold must be a non-negative integer"));
                if (static_cast<std::uint64_t>(*atLeast->threshold) > query.maxObservations) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.condition.threshold_exceeds_observations",
                        "AtLeast threshold exceeds the finite observation upper bound",
                        "<= " + std::to_string(query.maxObservations),
                        std::to_string(*atLeast->threshold)));
                }
                auto resultKey = insertResult(atLeast->resultId);
                if (!resultKey)
                    return core::unexpected(std::move(resultKey.error()));
                definitions.at(*resultKey).queryKey = *queryKey;
            } else if (const auto* exactly = std::get_if<GeA1Exactly>(&operation.instruction)) {
                auto queryKey = observationDefinition(exactly->queryId);
                if (!queryKey)
                    return core::unexpected(std::move(queryKey.error()));
                const auto& query = definitions.at(*queryKey);
                if (!exactly->threshold || *exactly->threshold < 0)
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.condition.threshold_invalid",
                                   "Exactly threshold must be a non-negative integer"));
                if (static_cast<std::uint64_t>(*exactly->threshold) > query.maxObservations) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.condition.threshold_exceeds_observations",
                        "Exactly threshold exceeds the finite observation upper bound",
                        "<= " + std::to_string(query.maxObservations),
                        std::to_string(*exactly->threshold)));
                }
                auto resultKey = insertResult(exactly->resultId);
                if (!resultKey)
                    return core::unexpected(std::move(resultKey.error()));
                definitions.at(*resultKey).queryKey = *queryKey;
            } else if (const auto* earliest =
                           std::get_if<GeA1EarliestTime>(&operation.instruction)) {
                auto queryKey = observationDefinition(earliest->queryId);
                if (!queryKey)
                    return core::unexpected(std::move(queryKey.error()));
                const auto& query = definitions.at(*queryKey);
                if (auto proof = validateEarliestProof(operation, path, *earliest, query, context);
                    !proof)
                    return core::unexpected(std::move(proof.error()));
                auto resultKey = insertResult(earliest->resultId);
                if (!resultKey)
                    return core::unexpected(std::move(resultKey.error()));
                auto& result = definitions.at(*resultKey);
                result.queryKey = *queryKey;
                result.minimumTimeMs = query.minimumTimeMs;
                result.maximumTimeMs = query.maximumTimeMs;
                result.canBeFound = query.canBeFound;
            } else if (const auto* subtract = std::get_if<GeA1Subtract>(&operation.instruction)) {
                auto minuendKey = resolve(subtract->minuend.valueId, "Subtract minuend",
                                          "gea1.plan.value.reference_missing");
                if (!minuendKey)
                    return core::unexpected(std::move(minuendKey.error()));
                const auto& minuend = definitions.at(*minuendKey);
                if (minuend.type != GeA1ValueType::timeMilliseconds) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.value.type_mismatch",
                        "Subtract minuend must have Time type",
                        std::to_string(static_cast<unsigned>(GeA1ValueType::timeMilliseconds)),
                        std::to_string(static_cast<unsigned>(minuend.type))));
                }
                if (minuend.kind != "earliest_time" || !state.found.contains(*minuendKey))
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.found_required",
                                   "Subtract minuend needs an EarliestTime result on a Found path",
                                   "Found EarliestTime", subtract->minuend.valueId));
                std::int64_t targetMinimum{0};
                std::int64_t targetMaximum{0};
                if (subtract->target.constantMs) {
                    targetMinimum = *subtract->target.constantMs;
                    targetMaximum = targetMinimum;
                } else {
                    auto targetKey = resolve(subtract->target.valueId, "Subtract target",
                                             "gea1.plan.value.reference_missing");
                    if (!targetKey)
                        return core::unexpected(std::move(targetKey.error()));
                    const auto& target = definitions.at(*targetKey);
                    if (target.type != GeA1ValueType::timeMilliseconds) {
                        return core::unexpected(valueError(
                            operation, path, "gea1.plan.value.type_mismatch",
                            "Subtract target must have Time type",
                            std::to_string(static_cast<unsigned>(GeA1ValueType::timeMilliseconds)),
                            std::to_string(static_cast<unsigned>(target.type))));
                    }
                    if (!state.found.contains(*targetKey))
                        return core::unexpected(valueError(
                            operation, path, "gea1.plan.value.found_required",
                            "Subtract target needs a Found Time result on every reachable path",
                            "Found Time", subtract->target.valueId));
                    if (!target.minimumTimeMs || !target.maximumTimeMs)
                        return core::unexpected(
                            valueError(operation, path, "gea1.plan.value.found_required",
                                       "Subtract target has no recoverable time range",
                                       "time range", subtract->target.valueId));
                    targetMinimum = *target.minimumTimeMs;
                    targetMaximum = *target.maximumTimeMs;
                }
                if (!minuend.minimumTimeMs || !minuend.maximumTimeMs)
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.found_required",
                                   "Subtract minuend has no recoverable time range", "time range",
                                   subtract->minuend.valueId));
                std::int64_t minimum{0};
                std::int64_t maximum{0};
                if (!checkedDifference(*minuend.minimumTimeMs, targetMaximum, minimum) ||
                    !checkedDifference(*minuend.maximumTimeMs, targetMinimum, maximum)) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.range_overflow",
                                   "Subtract worst-case duration range overflows int64",
                                   "int64 range", "overflow"));
                }
                auto resultKey = insertResult(subtract->resultId);
                if (!resultKey)
                    return core::unexpected(std::move(resultKey.error()));
                auto& result = definitions.at(*resultKey);
                result.minimumDurationMs = minimum;
                result.maximumDurationMs = maximum;
            } else if (const auto* read = std::get_if<GeA1ReadState>(&operation.instruction)) {
                if (!state.availableStates.contains(read->stateId)) {
                    return core::unexpected(valueError(operation, path, "gea1.plan.state.path",
                                                       "a state read requires its writer to finish "
                                                       "on every incoming execution path",
                                                       "written state on current path",
                                                       read->stateId));
                }
                if (!read->resultId.empty()) {
                    if (auto valid = insertResult(read->resultId); !valid)
                        return core::unexpected(std::move(valid.error()));
                }
            } else if (const auto* write = std::get_if<GeA1WriteState>(&operation.instruction)) {
                if (write->value.kind == GeA1ValueSourceKind::result) {
                    auto valueKeyResult = resolve(write->value.resultId, "state payload",
                                                  "gea1.plan.value.reference_missing");
                    if (!valueKeyResult)
                        return core::unexpected(std::move(valueKeyResult.error()));
                    const auto& definition = definitions.at(*valueKeyResult);
                    if (definition.type != write->value.type) {
                        return core::unexpected(
                            valueError(operation, path, "gea1.plan.value.type_mismatch",
                                       "a state payload reference differs from its declared type",
                                       std::to_string(static_cast<unsigned>(write->value.type)),
                                       std::to_string(static_cast<unsigned>(definition.type))));
                    }
                }
                if (auto time = validateTimeReference(write->logicalTime, "state logical time");
                    !time)
                    return core::unexpected(std::move(time.error()));
                state.availableStates.insert(write->stateId);
            } else if (const auto* match = std::get_if<GeA1Match>(&operation.instruction)) {
                auto resolvedMatch =
                    resolve(match->valueId, "Match value", "gea1.plan.value.reference_missing");
                if (!resolvedMatch)
                    return core::unexpected(std::move(resolvedMatch.error()));
                const auto& definition = definitions.at(*resolvedMatch);
                if (definition.type != match->type) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.type_mismatch",
                                   "Match value type disagrees with its definition",
                                   std::to_string(static_cast<unsigned>(match->type)),
                                   std::to_string(static_cast<unsigned>(definition.type))));
                }
                if (match->type == GeA1ValueType::stateValue &&
                    !stateByResultKey.contains(*resolvedMatch)) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.value.type_mismatch",
                                   "a state Match needs a state-read result definition",
                                   "state result", match->valueId));
                }
                matchOperation = &operation;
                matchKey = *resolvedMatch;
                matchType = match->type;
                matchResultKind = definition.kind;
                matchQueryKey = definition.queryKey;
                matchThreshold = definition.threshold;
            } else if (const auto* commit = std::get_if<GeA1CommitFact>(&operation.instruction)) {
                if (identity.empty()) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.state.scope",
                                   "a committed fact needs an owning entity scope",
                                   "declared entity", "empty"));
                }
                if (commit->payload.kind == GeA1ValueSourceKind::result) {
                    auto payloadKey = resolve(commit->payload.resultId, "fact payload",
                                              "gea1.plan.value.reference_missing");
                    if (!payloadKey)
                        return core::unexpected(std::move(payloadKey.error()));
                    const auto& definition = definitions.at(*payloadKey);
                    if (definition.type != commit->payload.type) {
                        return core::unexpected(
                            valueError(operation, path, "gea1.plan.value.type_mismatch",
                                       "a fact payload reference differs from its declared type",
                                       std::to_string(static_cast<unsigned>(commit->payload.type)),
                                       std::to_string(static_cast<unsigned>(definition.type))));
                    }
                }
                if (auto time = validateTimeReference(commit->logicalTime, "fact logical time");
                    !time)
                    return core::unexpected(std::move(time.error()));
                if (commit->publicationOrdinal == 0) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.publication.order",
                        "a committed fact needs a positive publication ordinal", ">= 1", "0"));
                }
                auto& last = state.lastPublication[identity];
                if (last != 0 && commit->publicationOrdinal <= last) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.publication.order",
                        "publication ordinals must strictly increase along one entity path",
                        "> " + std::to_string(last), std::to_string(commit->publicationOrdinal)));
                }
                last = commit->publicationOrdinal;
                state.facts[commit->factId] =
                    FactAvailability{identity, commit->publicationOrdinal};
            } else if (const auto* feedback =
                           std::get_if<GeA1EmitFeedback>(&operation.instruction)) {
                if (identity.empty()) {
                    return core::unexpected(valueError(operation, path, "gea1.plan.state.scope",
                                                       "feedback needs an owning entity scope",
                                                       "declared entity", "empty"));
                }
                const auto fact = state.facts.find(feedback->factId);
                if (fact == state.facts.end()) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.feedback.path",
                        "feedback references a fact that was not committed earlier on every "
                        "reachable path",
                        "committed fact on same path", feedback->factId));
                }
                if (fact->second.entityIdentity != identity) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.state.scope",
                                   "feedback cannot cross from one entity scope to another",
                                   identity, fact->second.entityIdentity));
                }
                if (feedback->publicationOrdinal == 0) {
                    return core::unexpected(
                        valueError(operation, path, "gea1.plan.publication.order",
                                   "feedback needs a positive publication ordinal", ">= 1", "0"));
                }
                if (feedback->publicationOrdinal <= fact->second.ordinal) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.feedback.order",
                        "feedback must follow its fact with a greater publication ordinal",
                        "> " + std::to_string(fact->second.ordinal),
                        std::to_string(feedback->publicationOrdinal)));
                }
                auto& last = state.lastPublication[identity];
                if (last != 0 && feedback->publicationOrdinal <= last) {
                    return core::unexpected(valueError(
                        operation, path, "gea1.plan.publication.order",
                        "publication ordinals must strictly increase along one entity path",
                        "> " + std::to_string(last), std::to_string(feedback->publicationOrdinal)));
                }
                last = feedback->publicationOrdinal;
            }
        }
        while (!scopes.empty())
            leaveScope();

        for (const auto& branch : block.branches) {
            if (matchOperation != nullptr) {
                bool labelAllowed{false};
                bool domainKnown{true};
                if (matchType == GeA1ValueType::boolean) {
                    labelAllowed = branch.label == GeA1MatchLabel::booleanTrue ||
                                   branch.label == GeA1MatchLabel::booleanFalse ||
                                   branch.label == GeA1MatchLabel::booleanGap;
                } else if (matchType == GeA1ValueType::timeMilliseconds) {
                    labelAllowed = branch.label == GeA1MatchLabel::timeFound ||
                                   branch.label == GeA1MatchLabel::timeEmpty ||
                                   branch.label == GeA1MatchLabel::timeGap;
                } else if (matchType == GeA1ValueType::stateValue) {
                    const auto stateEntry = stateByResultKey.find(matchKey);
                    if (stateEntry == stateByResultKey.end()) {
                        domainKnown = false;
                    } else {
                        const auto& labels = stateEntry->second->matchLabels;
                        domainKnown = !labels.empty() &&
                                      std::all_of(labels.begin(), labels.end(), [](auto label) {
                                          return label == GeA1MatchLabel::stateOff ||
                                                 label == GeA1MatchLabel::stateOn ||
                                                 label == GeA1MatchLabel::stateGap;
                                      });
                        labelAllowed =
                            std::find(labels.begin(), labels.end(), branch.label) != labels.end();
                    }
                } else {
                    domainKnown = false;
                }
                if (domainKnown && !labelAllowed) {
                    return core::unexpected(
                        operationError("gea1.plan.match.label", kInvalidRelation,
                                       "/body/blocks/" + block.id + "/branches/" + branch.id,
                                       "a Match branch label is outside the matched result domain",
                                       *matchOperation));
                }
            }
            PathState outgoing = state;
            if (matchOperation != nullptr && !matchQueryKey.empty()) {
                const bool provesFound =
                    matchType == GeA1ValueType::boolean &&
                    ((branch.label == GeA1MatchLabel::booleanTrue &&
                      (matchResultKind == "at_least" || matchResultKind == "exactly") &&
                      matchThreshold && *matchThreshold > 0) ||
                     (branch.label == GeA1MatchLabel::booleanFalse &&
                      matchResultKind == "exactly" && matchThreshold && *matchThreshold == 0));
                const auto queryDefinition = definitions.find(matchQueryKey);
                if (provesFound && queryDefinition != definitions.end() &&
                    queryDefinition->second.canBeFound)
                    outgoing.provenQueries.insert(matchQueryKey);
            }
            if (matchOperation != nullptr && matchType == GeA1ValueType::timeMilliseconds &&
                branch.label == GeA1MatchLabel::timeFound) {
                const auto resultDefinition = definitions.find(matchKey);
                if (resultDefinition != definitions.end() && resultDefinition->second.canBeFound) {
                    outgoing.found.insert(matchKey);
                    if (!matchQueryKey.empty())
                        outgoing.provenQueries.insert(matchQueryKey);
                }
            }
            if (branch.terminal)
                continue;
            const auto target = context.blockIndex.at(branch.targetBlockId);
            mergePathState(pending[target], std::move(outgoing));
            if (--indegree[target] == 0)
                queue.push_back(target);
        }
    }
    if (processed != plan.body.blocks.size()) {
        return core::unexpected(
            planError("gea1.plan.preparation_failed", kInvalidRelation, "/body/blocks",
                      "the finite value pass did not reach every declared block"));
    }
    if (auto dispatch = validateFiniteDispatch(plan, context, stateByResultKey, definitions);
        !dispatch)
        return core::unexpected(std::move(dispatch.error()));
    return {};
} catch (const std::exception&) {
    return core::unexpected(
        planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                  "finite value path preflight could not allocate its validation state"));
} catch (...) {
    return core::unexpected(planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                                      "finite value path preflight failed at its owning boundary"));
}

} // namespace cuexis::judgement::ge_a1::detail