#pragma once

#include <cuexis/core/result.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace cuexis::gameplay_packed {

// RES1 Binding row in wire field order. `requirement` is a GPR0 ordinal and `target` is an EIx
// ordinal in the canonical static entity table.
struct PreparedBindingRow final {
    std::string id;
    std::uint32_t requirement{};
    std::uint8_t phase{};
    std::uint8_t outcome{};
    std::uint8_t timing{};
    std::uint32_t target{};
    bool visible{};
    std::int64_t start{};
    std::optional<std::int64_t> end;
    std::uint8_t aggregation{};
    std::vector<std::string> groupMembers;
};

// Borrowed source-side binding demand, parallel to GPR0. `renderable` is indexed by EIx and uses
// 0/1 presence exactly as the source contract states.
struct PreparedBindingSource final {
    std::uint8_t phaseMask{};
    std::uint8_t gradedPhaseMask{};
    std::span<const std::string> bindingRefs;
};

[[nodiscard]] auto validatePreparedBindings(std::span<const PreparedBindingRow> rows,
                                            std::span<const PreparedBindingSource> requirements,
                                            std::span<const std::uint8_t> renderable)
    -> core::Result<void>;

} // namespace cuexis::gameplay_packed
