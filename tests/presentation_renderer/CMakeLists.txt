add_executable(cuexis_presentation_renderer_tests
    presentation_renderer_tests.cpp
    test_main.cpp
)

target_compile_features(cuexis_presentation_renderer_tests PRIVATE cxx_std_20)
target_compile_definitions(cuexis_presentation_renderer_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        # The F427 lifecycle case re-invokes this same binary as an isolated child process.
        CUEXIS_PRESENTATION_RENDERER_TEST_BINARY="$<TARGET_FILE:cuexis_presentation_renderer_tests>"
)
target_link_libraries(cuexis_presentation_renderer_tests
    PRIVATE
        cuexis::presentation_renderer
        Catch2::Catch2
)

include(Catch)
catch_discover_tests(cuexis_presentation_renderer_tests)
