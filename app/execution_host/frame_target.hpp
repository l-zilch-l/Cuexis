#pragma once

#include <cuexis/core/result.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace cuexis::playback::detail {

[[nodiscard]] inline auto sameFrameTarget(const experimental::FrameTarget& left,
                                          const experimental::FrameTarget& right) noexcept -> bool {
    return left.extent.width == right.extent.width && left.extent.height == right.extent.height &&
           left.host.x == right.host.x && left.host.y == right.host.y &&
           left.host.width == right.host.width && left.host.height == right.host.height &&
           left.rotation == right.rotation;
}
[[nodiscard]] inline auto describeFrameTarget(const experimental::FrameTarget& target)
    -> std::string {
    const auto& extent = target.extent;
    const auto& host = target.host;
    return std::to_string(extent.width) + "x" + std::to_string(extent.height) + " host=(" +
           std::to_string(host.x) + "," + std::to_string(host.y) + "," +
           std::to_string(host.width) + "," + std::to_string(host.height) +
           ") rotation=" + std::to_string(static_cast<std::uint16_t>(target.rotation));
}
[[nodiscard]] inline auto layoutUnsupported(std::string_view reason) -> core::Error {
    return core::Error{"playback.presentation.layout.unsupported",
                       "This renderer path cannot submit a laid-out frame"}
        .withContext("reason", std::string{reason});
}

} // namespace cuexis::playback::detail
