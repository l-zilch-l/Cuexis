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
    if (auto valid = validatePreparedFramings(table); !valid) {
        return valid;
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