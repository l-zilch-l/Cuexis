#pragma once

#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/presentation_candidate.hpp>

namespace cuexis::playback::detail {
// Build-only bridge for renderer adapters and execution hosts. Never installed.
struct PreparedPresentationAccess final {
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto
    build(PreparedPlayback& prepared, const PresentationCapabilities&, const PresentationRequest&,
          std::uint64_t rendererInstance, std::uint64_t rendererGeneration,
          std::uint64_t controlSequence) -> core::Result<PresentationCandidateInput>;
};
} // namespace cuexis::playback::detail
