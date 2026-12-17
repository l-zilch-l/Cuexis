#pragma once

#include <cuexis/assets/asset_database.hpp>
#include <cuexis/content/content_provider.hpp>
#include <cuexis/playback/playback_source.hpp>
#include <cuexis/playback/source_credential_access.hpp>
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
#include <cuexis/cxc/cxc_candidate.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#endif

#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#endif

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cuexis::playback {

#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
// Compact author-source attachment. The source adapter validates the source entry once and stores
// only the normalized framing values; no author document or second source is retained in runtime
// state.
struct AuthorFramingAttachment final {
    std::vector<experimental::FrameFraming> framings;
};
#endif

struct PlaybackSource::State final {
    [[nodiscard]] auto entryChart() const noexcept -> const PlaybackProjectDocument* {
        const auto found =
            std::lower_bound(projectDocuments.begin(), projectDocuments.end(), entryChartPath,
                             [](const PlaybackProjectDocument& document, std::string_view path) {
                                 return document.path < path;
                             });
        return found != projectDocuments.end() && found->path == entryChartPath ? &*found : nullptr;
    }

    std::string sourceId;
    std::string entryChartPath;
    // Internal reopen credential recorded by the file Project and file CXC factories at resolution
    // time. Chart text, typed project and memory factories leave it None because they have no
    // reopenable carrier; the build-only source credential entry reads it.
    detail::SourceCarrierKind credentialCarrier{detail::SourceCarrierKind::None};
    std::string credentialLocator;
    std::string credentialEntryPath;
    std::vector<PlaybackProjectDocument> projectDocuments;
    std::optional<assets::AssetDatabase> database;
    std::shared_ptr<content::IContentProvider> provider;
    std::optional<std::array<std::uint8_t, 32>> cxcPackageIdentity;
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    std::optional<cxc::CandidateChart> candidate;
#endif
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    std::optional<AuthorFramingAttachment> authorFramingAttachment;
#endif
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    bool selectModeOnNextLoad{};
    GameplayContent gameplayContent;
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    std::optional<gameplay_packed::CompiledCapsule> compiledArtifact;
    // The public configuration the compiled carrier was decoded with. The compiled artifact holds
    // the prepared run, but the realtime clock binding also needs the caller's calibration and
    // input mapping; this value retains those declarations only for that binding.
    std::optional<GameplayConfiguration> compiledConfiguration;
#endif
    GameplayPrepareIntent gameplayIntent{GameplayPrepareIntent::Presentation};
#endif
};

} // namespace cuexis::playback
