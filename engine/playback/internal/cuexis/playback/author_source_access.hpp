#pragma once

// Build-only access to the compact author-framing attachment on an existing PlaybackSource.
// This header is never installed or exported. The source entry is validated once by the real
// candidate author loader and the same result is carried into the private T-11 artifact.
//
// Complete Chart v5 source lowering remains T-13. Until that reader exists, PlaybackSource prepare
// continues to reject v5 through the ordinary Chart loader.

#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <vector>

namespace cuexis::playback::detail {

struct AuthorSourceArtifact final {
    chart::ChartV5SourceDocument document;
    std::vector<experimental::FrameFraming> framings;
};

struct AuthorSourceAccess final {
    // The only input is the source's own entry. This loader is called exactly once; the returned
    // document and its normalized framing projection are the same validated result. The source
    // state retains only the compact normalized framing table.
    [[nodiscard]] static auto loadAndAttachFramings(PlaybackSource& source)
        -> core::Result<AuthorSourceArtifact>;

    // Transfers the table already attached to the source into the prepare artifact's framing
    // vector. This is the production path used by PlaybackSession::prepare and the focused T-11
    // test.
    [[nodiscard]] static auto transferFramings(std::vector<experimental::FrameFraming>& destination,
                                               PlaybackSource& source) -> core::Result<void>;
};

} // namespace cuexis::playback::detail