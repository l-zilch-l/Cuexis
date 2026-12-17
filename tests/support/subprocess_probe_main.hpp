#pragma once

#include "subprocess_probe.hpp"

#include <catch2/catch_session.hpp>

namespace cuexis::test_support {

template <typename ProbeRunner>
inline auto runCatchWithSubprocessProbe(int argc, char** argv, ProbeRunner runProbeChild) -> int {
    const auto mode = readEnvironment(probeModeEnvironment);
    const auto marker = readEnvironment(probeMarkerEnvironment);
    if (mode.has_value() && marker.has_value()) {
        return runProbeChild(*mode, *marker);
    }
    return Catch::Session().run(argc, argv);
}

} // namespace cuexis::test_support
