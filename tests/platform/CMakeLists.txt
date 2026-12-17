# Build-tree-only SDL3 edge: the physical-key test injects real key events with SDL_PushEvent.
# The dependency stays PRIVATE to this test executable and is not part of any distribution or SDK
# install (see the root cuexis_verify_target_dependencies allowlist and THIRD_PARTY_NOTICES.md).
find_package(SDL3 CONFIG REQUIRED)

add_executable(cuexis_platform_sdl_tests
    sdl_window_tests.cpp
)

target_link_libraries(cuexis_platform_sdl_tests
    PRIVATE
        cuexis::platform_sdl
        # Build-tree test-only edge: the physical-key cases inject real SDL key events through
        # SDL_PushEvent, so the test target needs the same SDL linker edge as the platform library.
        # The test target is not part of any distribution or SDK install.
        SDL3::SDL3
        Catch2::Catch2WithMain
)

include(Catch)
catch_discover_tests(cuexis_platform_sdl_tests
    PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy"
)
