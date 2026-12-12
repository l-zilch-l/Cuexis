#include "player_frame_selection.hpp"

#include <utility>

namespace cuexis::player {

auto startupFrameRotation(const PlayerOptions& options) noexcept
    -> playback::experimental::FrameRotation {
    using playback::experimental::FrameRotation;
    switch (options.rotationDegrees) {
    case 90:
        return FrameRotation::Deg90;
    case 180:
        return FrameRotation::Deg180;
    case 270:
        return FrameRotation::Deg270;
    case 0:
    default:
        return FrameRotation::Deg0;
    }
}

auto startupFramingRequest(const PlayerOptions& options) noexcept
    -> playback::experimental::FramingRequest {
    using playback::experimental::AspectRatio;
    using playback::experimental::FramingRequest;
    using playback::experimental::FramingSelection;
    FramingRequest request;
    if (!options.aspect) {
        return request;
    }
    if (options.aspect->automatic) {
        request.selection = FramingSelection::BestFit;
        return request;
    }
    request.selection = FramingSelection::Exact;
    request.exact = AspectRatio{options.aspect->width, options.aspect->height};
    return request;
}

auto validateStartupFrameSelection(std::span<const playback::experimental::FrameFraming> framings,
                                   const playback::experimental::FramingRequest& request)
    -> core::Result<void> {
    // A legal empty target cannot fail target validation and produces no content rect, so this
    // precheck needs no drawable: it only proves the request is consistent and an Exact ratio is
    // declared by the prepared table. An empty table is the legacy no-framing path and stays
    // accepted by Default/BestFit.
    const playback::experimental::FrameTarget emptyTarget{};
    auto selected = playback::experimental::computeFrameLayout(framings, emptyTarget, request);
    if (!selected) {
        return core::unexpected(std::move(selected.error()));
    }
    return {};
}

auto validateStartupFrameSelection(const playback::PreparedPlayback& prepared,
                                   const PlayerOptions& options) -> core::Result<void> {
    auto framings = playback::experimental::preparedFramings(prepared);
    if (!framings) {
        return core::unexpected(std::move(framings.error()));
    }
    return validateStartupFrameSelection(
        std::span<const playback::experimental::FrameFraming>{*framings},
        startupFramingRequest(options));
}

} // namespace cuexis::player
