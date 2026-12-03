#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>

#include <algorithm>
#include <set>
#include <string_view>

namespace cuexis::gameplay_packed {
namespace {

[[nodiscard]] auto invalid(std::string_view message, std::string_view path) -> core::Result<void> {
    return core::unexpected(
        core::Error{"packed.requirements.invalid", std::string{message}}.withContext(
            "fieldPath", std::string{path}));
}

} // namespace

auto validatePreparedBindings(std::span<const PreparedBindingRow> rows,
                              std::span<const PreparedBindingSource> requirements,
                              std::span<const std::uint8_t> renderable) -> core::Result<void> {
    std::set<std::string_view> ids;
    std::set<std::string_view> demanded;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        if (row.id.empty() || !ids.insert(row.id).second) {
            return invalid("binding id is empty or duplicated",
                           "/RES1/bindings/" + std::to_string(i) + "/id");
        }
        if (i > 0 && !(rows[i - 1].id < row.id)) {
            return invalid("binding rows are not strictly sorted by id",
                           "/RES1/bindings/" + std::to_string(i));
        }
        if (row.requirement >= requirements.size()) {
            return invalid("binding requirement ordinal is dangling",
                           "/RES1/bindings/" + std::to_string(i) + "/requirement");
        }
        if (row.phase >= 4 || row.outcome >= 2 || row.timing >= 4 || row.aggregation >= 3) {
            return invalid("binding enum is outside the v5/v3 profile",
                           "/RES1/bindings/" + std::to_string(i));
        }
        if (row.target >= renderable.size() || renderable[row.target] == 0) {
            return invalid("binding target is not a renderable entity",
                           "/RES1/bindings/" + std::to_string(i) + "/target");
        }
        if (row.end && *row.end < row.start) {
            return invalid("binding interval is reversed",
                           "/RES1/bindings/" + std::to_string(i) + "/end");
        }
        std::set<std::string_view> members;
        for (std::size_t j = 0; j < row.groupMembers.size(); ++j) {
            const auto& member = row.groupMembers[j];
            if (member.empty() || !members.insert(member).second ||
                (j > 0 && !(row.groupMembers[j - 1] < member))) {
                return invalid("group members are empty, duplicated, or unsorted",
                               "/RES1/bindings/" + std::to_string(i) + "/groupMembers/" +
                                   std::to_string(j));
            }
        }
    }
    for (std::size_t i = 0; i < requirements.size(); ++i) {
        for (const auto& ref : requirements[i].bindingRefs) {
            if (ref.empty() || !ids.contains(ref)) {
                return invalid("binding reference is empty or dangling",
                               "/GPR0/" + std::to_string(i) + "/bindingRefs");
            }
            demanded.insert(ref);
        }
    }
    for (const auto& row : rows) {
        if (demanded.contains(row.id)) {
            continue;
        }
        // Unreferenced rows are legal owning definitions, so this branch intentionally does not
        // reject. It exists to document that the union check is requirement-to-table only.
    }
    return {};
}

} // namespace cuexis::gameplay_packed
