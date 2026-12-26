#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

namespace {

auto referencePosition(const std::unordered_map<std::string, std::size_t>& definitions,
                       std::string_view reference) -> std::optional<std::size_t> {
    const auto found = definitions.find(std::string{reference});
    return found == definitions.end() ? std::nullopt : std::optional<std::size_t>{found->second};
}

} // namespace

auto sameReferenceBinding(std::string_view role, const std::string& leftReference,
                          const std::string& rightReference, std::string_view leftEntity,
                          std::string_view rightEntity,
                          const std::unordered_map<std::string, std::size_t>& leftDefinitions,
                          const std::unordered_map<std::string, std::size_t>& rightDefinitions)
    -> bool {
    if (leftReference.empty() != rightReference.empty())
        return false;
    if (leftReference.empty())
        return true;
    if (role == "port")
        return leftReference == rightReference;
    const auto leftPosition =
        referencePosition(leftDefinitions, valueKey(leftEntity, leftReference));
    const auto rightPosition =
        referencePosition(rightDefinitions, valueKey(rightEntity, rightReference));
    return leftPosition && rightPosition && *leftPosition == *rightPosition;
}

auto sameNamedInlineMatchBranches(
    const std::vector<GeA1NormalizedMatchBranch>& left,
    const std::vector<GeA1NormalizedMatchBranch>& right, std::string_view leftEntity,
    std::string_view rightEntity,
    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool {
    return std::is_permutation(
        left.begin(), left.end(), right.begin(), right.end(),
        [&](const auto& leftBranch, const auto& rightBranch) {
            return leftBranch.predicateId == rightBranch.predicateId &&
                   leftBranch.predicateEntityIdentity == rightBranch.predicateEntityIdentity &&
                   leftBranch.predicateLabel == rightBranch.predicateLabel &&
                   leftBranch.label == rightBranch.label &&
                   leftBranch.targetBlockId == rightBranch.targetBlockId &&
                   leftBranch.terminal == rightBranch.terminal &&
                   sameReferenceBinding("value", leftBranch.predicateValueId,
                                        rightBranch.predicateValueId, leftEntity, rightEntity,
                                        leftDefinitions, rightDefinitions);
        });
}

auto sameDirectCxtMatchBranches(
    const std::vector<GeA1NormalizedMatchBranch>& left,
    const std::vector<GeA1NormalizedMatchBranch>& right, std::string_view leftEntity,
    std::string_view rightEntity,
    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool {
    if (left.size() != right.size())
        return false;

    std::unordered_map<unsigned, const GeA1NormalizedMatchBranch*> rightByLabel;
    rightByLabel.reserve(right.size());
    for (const auto& branch : right) {
        if (branch.predicateId.empty() ||
            !rightByLabel.emplace(static_cast<unsigned>(branch.label), &branch).second)
            return false;
    }

    std::unordered_map<std::string, std::string> predicateMapping;
    std::unordered_set<std::string> mappedRightPredicates;
    predicateMapping.reserve(left.size());
    mappedRightPredicates.reserve(right.size());
    for (const auto& leftBranch : left) {
        if (leftBranch.predicateId.empty())
            return false;
        const auto rightEntry = rightByLabel.find(static_cast<unsigned>(leftBranch.label));
        if (rightEntry == rightByLabel.end())
            return false;
        const auto& rightBranch = *rightEntry->second;
        if (leftBranch.predicateEntityIdentity != leftEntity ||
            rightBranch.predicateEntityIdentity != rightEntity ||
            leftBranch.predicateLabel != leftBranch.label ||
            rightBranch.predicateLabel != rightBranch.label ||
            leftBranch.terminal != rightBranch.terminal ||
            leftBranch.targetBlockId != rightBranch.targetBlockId ||
            leftBranch.predicateValueId.empty() || rightBranch.predicateValueId.empty() ||
            !sameReferenceBinding("value", leftBranch.predicateValueId,
                                  rightBranch.predicateValueId, leftEntity, rightEntity,
                                  leftDefinitions, rightDefinitions))
            return false;

        const auto mapping =
            predicateMapping.emplace(leftBranch.predicateId, rightBranch.predicateId);
        if (!mapping.second && mapping.first->second != rightBranch.predicateId)
            return false;
        if (!mappedRightPredicates.insert(rightBranch.predicateId).second)
            return false;
    }
    return predicateMapping.size() == left.size() && mappedRightPredicates.size() == right.size();
}

} // namespace cuexis::judgement::ge_a1::detail
