#pragma once
#include <cstddef>
#include <cuexis/chart/canonical_semantic_chart.hpp>
#include <cuexis/judgement/phase_types.hpp>
namespace cuexis::gameplay_packed {
struct RequirementOwner final {
    judgement::RequirementIdentity requirement;
    chart::CanonicalEntityIdentity entity;
};
struct GraphWriterLimits final {
    std::size_t maxBytes;
    std::size_t maxStringBytes;
    std::size_t maxRowAtoms;
    bool testOnly;
};

struct GraphReaderLimits final {
    std::size_t maxBytes, maxDepth, maxStringBytes, maxValues, maxContainerElements;
    std::size_t maxRowAtoms, maxRowDecodedStringBytes;
    bool testOnly;
};

} // namespace cuexis::gameplay_packed
