#pragma once

#include <cuexis/judgement/gameplay_graph_phase.hpp>
#include <optional>
#include <string>

namespace cuexis::gameplay_packed {
struct MeasureDefinition final {
    std::optional<std::string> id;
    judgement::MeasureSpecDeclaration declaration;
    friend auto operator==(const MeasureDefinition&, const MeasureDefinition&) -> bool = default;
};

struct CapsuleProfiles final {
    std::string normalizationProfileToken;
    std::string coordinatorPolicyToken;
};

} // namespace cuexis::gameplay_packed
