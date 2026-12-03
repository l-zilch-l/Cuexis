#pragma once

// Pure-value projection composition for the experimental frame bridge. The helper is private:
// both Playback flavors and private tests include this header from the source tree, and the
// installed SDK surface never sees it.

#include <cuexis/core/math.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <string>
#include <string_view>

namespace cuexis::playback::detail {

[[nodiscard]] inline auto reducedAspect(experimental::AspectRatio aspect) noexcept
    -> experimental::AspectRatio {
    const auto divisor = std::gcd(aspect.width, aspect.height);
    return experimental::AspectRatio{aspect.width / divisor, aspect.height / divisor};
}

// Validates the prepared/final framing domain, including the requirement that every pair is already
// reduced. The source adapter and the test-only attach seam share this definition.
[[nodiscard]] inline auto
validatePreparedFramings(std::span<const experimental::FrameFraming> framings)
    -> core::Result<void> {
    constexpr std::uint32_t maxAspectComponent = 2147483647U;
    constexpr std::size_t maxFramingCount = 16;
    if (framings.size() > maxFramingCount) {
        return core::unexpected(core::Error{"playback.presentation.layout.invalid_framing",
                                            "Prepared framing table exceeds its capacity"}
                                    .withContext("count", std::to_string(framings.size())));
    }
    std::vector<experimental::AspectRatio> seen;
    seen.reserve(framings.size());
    for (std::size_t index = 0; index < framings.size(); ++index) {
        const auto& framing = framings[index];
        if (framing.aspect.width == 0 || framing.aspect.height == 0 ||
            framing.aspect.width > maxAspectComponent ||
            framing.aspect.height > maxAspectComponent) {
            return core::unexpected(
                core::Error{"playback.presentation.layout.invalid_aspect",
                            "Frame aspect must use finite positive components within the accepted "
                            "range"}
                    .withContext("width", std::to_string(framing.aspect.width))
                    .withContext("height", std::to_string(framing.aspect.height))
                    .withContext("index", std::to_string(index)));
        }
        if (!std::isfinite(framing.verticalScale) || framing.verticalScale < 0.125 ||
            framing.verticalScale > 8.0) {
            return core::unexpected(core::Error{"playback.presentation.layout.invalid_framing",
                                                "A prepared framing entry is outside its accepted "
                                                "domain"}
                                        .withContext("index", std::to_string(index))
                                        .withContext("reason", "vertical_scale"));
        }
        const auto reduced = reducedAspect(framing.aspect);
        if (reduced.width != framing.aspect.width || reduced.height != framing.aspect.height) {
            return core::unexpected(core::Error{"playback.presentation.layout.invalid_framing",
                                                "A prepared framing entry is outside its accepted "
                                                "domain"}
                                        .withContext("index", std::to_string(index))
                                        .withContext("reason", "unreduced_aspect"));
        }
        const auto duplicate =
            std::find_if(seen.begin(), seen.end(), [&](experimental::AspectRatio candidate) {
                return candidate.width == reduced.width && candidate.height == reduced.height;
            });
        if (duplicate != seen.end()) {
            auto error = core::Error{"playback.presentation.layout.invalid_framing",
                                     "A prepared framing entry is outside its accepted domain"};
            error.withContext("index", std::to_string(index))
                .withContext("reason", "duplicate_aspect")
                .withContext("duplicate_index",
                             std::to_string(static_cast<std::size_t>(duplicate - seen.begin())));
            return core::unexpected(std::move(error));
        }
        seen.push_back(reduced);
    }
    return {};
}

[[nodiscard]] inline auto frameProjectionError(std::string_view field) -> core::Error {
    return core::Error{"playback.snapshot.camera_invalid",
                       "Active camera parameters cannot produce a finite frame projection"}
        .withContext("field", std::string{field});
}

[[nodiscard]] inline auto composeFrameProjection(const core::Mat4& baseProjection,
                                                 const experimental::SelectedFrameLayout& selected)
    -> core::Result<core::Mat4> {
    using experimental::FrameRotation;

    if (!core::isFinite(baseProjection)) {
        return core::unexpected(frameProjectionError("base_projection"));
    }
    const auto rotation = selected.layout.target.rotation;
    core::Mat4 rotationMatrix;
    switch (rotation) {
    case FrameRotation::Deg0:
        break;
    case FrameRotation::Deg90:
        rotationMatrix.element(0, 0) = 0.0F;
        rotationMatrix.element(0, 1) = 1.0F;
        rotationMatrix.element(1, 0) = -1.0F;
        rotationMatrix.element(1, 1) = 0.0F;
        break;
    case FrameRotation::Deg180:
        rotationMatrix.element(0, 0) = -1.0F;
        rotationMatrix.element(1, 1) = -1.0F;
        break;
    case FrameRotation::Deg270:
        rotationMatrix.element(0, 0) = 0.0F;
        rotationMatrix.element(0, 1) = -1.0F;
        rotationMatrix.element(1, 0) = 1.0F;
        rotationMatrix.element(1, 1) = 0.0F;
        break;
    default:
        return core::unexpected(frameProjectionError("rotation"));
    }

    if (!selected.framing) {
        if (rotation == FrameRotation::Deg0) {
            return baseProjection;
        }
        auto rotated = core::multiply(rotationMatrix, baseProjection);
        if (!core::isFinite(rotated)) {
            return core::unexpected(frameProjectionError("legacy_projection"));
        }
        return rotated;
    }

    const auto width = selected.layout.content.width;
    const auto height = selected.layout.content.height;
    if (width == 0 || height == 0) {
        return core::unexpected(frameProjectionError("content_rect"));
    }
    const auto authorWidth = static_cast<double>(selected.framing->aspect.width);
    const auto authorHeight = static_cast<double>(selected.framing->aspect.height);
    if (!(authorWidth > 0.0) || !(authorHeight > 0.0)) {
        return core::unexpected(frameProjectionError("author_aspect"));
    }
    const bool quarterTurn = rotation == FrameRotation::Deg90 || rotation == FrameRotation::Deg270;
    const auto displayRatio = quarterTurn ? authorHeight / authorWidth : authorWidth / authorHeight;
    const auto contentWidth = static_cast<double>(width);
    const auto contentHeight = static_cast<double>(height);
    const auto scale = std::max(contentWidth / displayRatio, contentHeight);
    const auto horizontal = scale * displayRatio / contentWidth;
    const auto vertical = scale / contentHeight;
    constexpr auto maxFloat = static_cast<double>(std::numeric_limits<float>::max());
    if (!std::isfinite(displayRatio) || !(displayRatio > 0.0) || !std::isfinite(scale) ||
        !(scale > 0.0) || !std::isfinite(horizontal) || !std::isfinite(vertical) ||
        horizontal <= 0.0 || vertical <= 0.0 || horizontal > maxFloat || vertical > maxFloat ||
        static_cast<float>(horizontal) == 0.0F || static_cast<float>(vertical) == 0.0F) {
        return core::unexpected(frameProjectionError("raster_scale"));
    }

    core::Mat4 rasterScale;
    rasterScale.element(0, 0) = static_cast<float>(horizontal);
    rasterScale.element(1, 1) = static_cast<float>(vertical);
    auto projected = core::multiply(rotationMatrix, baseProjection);
    projected = core::multiply(rasterScale, projected);
    if (!core::isFinite(projected)) {
        return core::unexpected(frameProjectionError("projection_matrix"));
    }
    return projected;
}

} // namespace cuexis::playback::detail
