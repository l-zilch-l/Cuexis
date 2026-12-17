#pragma once

#include "cxc_package_helpers.hpp"
#include <cuexis/cxc/gameplay_metadata.hpp>

namespace cuexis::cxc::gameplay_directory_internal {
inline auto assetClosureError(const detail::CxcPackageData& data, const Value& row)
    -> std::optional<std::string> {
    const auto id = stringField(row, "id");
    for (const auto& index : data.assetIndexes) {
        for (const auto& asset : index.document.assets) {
            if (asset.id != id)
                continue;
            if (stringField(row, "rootId") != index.rootId)
                return "/rootId";
            if (stringField(row, "logicalSource") != asset.source)
                return "/logicalSource";
            if (integer(row, "type") != static_cast<std::uint64_t>(asset.type))
                return "/type";
            if (!std::ranges::equal(
                    *array(row, "dependencies"), asset.dependencies,
                    [](const Value& a, const std::string& b) { return *a.string() == b; }))
                return "/dependencies";
            const auto lookup =
                data.contentPaths.find(package_internal::contentKey(index.rootId, asset.source));
            if (lookup == data.contentPaths.end())
                return "/logicalSource";
            const auto* entry = package_internal::findZipEntry(data, lookup->second);
            if (!entry)
                return "/logicalSource";
            if (integer(row, "byteCount") != entry->metadata.byteCount)
                return "/byteCount";
            if (stringField(row, "sha256") != entry->metadata.sha256)
                return "/sha256";
            return {};
        }
    }
    return "/id";
}

} // namespace cuexis::cxc::gameplay_directory_internal
