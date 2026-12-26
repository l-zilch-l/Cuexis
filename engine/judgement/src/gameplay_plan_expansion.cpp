#include "gameplay_plan_internal.hpp"

#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

auto expandFinitePlan(const GeA1Plan& plan, const GeA1ValidationContext& context,
                      std::uint64_t maxExpansionOperations)
    -> core::Result<std::vector<std::vector<GeA1ExpandedSite>>> try {
    std::vector<std::vector<GeA1ExpandedSite>> expanded(plan.body.blocks.size());
    std::uint64_t totalExpanded{0};
    struct ExpansionFrame final {
        const std::vector<GeA1Operation>* operations;
        std::size_t nextOperation;
        std::string ruleId;
        std::string sourcePath;
        std::string expansionPath;
        std::string scopeId;
    };

    for (std::size_t blockPos = 0; blockPos < plan.body.blocks.size(); ++blockPos) {
        std::vector<ExpansionFrame> frames;
        std::unordered_set<std::string> activeRules;
        std::uint64_t callOrdinal{0};
        std::uint64_t expansionOrdinal{0};
        frames.push_back(
            ExpansionFrame{&plan.body.blocks[blockPos].operations,
                           0,
                           {},
                           "/body/blocks/" + plan.body.blocks[blockPos].id + "/operations",
                           "block:" + plan.body.blocks[blockPos].id,
                           {}});
        while (!frames.empty()) {
            auto& frame = frames.back();
            if (frame.nextOperation >= frame.operations->size()) {
                if (!frame.ruleId.empty())
                    activeRules.erase(frame.ruleId);
                frames.pop_back();
                continue;
            }
            const auto operationIndex = frame.nextOperation++;
            const auto& operation = (*frame.operations)[operationIndex];
            const auto sourcePath = frame.sourcePath + "/" + std::to_string(operationIndex);
            if (const auto* call = std::get_if<GeA1CallRule>(&operation.instruction)) {
                const auto rule = context.namedRules.find(call->ruleId);
                if (rule == context.namedRules.end()) {
                    return core::unexpected(operationError(
                        "gea1.plan.operation.unknown", kUnknownCapability, sourcePath,
                        "a named call targets an unknown rule", operation, {}, call->ruleId,
                        call->ruleId, "review.unknown_call"));
                }
                if (!activeRules.insert(call->ruleId).second) {
                    return core::unexpected(
                        operationError("gea1.plan.operation.recursion", kNonTerminatingSource,
                                       sourcePath, "named calls form a recursion cycle", operation,
                                       "acyclic call graph", "cycle"));
                }
                ++callOrdinal;
                const auto token = "call." + std::to_string(callOrdinal) + ":" + call->ruleId;
                const auto blockScope = "block:" + plan.body.blocks[blockPos].id;
                const auto childScope =
                    frame.scopeId.empty() ? blockScope + "/" + token : frame.scopeId + "/" + token;
                frames.push_back(ExpansionFrame{&rule->second->operations, 0, call->ruleId,
                                                "/body/namedRules/" + call->ruleId + "/operations",
                                                frame.expansionPath + "/" + token, childScope});
                continue;
            }
            if (totalExpanded >= maxExpansionOperations) {
                return core::unexpected(planError(
                    "gea1.plan.expansion.limit", kBudgetExceeded, "/target/maxExpansionOperations",
                    "named-call expansion exceeded the finite candidate preflight guard",
                    "<= " + std::to_string(maxExpansionOperations),
                    "> " + std::to_string(maxExpansionOperations)));
            }
            auto expansionPath = frame.expansionPath + "/op." + std::to_string(expansionOrdinal) +
                                 ":" + operation.id;
            expanded[blockPos].push_back(GeA1ExpandedSite{
                &operation, sourcePath, std::move(expansionPath), frame.scopeId, expansionOrdinal});
            ++expansionOrdinal;
            ++totalExpanded;
        }
    }
    return expanded;
} catch (const std::exception&) {
    return core::unexpected(
        planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                  "finite named-call expansion could not allocate its validation state"));
} catch (...) {
    return core::unexpected(planError("gea1.plan.preparation_failed", kInvalidRelation, "/prepare",
                                      "finite named-call expansion failed at its owning boundary"));
}

} // namespace cuexis::judgement::ge_a1::detail
