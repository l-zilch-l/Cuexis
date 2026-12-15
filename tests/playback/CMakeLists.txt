add_executable(cuexis_playback_tests
    ../pd/presentation_state_tests.cpp
    frame_digest_tests.cpp
    frame_layout_tests.cpp
    mode_parity_tests.cpp
    playback_candidate_tests.cpp
    playback_identity_tests.cpp
    playback_migration_equivalence_tests.cpp
    playback_session_tests.cpp
    playback_source_credential_tests.cpp
    playback_source_tests.cpp
    preparation_characterization_tests.cpp
    playback_v4_animation_tests.cpp
    playback_v4_prepare_tests.cpp
    presentation_shader_budget_tests.cpp
    presentation_shader_tests.cpp
    presentation_tests.cpp
    presentation_extraction_tests.cpp
    presentation_fixture.hpp
    rr_r1_playback_sources_tests.cpp
    runtime_timeline_tests.cpp
    ../presentation/validation_sink.cpp
    ../presentation/validation_sink_canonical.hpp
    ../presentation/validation_sink_common.hpp
    ../presentation/validation_sink_digest.hpp
    ../presentation/validation_sink_frame.cpp
    ../presentation/validation_sink_model.hpp
)

# The ordinary prepare-hook rejection lives only in this test executable: the ordinary Playback
# closure neither declares nor defines a candidate hook, and the candidate build has its single
# real definition in the library.
if(NOT CUEXIS_ENABLE_CHART_V5_CANDIDATE AND CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    target_sources(cuexis_playback_tests PRIVATE playback_candidate_hook_rejection.cpp)
endif()

# Candidate shared tests compile private Playback implementations locally.
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE AND CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
    target_sources(cuexis_playback_tests PRIVATE playback_candidate_metadata_access.cpp
        "${PROJECT_SOURCE_DIR}/engine/playback/src/playback_source_author.cpp"
        "${PROJECT_SOURCE_DIR}/engine/playback/src/compiled_clock_mapping.cpp")
endif()

target_compile_definitions(cuexis_playback_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

target_include_directories(cuexis_playback_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/engine/assets/include
        ${PROJECT_SOURCE_DIR}/engine/core/internal
        ${PROJECT_SOURCE_DIR}/engine/json_support/src
        ${PROJECT_SOURCE_DIR}/engine/playback/experimental_include
        ${PROJECT_SOURCE_DIR}/engine/playback/internal
        ${PROJECT_SOURCE_DIR}/engine/playback/src
        ${PROJECT_SOURCE_DIR}/engine/runtime/internal
        ${PROJECT_SOURCE_DIR}/engine/runtime/include
        ${PROJECT_SOURCE_DIR}/tests/presentation
)

# The frozen R2 materializer oracle uses real Runtime components only in static tests.
if(CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    target_include_directories(cuexis_playback_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/engine/render/include
        ${PROJECT_SOURCE_DIR}/engine/world/include)
    # The laid-out frame bridge keeps its builder and its attach access non-exported, so the
    # private test unit is compiled into this executable in static configurations only.
    target_sources(cuexis_playback_tests PRIVATE
        frame_bridge_tests.cpp
        "${PROJECT_SOURCE_DIR}/engine/playback/src/frame_layout_bridge.cpp")
endif()

target_link_libraries(cuexis_playback_tests
    PRIVATE
        cuexis::audio
        cuexis::animation
        cuexis::chart
        cuexis::chart_tools
        cuexis::cxc
        cuexis::playback
        Catch2::Catch2WithMain
)

# The R1 source-table test calls the private prepare rejection hook in static default builds,
# which needs the complete candidate type. This is a test-only include/link edge; the Playback
# library and the Player never acquire it.
if(TARGET cuexis::cxc_candidate)
    target_link_libraries(cuexis_playback_tests PRIVATE cuexis::cxc_candidate)
endif()

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    target_include_directories(cuexis_playback_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/engine/judgement/internal ${PROJECT_SOURCE_DIR}/app/player/src)
    # The GP-03 contract case drives the runtime kernel's test-only seal/Fold failure points through
    # the real transaction; that internal seam is not installed and is not part of any public header.
    target_include_directories(cuexis_playback_tests PRIVATE ${PROJECT_SOURCE_DIR}/engine/judgement/src)
    target_sources(cuexis_playback_tests PRIVATE ../pd/publication_integration_tests.cpp
        ../pd/projection_adapter_tests.cpp ../pd/projection_integration_tests.cpp
        ../pd/software_transaction_integration_tests.cpp
        "${PROJECT_SOURCE_DIR}/engine/playback/src/presentation_projection.cpp")
    target_link_libraries(cuexis_playback_tests PRIVATE cuexis::execution_host_support)
    target_sources(cuexis_playback_tests PRIVATE ${CUEXIS_EXECUTION_HOST_SOURCES}
        "${PROJECT_SOURCE_DIR}/app/execution_host/frame_observation.cpp"
        "${PROJECT_SOURCE_DIR}/app/player/src/snapshot_scene.cpp")
    target_sources(cuexis_playback_tests PRIVATE ../pd/revision4_physical_budget_tests.cpp
        playback_gameplay_contract_tests.cpp
    playback_gameplay_recovery_tests.cpp
        playback_gameplay_diagnostics_tests.cpp
        playback_gameplay_execution_tests.cpp
        playback_gameplay_fixture.hpp
        rr_advance_contract_tests.cpp
        rr_author_prepared_framing_tests.cpp
        rr_compiled_capsule_contract_tests.cpp
        rr_settlement_buffer_tests.cpp
        rr_settlement_realtime_tests.cpp
        rr_compiled_host_settlement_tests.cpp
        rr_player_realtime_owner_tests.cpp
        rr_safe_resume_tests.cpp
        "${PROJECT_SOURCE_DIR}/app/player/src/player_realtime_owner.cpp"
        ../player/compiled_clock_mapping_tests.cpp
        rr_t17_session_tests.cpp
        rr_session_unload_lifecycle_tests.cpp
        ../judgement/execution_reference.cpp)
    if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
        target_sources(cuexis_playback_tests PRIVATE $<TARGET_OBJECTS:cuexis_playback_entry_object>)
    endif()
    target_link_libraries(cuexis_playback_tests PRIVATE
        cuexis::presentation_renderer cuexis::gameplay_packed cuexis::gameplay_packed_read
        cuexis::gameplay_packed_source cuexis::project cuexis::judgement
        cuexis::judgement_compile cuexis::json_support)
    target_compile_definitions(cuexis_playback_tests
        PRIVATE
            CUEXIS_ENABLE_CHART_V5_CANDIDATE=1
            CUEXIS_S7A78_FIXTURE_DIR="${PROJECT_BINARY_DIR}/s7a78-public-fixture"
    )
    add_test(NAME cuexis_rr_compiled_clock_contract
             COMMAND $<TARGET_FILE:cuexis_playback_tests> "[compiled-clock]")
    # The post-seal projection window is measured with the F135 allocation probe. The probe
    # replaces the replaceable global allocation functions process-wide, so it joins only this
    # executable and only in static builds: a shared Playback DLL allocates outside the probe
    # boundary, so the window stays out of the shared executable and the report records it as not
    # executed rather than as a pass.
    if(CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
        target_sources(cuexis_playback_tests PRIVATE ../support/f135_allocation_probe.cpp)
        target_compile_definitions(cuexis_playback_tests
            PRIVATE CUEXIS_SETTLEMENT_BUFFER_ALLOCATION_PROBE=1)
    endif()
endif()

include(Catch)
catch_discover_tests(cuexis_playback_tests)

add_executable(cuexis_playback_allocation_tests
    ../presentation/validation_sink.cpp
    ../presentation/validation_sink_canonical.hpp
    ../presentation/validation_sink_common.hpp
    ../presentation/validation_sink_digest.hpp
    ../presentation/validation_sink_frame.cpp
    ../presentation/validation_sink_model.hpp
    playback_allocation_tests.cpp
)

target_compile_definitions(cuexis_playback_allocation_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
    # Static tests resolve these helpers from Playback itself.
    target_sources(cuexis_playback_tests PRIVATE $<TARGET_OBJECTS:cuexis_playback_frame_helpers_object>)
    target_sources(cuexis_playback_allocation_tests PRIVATE $<TARGET_OBJECTS:cuexis_playback_frame_helpers_object>)
    target_compile_definitions(cuexis_playback_tests
        PRIVATE
            CUEXIS_PLAYBACK_PARSE_COUNT_PROBE_UNAVAILABLE=1
    )

    target_compile_definitions(cuexis_playback_allocation_tests
        PRIVATE
            CUEXIS_PLAYBACK_ALLOCATION_TEST_SHARED=1
    )
endif()

target_link_libraries(cuexis_playback_allocation_tests
    PRIVATE
        cuexis::playback
        Catch2::Catch2WithMain
)

target_include_directories(cuexis_playback_allocation_tests
    PRIVATE
        ${PROJECT_SOURCE_DIR}/engine/playback/src
)

catch_discover_tests(cuexis_playback_allocation_tests)

add_executable(stage3_performance_probe EXCLUDE_FROM_ALL
    ../presentation/validation_sink.cpp
    ../presentation/validation_sink_canonical.hpp
    ../presentation/validation_sink_common.hpp
    ../presentation/validation_sink_digest.hpp
    ../presentation/validation_sink_frame.cpp
    ../presentation/validation_sink_model.hpp
    stage3_performance_probe.cpp
)

target_compile_definitions(stage3_performance_probe
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

target_link_libraries(stage3_performance_probe
    PRIVATE
        cuexis::playback
)

if(WIN32)
    target_link_libraries(stage3_performance_probe PRIVATE Psapi)
endif()

add_executable(cuexis_s5h_performance_probe
    s5h_performance_probe.cpp
)

target_compile_definitions(cuexis_s5h_performance_probe
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)

target_link_libraries(cuexis_s5h_performance_probe
    PRIVATE
        cuexis::playback
)

if(WIN32)
    target_link_libraries(cuexis_s5h_performance_probe PRIVATE Psapi)
endif()

add_test(
    NAME cuexis_s5h_performance
    COMMAND "${CMAKE_COMMAND}"
        "-DCUEXIS_S5H_PERFORMANCE_PROBE=$<TARGET_FILE:cuexis_s5h_performance_probe>"
        "-DCUEXIS_S5H_OUTPUT=${CMAKE_BINARY_DIR}/s5-h/performance.txt"
        "-DCUEXIS_IMPLEMENTATION_SHA=${CUEXIS_IMPLEMENTATION_SHA}"
        "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
        -P "${PROJECT_SOURCE_DIR}/cmake/VerifyRulesetPreparePerformance.cmake"
)

set_tests_properties(cuexis_s5h_performance PROPERTIES
    LABELS "s5-h;playback;performance"
    TIMEOUT 300
)
