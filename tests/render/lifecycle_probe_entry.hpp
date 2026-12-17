#pragma once

#include <string_view>

namespace cuexis::test_support {

[[nodiscard]] auto runRenderOpenGlLifecycleProbe(std::string_view mode, std::string_view markerPath)
    -> int;

} // namespace cuexis::test_support
