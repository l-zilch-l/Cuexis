#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>

#include <algorithm>
#include <cstdint>
#include <set>
#include <string_view>
#include <tuple>

namespace cuexis::gameplay_packed {
namespace {

[[nodiscard]] auto invalid(std::string_view message, std::string_view path) -> core::Result<void> {
    return core::unexpected(
        core::Error{"packed.requirements.invalid", std::string{message}}.withContext(
            "fieldPath", std::string{path}));
}

[[nodiscard]] auto rowPath(std::size_t index) -> std::string {
    return "/RES1/bindings/" + std::to_string(index);
}

//  RES1 wire order: id, requirement, phase, outcome, timing, target, visible, start,
//  absent < present end, aggregation, groupMembers lexicographic. Aliases share one id and stay
//  adjacent because the remaining fields break the tie.
[[nodiscard]] auto rowLess(const PreparedBindingRow& left, const PreparedBindingRow& right)
    -> bool {
    return std::tie(left.id, left.requirement, left.phase, left.outcome, left.timing, left.target,
                    left.visible, left.start, left.end, left.aggregation, left.groupMembers) <
           std::tie(right.id, right.requirement, right.phase, right.outcome, right.timing,
                    right.target, right.visible, right.start, right.end, right.aggregation,
                    right.groupMembers);
}

[[nodiscard]] auto sameRow(const PreparedBindingRow& left, const PreparedBindingRow& right)
    -> bool {
    return std::tie(left.id, left.requirement, left.phase, left.outcome, left.timing, left.target,
                    left.visible, left.start, left.end, left.aggregation, left.groupMembers) ==
           std::tie(right.id, right.requirement, right.phase, right.outcome, right.timing,
                    right.target, right.visible, right.start, right.end, right.aggregation,
                    right.groupMembers);
}

//  Half-open [start, end); an absent end is UntilReset, i.e. +infinity.
[[nodiscard]] auto overlaps(const PreparedBindingRow& left, const PreparedBindingRow& right)
    -> bool {
    const auto leftEndAfterRightStart = !left.end || right.start < *left.end;
    const auto rightEndAfterLeftStart = !right.end || left.start < *right.end;
    return leftEndAfterRightStart && rightEndAfterLeftStart;
}

[[nodiscard]] auto bit(std::uint8_t phase) -> std::uint8_t {
    return static_cast<std::uint8_t>(1u << (phase & 3u));
}

[[nodiscard]] auto hasPhase(std::uint8_t mask, std::uint8_t phase) -> bool {
    return (mask & bit(phase)) != 0;
}

} // namespace

auto validatePreparedBindings(std::span<const PreparedBindingRow> rows,
                              std::span<const PreparedBindingSource> requirements,
                              std::span<const std::uint8_t> renderable) -> core::Result<void> {
    //  The source table is parallel to GPR0 by contract. A mask with bits outside the four phase
    //  kinds cannot describe any requirement.
    for (std::size_t i = 0; i < requirements.size(); ++i) {
        if ((requirements[i].phaseMask & 0x0FU) != requirements[i].phaseMask ||
            (requirements[i].gradedPhaseMask & 0x0FU) != requirements[i].gradedPhaseMask) {
            return invalid("binding source phase masks are outside the declared phase set",
                           "/GPR0/" + std::to_string(i) + "/bindingMasks");
        }
    }

    std::set<std::string_view> ids;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        if (row.id.empty()) {
            return invalid("binding id is empty", rowPath(i) + "/id");
        }
        if (i > 0 && rowLess(row, rows[i - 1])) {
            return invalid("binding rows are not in canonical wire order", rowPath(i));
        }
        if (i > 0 && sameRow(row, rows[i - 1])) {
            return invalid("binding row is an exact duplicate of its predecessor", rowPath(i));
        }
        static_cast<void>(ids.insert(row.id));
        if (row.requirement >= requirements.size()) {
            return invalid("binding requirement ordinal is dangling", rowPath(i) + "/requirement");
        }
        if (row.phase >= 4 || row.outcome >= 2 || row.timing >= 4 || row.aggregation >= 3) {
            return invalid("binding enum is outside the v5/v3 profile", rowPath(i));
        }
        if (row.target >= renderable.size() || renderable[row.target] == 0) {
            return invalid("binding target is not a renderable entity", rowPath(i) + "/target");
        }
        if (row.end && row.start >= *row.end) {
            return invalid("binding interval must be non-empty", rowPath(i) + "/end");
        }
        const auto& requirement = requirements[row.requirement];
        if (!hasPhase(requirement.phaseMask, row.phase)) {
            return invalid("binding phase is not declared by its requirement",
                           rowPath(i) + "/phase");
        }
        if (row.timing != 0 && !hasPhase(requirement.gradedPhaseMask, row.phase)) {
            return invalid("non-Any timing requires a graded phase on its requirement",
                           rowPath(i) + "/timing");
        }
        if (std::ranges::find(requirement.bindingRefs, row.id) == requirement.bindingRefs.end()) {
            return invalid("binding id is not referenced by its requirement", rowPath(i) + "/id");
        }
        if (row.groupMembers.empty() && row.aggregation != 0) {
            return invalid("non-Any aggregation requires a non-empty group",
                           rowPath(i) + "/groupMembers");
        }
        for (std::size_t j = 0; j < row.groupMembers.size(); ++j) {
            const auto& member = row.groupMembers[j];
            if (member.empty() || (j > 0 && !(row.groupMembers[j - 1] < member))) {
                return invalid("group members are empty, duplicated, or unsorted",
                               rowPath(i) + "/groupMembers/" + std::to_string(j));
            }
        }
        if (!row.groupMembers.empty() &&
            std::ranges::find(row.groupMembers, row.id) == row.groupMembers.end()) {
            return invalid("binding group must include the binding itself",
                           rowPath(i) + "/groupMembers");
        }
    }

