#pragma once
#include "compiled_graph_wire.hpp"
#include "gameplay_capsule_operations_internal.hpp"
namespace cuexis::gameplay_packed::compiled_detail {
auto finishWire(capsule_detail::Model& model, detail::GraphWireRows& wire,
                const CompiledDecodeContext& context, CompiledArtifactLimits limits)
    -> CompiledCapsule;
}
