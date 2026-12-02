// Private Prepared framing attachment. This unit is compiled once into both Playback flavors and,
// through the shared test object target, reused verbatim by the shared render tests. The attach
// symbol is intentionally not exported; keeping the definition here lets tests exercise the real
// implementation without a copied validator.

#include "frame_layout_internal.hpp"
#include "playback_session_internal.hpp"
#include <cuexis/playback/frame_layout_access.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::playback::detail {
namespace {

using experimental::AspectRatio;
using experimental::FrameFraming;

constexpr std::uint32_t maxAspectComponent = 2147483647U;
constexpr std::size_t maxFramingCount = 16;

[[nodiscard]] auto invalidFraming(std::size_t index, std::string_view reason) -> core::Error {
    return core::Error{"playback.presentation.layout.invalid_framing",
                       "A prepared framing entry is outside its accepted domain"}
        .withContext("index", std::to_string(index))
        .withContext("reason", std::string{reason});
}

} // namespace

auto FrameLayoutAccess::attachFramings(PreparedPlayback& prepared,
                                       std::span<const FrameFraming> table)
    -> core::Result<void> try {
    if (!prepared.state_ || !prepared.state_->ownerThread.isCurrent() || !prepared.valid()) {
        return core::unexpected(core::Error{
            "playback.prepared.invalid", "PreparedPlayback is empty or belongs to another thread"});
    }
    if (table.size() > maxFramingCount) {
        return core::unexpected(core::Error{"playback.presentation.layout.invalid_framing",
                                            "Prepared framing table exceeds its capacity"}
                                    .withContext("count", std::to_string(table.size())));
    }
    std::vector<AspectRatio> seen;
    seen.reserve(table.size());
    for (std::size_t index = 0; index < table.size(); ++index) {
        const auto& framing = table[index];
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
            return core::unexpected(invalidFraming(index, "vertical_scale"));
        }
        const auto reduced = reducedAspect(framing.aspect);
        if (reduced.width != framing.aspect.width || reduced.height != framing.aspect.height) {
            return core::unexpected(invalidFraming(index, "unreduced_aspect"));
        }
        const auto duplicate = std::find_if(seen.begin(), seen.end(), [&](AspectRatio candidate) {
            return candidate.width == reduced.width && candidate.height == reduced.height;
        });
        if (duplicate != seen.end()) {
            auto error = invalidFraming(index, "duplicate_aspect");
            error.withContext("duplicate_index",
                              std::to_string(static_cast<std::size_t>(duplicate - seen.begin())));
            return core::unexpected(std::move(error));
        }
        seen.push_back(reduced);
    }
    std::vector<FrameFraming> copy;
    copy.assign(table.begin(), table.end());
    prepared.state_->framings = std::move(copy);
    return {};
} catch (const std::bad_alloc&) {
    return core::unexpected(invalidFraming(0, "allocation"));
} catch (...) {
    return core::unexpected(invalidFraming(0, "allocation"));
}

} // namespace cuexis::playback::detail