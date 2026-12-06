// Negative installed-tree probe for the T-10/T-13 export boundary.
//
// GameplaySettlementAccess is an implementation detail. Its prepareBuffer method deliberately has
// no CUEXIS_PLAYBACK_API declaration and is not in the candidate shared export allowlist. This TU
// completes the forward declaration only to force the linker to resolve that exact non-exported
// symbol. The build must fail with LNK2019/unresolved external; if it succeeds, the detail seam has
// leaked into the installed shared ABI.
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/playback_session.hpp>

namespace cuexis::playback::detail {
struct GameplaySettlementAccess {
    static auto prepareBuffer(const cuexis::playback::PlaybackSession&)
        -> cuexis::core::Result<cuexis::playback::GameplaySettlementBuffer>;
};
} // namespace cuexis::playback::detail

int main() {
    cuexis::playback::PlaybackSession session;
    const auto result = cuexis::playback::detail::GameplaySettlementAccess::prepareBuffer(session);
    (void)result;
    return 0;
}