add_executable(cuexis_gameplay_packed_tests gameplay_capsule_test_fixture.hpp
    gameplay_capsule_roundtrip_tests.cpp
    gameplay_capsule_revision_tests.cpp hash_work_tests.cpp hash_core_tests.cpp revision4_entry_tests.cpp ../chart/packed_fixture_support.cpp)
target_compile_features(cuexis_gameplay_packed_tests PRIVATE cxx_std_20)
if(CUEXIS_PD_ALLOCATION_PROBE_RESOURCE_ONLY)
    # A header-prefixed global new/delete replacement cannot cross a C++ runtime DLL boundary.
    # Keep every test, observing the explicit hash PMR upstream in this topology instead.
    target_compile_definitions(cuexis_gameplay_packed_tests PRIVATE
        CUEXIS_PD_ALLOCATION_PROBE_RESOURCE_ONLY=1
    )
endif()
target_include_directories(cuexis_gameplay_packed_tests PRIVATE
    ../judgement
    ../chart
    ${PROJECT_SOURCE_DIR}/engine/chart/src
    ${PROJECT_SOURCE_DIR}/engine/gameplay_packed/src
)
target_link_libraries(cuexis_gameplay_packed_tests PRIVATE
    cuexis::gameplay_packed
    cuexis::chart_tools
    cuexis::json_support
    Catch2::Catch2WithMain
)
include(Catch)
catch_discover_tests(cuexis_gameplay_packed_tests PROPERTIES LABELS "gameplay_packed")

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    # The legacy hash tests replace global new/delete. The schema validator DLL
    # frees source-compiler allocations and requires an ordinary executable heap.
    add_executable(cuexis_gameplay_packed_source_tests
        compiled_chart_scene_tests.cpp
        compiled_chart_graph_tests.cpp
        compiled_payload_literal_tests.cpp
        compiled_artifact_contract_tests.cpp
        compiled_source_roundtrip_tests.cpp
        compiled_anchor_beats_tests.cpp)
    target_include_directories(cuexis_gameplay_packed_source_tests PRIVATE
        "${PROJECT_SOURCE_DIR}/engine/gameplay_packed/src")
    target_link_libraries(cuexis_gameplay_packed_source_tests PRIVATE
        cuexis::gameplay_packed_source cuexis::project cuexis::json_support Catch2::Catch2WithMain)
    catch_discover_tests(cuexis_gameplay_packed_source_tests PROPERTIES LABELS "gameplay_packed;compiled_source")
    add_dependencies(cuexis_gameplay_packed_tests cuexis_gameplay_packed_source_tests)
endif()
