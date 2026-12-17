add_executable(cuexis_runtime_tests
    animation_runtime_tests.cpp
    behavior_runtime_tests.cpp
    compiled_sampling_tests.cpp
    migration_equivalence_tests.cpp
    runtime_session_tests.cpp
    ../pd/runtime_transaction_tests.cpp
)
target_include_directories(cuexis_runtime_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/engine/world/internal" "${PROJECT_SOURCE_DIR}/engine/runtime/internal")

target_link_libraries(cuexis_runtime_tests
    PRIVATE
        cuexis::animation
        cuexis::assets
        cuexis::behavior
        cuexis::chart
        cuexis::chart_tools
        cuexis::gameplay
        cuexis::render
        cuexis::runtime
        cuexis::world
        Catch2::Catch2WithMain
)

target_compile_definitions(cuexis_runtime_tests
    PRIVATE
        CUEXIS_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    target_compile_definitions(cuexis_runtime_tests PRIVATE CUEXIS_TEST_BEAT_US_STEPS=1)
endif()

include(Catch)
catch_discover_tests(cuexis_runtime_tests)
