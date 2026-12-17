#pragma once

#include <cuexis/cxc/cxc_writer.hpp>

namespace cuexis::cxc {
enum class GameplayEncoding { sourceJson, capsule5, graph2 };

struct GameplayEntry final {
    std::string path;
    GameplayEncoding encoding;
    std::string artifactIdentity;
    std::string canonicalMetadata;
};

// Entries and content belong to the same validated snapshot. Selection always takes an exact path.
struct GameplayPackage final {
    CxcPackage package;
    std::vector<GameplayEntry> entries;
    [[nodiscard]] auto select(std::string_view path) const -> core::Result<GameplayEntry>;
};
struct GameplayPackageResult final {
    std::optional<GameplayPackage> package;
    core::Diagnostics diagnostics;
};
[[nodiscard]] auto loadGameplayPackage(std::vector<std::byte> bytes,
                                       const CxcPackageLimits& limits = {})
    -> GameplayPackageResult;
[[nodiscard]] auto loadGameplayPackageFile(const std::filesystem::path& path,
                                           const CxcPackageLimits& limits = {})
    -> GameplayPackageResult;
[[nodiscard]] auto writeGameplayPackage(CxcWriteRequest request,
                                        const CxcPackageLimits& limits = {}) -> CxcWriteResult;
} // namespace cuexis::cxc