    //  Requirement-to-table demand: every reference resolves and every row is referenced.
    for (std::size_t i = 0; i < requirements.size(); ++i) {
        for (const auto& ref : requirements[i].bindingRefs) {
            if (ref.empty() || !ids.contains(ref)) {
                return invalid("binding reference is empty or dangling",
                               "/GPR0/" + std::to_string(i) + "/bindingRefs");
            }
        }
    }
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (std::ranges::none_of(requirements, [&](const PreparedBindingSource& source) {
                return std::ranges::find(source.bindingRefs, rows[i].id) !=
                       source.bindingRefs.end();
            })) {
            return invalid("binding row is not demanded by any requirement", rowPath(i) + "/id");
        }
    }

    //  Aliases: every row with the same id must agree on group and aggregation; grouped aliases
    //  must additionally agree on the full source predicate.
    for (std::size_t i = 0; i < rows.size(); ++i) {
        for (std::size_t j = i + 1; j < rows.size(); ++j) {
            if (rows[i].id != rows[j].id) {
                continue;
            }
            if (rows[i].aggregation != rows[j].aggregation ||
                rows[i].groupMembers != rows[j].groupMembers) {
                return invalid("binding aliases must share aggregation and group members",
                               rowPath(j) + "/aggregation");
            }
            if (!rows[i].groupMembers.empty() &&
                std::tie(rows[i].requirement, rows[i].phase, rows[i].outcome, rows[i].timing) !=
                    std::tie(rows[j].requirement, rows[j].phase, rows[j].outcome, rows[j].timing)) {
                return invalid("grouped binding aliases must share the source predicate",
                               rowPath(j));
            }
        }
    }

    //  Group closure: every member exists, points back, and agrees on the whole member set.
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        for (const auto& member : row.groupMembers) {
            const auto found =
                std::find_if(rows.begin(), rows.end(),
                             [&](const PreparedBindingRow& other) { return other.id == member; });
            if (found == rows.end()) {
                return invalid("binding group member is dangling", rowPath(i) + "/groupMembers");
            }
            const auto memberIndex = static_cast<std::size_t>(found - rows.begin());
            if (found->aggregation != row.aggregation || found->groupMembers != row.groupMembers) {
                return invalid("binding group membership closure is incomplete",
                               rowPath(memberIndex) + "/groupMembers");
            }
        }
    }

    //  Potential conflicting writes on one target over overlapping live intervals. Same source,
    //  phase and divergent outcome/timing predicates are the documented legal exclusion.
    for (std::size_t i = 0; i < rows.size(); ++i) {
        for (std::size_t j = i + 1; j < rows.size(); ++j) {
            const auto& left = rows[i];
            const auto& right = rows[j];
            if (left.target != right.target || left.visible == right.visible ||
                !overlaps(left, right)) {
                continue;
            }
            const bool samePredicateExclusion =
                left.requirement == right.requirement && left.phase == right.phase &&
                (left.outcome != right.outcome ||
                 (left.timing != right.timing && left.timing != 0 && right.timing != 0));
            if (!samePredicateExclusion) {
                return invalid("potential conflicting binding writes for the same target",
                               rowPath(j) + "/target");
            }
        }
    }
    return {};
}

} // namespace cuexis::gameplay_packed
