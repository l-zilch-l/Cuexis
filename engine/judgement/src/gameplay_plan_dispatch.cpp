#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

namespace {

auto valueError(const GeA1Operation& operation, std::string_view path, std::string_view code,
                std::string_view summary, std::string_view expected = {},
                std::string_view actual = {}) -> core::Error {
    return operationError(code, kInvalidRelation, path, summary, operation, expected, actual);
}

auto requiredMatchLabels(GeA1ValueType type) -> std::vector<GeA1MatchLabel> {
    if (type == GeA1ValueType::boolean) {
        return {GeA1MatchLabel::booleanTrue, GeA1MatchLabel::booleanFalse,
                GeA1MatchLabel::booleanGap};
    }
    if (type == GeA1ValueType::timeMilliseconds) {
        return {GeA1MatchLabel::timeFound, GeA1MatchLabel::timeEmpty, GeA1MatchLabel::timeGap};
    }
    return {};
}

auto stateLabel(GeA1MatchLabel label) noexcept -> bool {
    return label == GeA1MatchLabel::stateOff || label == GeA1MatchLabel::stateOn ||
           label == GeA1MatchLabel::stateGap;
}

auto sortedLabelNames(const std::vector<GeA1MatchLabel>& labels) -> std::string {
    auto values = labels;
    std::sort(values.begin(), values.end(), [](auto left, auto right) {
        return static_cast<unsigned>(left) < static_cast<unsigned>(right);
    });
    std::string result;
    for (const auto label : values) {
        if (!result.empty())
            result.push_back(',');
        result += std::to_string(static_cast<unsigned>(label));
    }
    return result;
}

auto stateMatchLabels(const GeA1ValidationContext& context,
                      const std::unordered_map<std::string, const GeA1State*>& stateByResultKey,
                      const std::unordered_map<std::string, GeA1ResultDefinition>& definitions,
                      const GeA1Operation& matchOperation, const GeA1ExpandedSite& site,
                      std::string_view matchValueId) -> core::Result<std::vector<GeA1MatchLabel>> {
    const auto identity = context.entityIdentities.find(matchOperation.entityId);
    if (identity == context.entityIdentities.end()) {
        return core::unexpected(valueError(matchOperation, site.sourcePath, "gea1.plan.value.scope",
                                           "a state Match needs a declared owning entity"));
    }
    const auto localKey = scopedValueKey(identity->second, site.scopeId, matchValueId);
    auto state = stateByResultKey.find(localKey);
    if (state == stateByResultKey.end()) {
        for (const auto& [key, candidate] : stateByResultKey) {
            const auto definition = definitions.find(key);
            if (definition == definitions.end())
                continue;
            if (definition->second.entityIdentity == identity->second &&
                definition->second.resultId == matchValueId) {
                state = stateByResultKey.find(key);
                (void)candidate;
                break;
            }
        }
    }
    if (state == stateByResultKey.end()) {
        return core::unexpected(valueError(matchOperation, site.sourcePath, "gea1.plan.value.type",
                                           "a state Match must reference a state-read result",
                                           "state result", matchValueId));
    }
    const auto& labels = state->second->matchLabels;
    if (labels.empty()) {
        return core::unexpected(valueError(matchOperation, site.sourcePath,
                                           "gea1.plan.match.domain",
                                           "a matched state needs an explicit finite label domain",
                                           "nonempty state labels", "empty"));
    }
    std::unordered_set<unsigned> seen;
    for (const auto label : labels) {
        if (!known(label) || !stateLabel(label) ||
            !seen.insert(static_cast<unsigned>(label)).second) {
            return core::unexpected(valueError(
                matchOperation, site.sourcePath, "gea1.plan.match.domain",
                "a state Match domain must contain unique finite state labels",
                "stateOff/stateOn/stateGap", std::to_string(static_cast<unsigned>(label))));
        }
    }
    return labels;
}

} // namespace

