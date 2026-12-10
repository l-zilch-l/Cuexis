#pragma once
#include "compiled_graph_wire.hpp"
#include "gameplay_capsule_operations_internal.hpp"
#include <cstdint>
#include <optional>

namespace cuexis::gameplay_packed::compiled_detail {
struct CapsuleDirectoryRecords final {
    std::uint32_t sceneEntities;
    std::uint32_t behaviorDefinitions;
    std::uint32_t animationClips;
    std::uint32_t timing;
    std::uint32_t assets;
    std::uint32_t requirements;
};

auto finishWire(capsule_detail::Model& model, detail::GraphWireRows& wire,
                const CompiledDecodeContext& context, CompiledArtifactLimits limits,
                std::optional<CapsuleDirectoryRecords> directoryRecords = std::nullopt)
    -> CompiledCapsule;
} // namespace cuexis::gameplay_packed::compiled_detail
