#pragma once

#include <cuexis/content/content_provider.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <memory>
#include <string>
#include <vector>

namespace cuexis::playback::detail {

struct CompiledSourceAccess final {
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto
    fromArtifact(std::string sourceId, std::string entryPath,
                 gameplay_packed::CompiledCapsule artifact,
                 std::vector<PlaybackAssetDescriptor> assets,
                 std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent)
        -> core::Result<PlaybackSource>;
};

} // namespace cuexis::playback::detail
