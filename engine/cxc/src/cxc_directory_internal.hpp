#pragma once

#include <cuexis/cxc/cxc_writer.hpp>
#include <set>

namespace cuexis::cxc::detail {
struct CxcPackageData;
// Invoked after manifest, asset index and bootstrap path integrity checks. A true return
// means the registered directory validated the bootstrap in its own encoding.
using InspectDirectory = bool (*)(CxcPackageData&, std::string_view,
                                  std::set<std::string, std::less<>>&, core::Diagnostics&,
                                  const CxcPackageLimits&, void*);
struct DirectoryInspection final {
    InspectDirectory inspect{};
    void* context{};
};
[[nodiscard]] auto loadWithDirectory(std::vector<std::byte>, const CxcPackageLimits&,
                                     DirectoryInspection) -> CxcPackageResult;
[[nodiscard]] auto loadFileWithDirectory(const std::filesystem::path&, const CxcPackageLimits&,
                                         DirectoryInspection) -> CxcPackageResult;
[[nodiscard]] auto writeWithDirectory(CxcWriteRequest, const CxcPackageLimits&, DirectoryInspection)
    -> CxcWriteResult;
} // namespace cuexis::cxc::detail
