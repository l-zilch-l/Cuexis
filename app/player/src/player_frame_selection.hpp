#pragma once

// Projection of the startup --aspect / --rotate request onto the Playback experimental layout
// values. The normal Player shell consumes both the rotation (it travels inside the physical
// FrameTarget of every frame request) and the framing selection (every laid-out extraction asks
// for the same selection, so a resize re-selects BestFit against the new drawable and a Reload
// re-selects against the new content). Nothing here depends on SDL or OpenGL.

#include "player_options.hpp"

#include <cuexis/core/result.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>

#include <span>

namespace cuexis::player {

// The startup rotation as the Playback target rotation. The parser only accepts 0/90/180/270 and
// an omitted option is zero, so every accepted value has an exact mapping.
[[nodiscard]] auto startupFrameRotation(const PlayerOptions& options) noexcept
    -> playback::experimental::FrameRotation;

// The startup framing selection: omitted keeps the author default, `auto` asks for the largest
// declared ratio that fits the current drawable, and `W:H` asks for that declared ratio exactly.
// The parser already reduced the W:H request and rejected zero or out-of-range components.
[[nodiscard]] auto startupFramingRequest(const PlayerOptions& options) noexcept
    -> playback::experimental::FramingRequest;

// Prechecks one request against one prepared framing table. render-player-writer P4 asks the
// Player to run this during content validation with a legal empty target: an undeclared Exact
// ratio fails `playback.presentation.layout.aspect_unavailable` before any window exists, and the
// legacy empty table keeps accepting Default/BestFit.
[[nodiscard]] auto
validateStartupFrameSelection(std::span<const playback::experimental::FrameFraming> framings,
                              const playback::experimental::FramingRequest& request)
    -> core::Result<void>;

// The same precheck over the active prepared bundle. Reads the committed reduced framing table
// through the existing Prepared owner checks, so the caller must run it on the preparation thread.
[[nodiscard]] auto validateStartupFrameSelection(const playback::PreparedPlayback& prepared,
                                                 const PlayerOptions& options)
    -> core::Result<void>;

} // namespace cuexis::player
