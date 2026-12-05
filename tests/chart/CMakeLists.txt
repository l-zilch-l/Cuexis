add_executable(cuexis_chart_tests
    animation_template_loader_tests.cpp
    canonical_chart_loader_tests.cpp
    candidate_lowering_tests.cpp
    candidate_assembler_tests.cpp
    canonical_semantic_chart_tests.cpp
    cxt_v2_loader_tests.cpp
    chart_foundation_capacity_tests.cpp
    chart_foundation_hardening_characterization_tests.cpp
    cfu_f4_limits_tests.cpp
    chart_loader_tests.cpp
    chart_migrator_tests.cpp
    chart_runtime_tests.cpp
    chart_v4_loader_tests.cpp
    chart_v4_c2_animation_tests.cpp
    chart_v4_c2_closure_tests.cpp
    chart_v4_c2_fixture.hpp
    chart_v4_resolver_tests.cpp
    chart_writer_tests.cpp
    example_chart_tests.cpp
    limits_tests.cpp
    parse_characterization_tests.cpp
    packed_budget_tests.cpp
    packed_atomic_write_tests.cpp
    packed_chart_primitives_tests.cpp
    packed_chart_io_tests.cpp
    packed_fixture_support.cpp
    packed_fixture_support.hpp
    packed_profile_rejection_tests.cpp
    packed_gameplay_static_tests.cpp
    packed_roundtrip_tests.cpp
    packed_semantic_identity_tests.cpp
    prepared_semantic_identity_tests.cpp
    rr_f302_chart_boundaries.cpp
    rational_beat_tests.cpp
    timing_map_tests.cpp
    behavior_track_tests.cpp
    behavior_candidate_tests.cpp
    uuid_tests.cpp
)

target_compile_definitions(cuexis_chart_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        CUEXIS_BINARY_DIR="${CMAKE_BINARY_DIR}"
        CUEXIS_CHART_WRITER_TEST_ACCESS
)

target_include_directories(cuexis_chart_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/engine/json_support/src
        ${PROJECT_SOURCE_DIR}/engine/chart/src
)

target_link_libraries(cuexis_chart_tests
    PRIVATE
        cuexis::chart
        cuexis::chart_codec
        cuexis::chart_tools
        cuexis::json_support
        Catch2::Catch2WithMain
)

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    target_sources(cuexis_chart_tests PRIVATE rr_candidate_schema_tests.cpp rr_timing_step_tests.cpp)
    # Sample a Step with the candidate Chart timing map through the real BehaviorSystem.
    target_link_libraries(cuexis_chart_tests PRIVATE cuexis::behavior)
endif()

include(Catch)
catch_discover_tests(cuexis_chart_tests)

if(TARGET cuexis_chart_candidate)
    add_test(NAME cuexis_candidate_cli
        COMMAND "${CMAKE_COMMAND}"
            "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DCUEXIS_BINARY_DIR=${CMAKE_BINARY_DIR}"
            "-DCUEXIS_CHART_TESTS=$<TARGET_FILE:cuexis_chart_tests>"
            "-DCUEXIS_CANDIDATE_TOOL=$<TARGET_FILE:cuexis_chart_candidate>"
            "-DCUEXIS_EXPERIMENTAL=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
            -P "${PROJECT_SOURCE_DIR}/cmake/VerifyCandidateCli.cmake")
    set_tests_properties(cuexis_candidate_cli PROPERTIES LABELS "chart;candidate;tools")
endif()

# R4 capacity probe: machine-readable Packed capacity data behind CUEXIS_RUN_PERFORMANCE_PROBE.
add_executable(cuexis_chart_capacity_probe
    chart_capacity_probe.cpp
)

target_compile_definitions(cuexis_chart_capacity_probe
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

target_link_libraries(cuexis_chart_capacity_probe
    PRIVATE
        cuexis::chart
        cuexis::chart_codec
        cuexis::chart_tools
)

if(WIN32)
    target_link_libraries(cuexis_chart_capacity_probe PRIVATE Psapi)
endif()

add_test(
    NAME cuexis_chart_capacity
    COMMAND "${CMAKE_COMMAND}"
        "-DCUEXIS_CHART_CAPACITY_PROBE=$<TARGET_FILE:cuexis_chart_capacity_probe>"
        "-DCUEXIS_CHART_CAPACITY_OUTPUT=${CMAKE_BINARY_DIR}/chart-capacity/capacity.json"
        "-DCUEXIS_IMPLEMENTATION_SHA=${CUEXIS_IMPLEMENTATION_SHA}"
        "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
        -P "${PROJECT_SOURCE_DIR}/cmake/VerifyChartCapacity.cmake"
)

set_tests_properties(cuexis_chart_capacity PROPERTIES
    LABELS "chart;packed;capacity;performance"
    TIMEOUT 900
)
