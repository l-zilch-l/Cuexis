#pragma once
#include "compiled_graph_wire.hpp"
#include "gameplay_capsule_operations_internal.hpp"
#include <algorithm>
#include <cstdint>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace cuexis::gameplay_packed::compiled_detail {
inline void addReaderDiagnosticDefaults(core::Error& error, std::string_view encoding) noexcept {
    const auto missing = [&error](std::string_view key) {
        return std::ranges::find(error.context(), key, &core::ErrorContext::key) ==
               error.context().end();
    };
    const bool needsEncoding = missing("encoding");
    const bool needsSeverity = missing("severity");
    const bool needsFaulted = missing("faulted");
    if (!needsEncoding && !needsSeverity && !needsFaulted)
        return;

    // Appending context can allocate. Keep the original error until every addition succeeds.
    try {
        auto enriched = error;
        if (needsEncoding)
            enriched.withContext("encoding", std::string{encoding});
        if (needsSeverity)
            enriched.withContext("severity", "error");
        if (needsFaulted)
            enriched.withContext("faulted", "false");
        error = std::move(enriched);
    } catch (const std::bad_alloc&) {
        // The original diagnostic remains available during memory pressure.
    }
}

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
