#pragma once

#include <cuexis/content/content_provider.hpp>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace cuexis::playback::detail {

struct CompiledSourceAccess final {
    // configuration is set only by callers that entered through a public carrier and therefore
    // own the realtime declarations; typed-artifact callers leave it empty. The compiled artifact
    // remains the sole owner of the prepared run.
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto
    fromArtifact(std::string sourceId, std::string entryPath,
                 gameplay_packed::CompiledCapsule artifact,
                 std::vector<PlaybackAssetDescriptor> assets,
                 std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent,
                 std::optional<GameplayConfiguration> configuration = std::nullopt)
        -> core::Result<PlaybackSource>;
};

} // namespace cuexis::playback::detail