auto validateFiniteDispatch(
    const GeA1Plan& plan, const GeA1ValidationContext& context,
    const std::unordered_map<std::string, const GeA1State*>& stateByResultKey,
    const std::unordered_map<std::string, GeA1ResultDefinition>& definitions)
    -> core::Result<void> try {
    std::unordered_set<std::string> usedPredicates;
    for (std::size_t blockPos = 0; blockPos < plan.body.blocks.size(); ++blockPos) {
        const auto& block = plan.body.blocks[blockPos];
        const GeA1ExpandedSite* matchSite{nullptr};
        const GeA1Operation* matchOperation{nullptr};
        std::size_t matchCount{0};
        for (std::size_t index = 0; index < context.expanded[blockPos].size(); ++index) {
            const auto& site = context.expanded[blockPos][index];
            if (!std::holds_alternative<GeA1Match>(site.operation->instruction))
                continue;
            ++matchCount;
            matchSite = &site;
            matchOperation = site.operation;
            if (index + 1U != context.expanded[blockPos].size()) {
                return core::unexpected(
                    operationError("gea1.plan.match.order", kInvalidRelation, site.sourcePath,
                                   "Match(v) must be the final operation in its dispatch block",
                                   *site.operation, "final operation", "followed by operations"));
            }
        }
        if (matchCount > 1U) {
            return core::unexpected(
                operationError("gea1.plan.match.duplicate", kInvalidRelation,
                               "/body/blocks/" + block.id + "/operations",
                               "a dispatch block cannot contain more than one Match(v) operation",
                               *matchOperation, "one Match(v)", std::to_string(matchCount)));
        }
        if (matchOperation == nullptr) {
            if (block.branches.size() > 1U) {
                return core::unexpected(
                    planError("gea1.plan.control.multiple_successors", kInvalidRelation,
                              "/body/blocks/" + block.id + "/branches",
                              "without Match(v), a block can name at most one unconditional edge",
                              "one successor, one explicit terminal branch, or no branch",
                              std::to_string(block.branches.size())));
            }
            for (const auto& branch : block.branches) {
                const auto path = "/body/blocks/" + block.id + "/branches/" + branch.id;
                if (!branch.predicateId.empty()) {
                    return core::unexpected(
                        planError("gea1.plan.match.unbound", kInvalidRelation, path,
                                  "a predicated branch needs a Match(v) in its block"));
                }
                if (branch.label != GeA1MatchLabel::unlabeled) {
                    return core::unexpected(planError(
                        "gea1.plan.match.unconditional_label", kInvalidRelation, path,
                        "an unconditional edge cannot carry a finite Match label", "unlabeled",
                        std::to_string(static_cast<unsigned>(branch.label))));
                }
                if (branch.terminal) {
                    if (!branch.targetBlockId.empty()) {
                        return core::unexpected(planError(
                            "gea1.plan.match.termination", kInvalidRelation, path,
                            "an explicit terminal branch cannot also name a successor block",
                            "empty target", branch.targetBlockId));
                    }
                } else if (branch.targetBlockId.empty() ||
                           !context.blockIndex.contains(branch.targetBlockId)) {
                    return core::unexpected(
                        planError("gea1.plan.target.missing", kInvalidRelation, path,
                                  "an unconditional successor must name a declared target block",
                                  "declared target or explicit terminal", branch.targetBlockId));
                }
            }
            continue;
        }

        const auto& match = std::get<GeA1Match>(matchOperation->instruction);
        auto expectedLabels = requiredMatchLabels(match.type);
        if (match.type == GeA1ValueType::stateValue) {
            auto stateLabels = stateMatchLabels(context, stateByResultKey, definitions,
                                                *matchOperation, *matchSite, match.valueId);
            if (!stateLabels)
                return core::unexpected(std::move(stateLabels.error()));
            expectedLabels = std::move(*stateLabels);
        }
        if (expectedLabels.empty()) {
            return core::unexpected(
                valueError(*matchOperation, matchSite->sourcePath, "gea1.plan.value.type",
                           "Match(v) supports only boolean, time or finite state results",
                           "finite domain", std::to_string(static_cast<unsigned>(match.type))));
        }

        std::unordered_set<unsigned> seenLabels;
        std::unordered_set<std::string> seenPredicates;
        for (const auto& branch : block.branches) {
            const auto path = "/body/blocks/" + block.id + "/branches/" + branch.id;
            if (branch.predicateId.empty()) {
                return core::unexpected(operationError(
                    "gea1.plan.match.predicate_missing", kInvalidRelation, path,
                    "every Match branch needs an explicit predicate reference", *matchOperation));
            }
            if (std::find(expectedLabels.begin(), expectedLabels.end(), branch.label) ==
                expectedLabels.end()) {
                return core::unexpected(operationError(
                    "gea1.plan.match.label", kInvalidRelation, path,
                    "a Match branch label is outside the matched result domain", *matchOperation));
            }
            if (!seenLabels.insert(static_cast<unsigned>(branch.label)).second) {
                return core::unexpected(operationError(
                    "gea1.plan.match.duplicate_label", kInvalidRelation, path,
                    "two Match branches cover the same result label", *matchOperation));
            }
            if (!seenPredicates.insert(branch.predicateId).second) {
                return core::unexpected(operationError(
                    "gea1.plan.match.duplicate_predicate", kInvalidRelation, path,
                    "two Match branches repeat the same predicate reference", *matchOperation));
            }
            if (branch.terminal) {
                if (!branch.targetBlockId.empty()) {
                    return core::unexpected(
                        operationError("gea1.plan.match.termination", kInvalidRelation, path,
                                       "a terminal Match branch cannot also name a successor block",
                                       *matchOperation, "empty target", branch.targetBlockId));
                }
            } else if (branch.targetBlockId.empty() ||
                       !context.blockIndex.contains(branch.targetBlockId)) {
                return core::unexpected(operationError(
                    "gea1.plan.target.missing", kInvalidRelation, path,
                    "a nonterminal Match branch must name a declared successor block",
                    *matchOperation, "declared target or terminal branch", branch.targetBlockId));
            }
            const auto predicate = context.predicates.find(branch.predicateId);
            if (predicate == context.predicates.end()) {
                return core::unexpected(
                    operationError("gea1.plan.match.predicate_undeclared", kInvalidRelation, path,
                                   "a Match branch names a predicate without a body declaration",
                                   *matchOperation, "declared predicate", branch.predicateId));
            }
            if (!usedPredicates.insert(branch.predicateId).second) {
                return core::unexpected(operationError(
                    "gea1.plan.match.duplicate_predicate", kInvalidRelation, path,
                    "two Match branches reuse the same predicate declaration", *matchOperation,
                    "one branch per predicate", branch.predicateId));
            }
            if (predicate->second->entityId != matchOperation->entityId) {
                return core::unexpected(operationError(
                    "gea1.plan.match.predicate_scope", kInvalidRelation, path,
                    "a Match predicate belongs to another entity instance", *matchOperation,
                    matchOperation->entityId, predicate->second->entityId));
            }
            if (predicate->second->valueId != match.valueId) {
                return core::unexpected(
                    operationError("gea1.plan.match.predicate_value", kInvalidRelation, path,
                                   "a Match predicate binds a different matched value",
                                   *matchOperation, match.valueId, predicate->second->valueId));
            }
            if (predicate->second->label != branch.label) {
                return core::unexpected(operationError(
                    "gea1.plan.match.predicate_label", kInvalidRelation, path,
                    "a Match predicate declares a different label than its branch", *matchOperation,
                    std::to_string(static_cast<unsigned>(predicate->second->label)),
                    std::to_string(static_cast<unsigned>(branch.label))));
            }
        }
        for (const auto label : expectedLabels) {
            if (!seenLabels.contains(static_cast<unsigned>(label))) {
                return core::unexpected(operationError(
                    "gea1.plan.match.incomplete", kInvalidRelation,
                    "/body/blocks/" + block.id + "/branches",
                    "Match(v) does not bind every possible result label exactly once",
                    *matchOperation, "complete unique label set",
                    sortedLabelNames(expectedLabels)));
            }
        }
    }
    for (const auto& predicate : plan.body.predicates) {
        if (!usedPredicates.contains(predicate.id)) {
            return core::unexpected(
                planError("gea1.plan.match.predicate_unused", kInvalidRelation,
                          "/body/predicates/" + predicate.id,
                          "a Match predicate declaration is not bound to any branch"));
        }
    }
    return {};
} catch (const std::exception&) {
    return core::unexpected(
        planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                  "finite dispatch preflight could not allocate its validation state"));
} catch (...) {
    return core::unexpected(planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                                      "finite dispatch preflight failed at its owning boundary"));
}

} // namespace cuexis::judgement::ge_a1::detail