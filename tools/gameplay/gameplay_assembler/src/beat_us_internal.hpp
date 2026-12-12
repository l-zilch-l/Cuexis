#pragma once
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/json/parse.hpp>

namespace cuexis::tools {
[[nodiscard]] auto compiledDirectoryRow(const gameplay_packed::CompiledCapsule& product,
                                        const gameplay_packed::CompiledArtifactLimits& limits,
                                        std::string path, bool graph,
                                        std::span<const std::byte> bytes)
    -> core::Result<json::Value>;
[[nodiscard]] auto publishBeatUs(const cxc::GameplayPackage& base, const cxc::GameplayEntry& source,
                                 const std::filesystem::path& output, bool filesystem, bool capsule,
                                 std::optional<gameplay_packed::GraphReaderLimits> graph)
    -> core::Result<void>;
} // namespace cuexis::tools
