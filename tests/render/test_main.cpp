#define CATCH_CONFIG_RUNNER
#include "../support/subprocess_probe_main.hpp"
#include "lifecycle_probe_entry.hpp"

int main(int argc, char** argv) {
    return cuexis::test_support::runCatchWithSubprocessProbe(
        argc, argv, [](std::string_view mode, std::string_view markerPath) {
            return cuexis::test_support::runRenderOpenGlLifecycleProbe(mode, markerPath);
        });
}
