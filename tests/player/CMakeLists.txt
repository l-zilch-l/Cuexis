add_executable(cuexis_player_diagnostics_tests
    frame_diagnostics_tests.cpp
    compiled_clock_mapping_tests.cpp
    "${PROJECT_SOURCE_DIR}/app/player/src/frame_diagnostics.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_state_name.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/snapshot_scene.cpp"
    # The private compiled-clock helper has no installed or exported surface yet; the unit keeps
    # its own translation unit until the Playback runtime transaction consumes it.
    "${PROJECT_SOURCE_DIR}/engine/playback/src/compiled_clock_mapping.cpp"
)

target_compile_features(cuexis_player_diagnostics_tests PRIVATE cxx_std_20)
target_include_directories(cuexis_player_diagnostics_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/app/player/src"
        "${PROJECT_SOURCE_DIR}/engine/playback/src"
)
target_link_libraries(cuexis_player_diagnostics_tests
    PRIVATE
        cuexis::audio
        cuexis::core
        cuexis::playback
        cuexis::render
        Catch2::Catch2WithMain
)

include(Catch)
catch_discover_tests(cuexis_player_diagnostics_tests)

# The application command layer without a GPU, a window, or an audio device. It compiles the
# control layer directly and drives it with the neutral TestPresentationRenderer plus the shared
# fake audio transport, so the transition table and the staged transaction failures are testable
# headlessly. The logging target is imported here because the Player directory scope owns it.
find_package(spdlog CONFIG REQUIRED)

add_executable(cuexis_player_control_tests
    player_control_fixture.hpp
    frame_diagnostics_loop_tests.cpp
    player_control_load_tests.cpp
    player_control_session_tests.cpp
    player_control_source_tests.cpp
    player_candidate_options_tests.cpp
    rr_player_startup_tests.cpp
    rr_player_commands_tests.cpp
    "${PROJECT_SOURCE_DIR}/app/player/src/player_options.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_control.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_control_transaction.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_control_frame_loop.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_gameplay.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_log.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/frame_diagnostics.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_state_name.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/snapshot_scene.cpp"
)

target_compile_features(cuexis_player_control_tests PRIVATE cxx_std_20)
target_compile_definitions(cuexis_player_control_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        CUEXIS_BUILD_DIR="${PROJECT_BINARY_DIR}"
)
target_include_directories(cuexis_player_control_tests
    PRIVATE
        "${PROJECT_SOURCE_DIR}/app/player/src"
        "${PROJECT_SOURCE_DIR}/engine/playback/experimental_include"
        # The test executable compiles the production control unit directly, so it needs the same
        # build-only source credential root as the Player target.
        "${PROJECT_SOURCE_DIR}/engine/core/internal"
        "${PROJECT_SOURCE_DIR}/engine/playback/internal"
        "${PROJECT_SOURCE_DIR}/tests/audio"
)
target_link_libraries(cuexis_player_control_tests
    PRIVATE
        cuexis::audio
        cuexis::core
        cuexis::filesystem
        cuexis::playback
        cuexis::player_support
        cuexis::presentation_renderer
        cuexis::render
        spdlog::spdlog
        Catch2::Catch2WithMain
)

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    # The policy header consumes candidate-only GameplayAdvanceDecision/GameplayResult, which the
    # default shared library does not instantiate. Keep the unit in the candidate configuration.
    target_sources(cuexis_player_control_tests PRIVATE session_control_policy_tests.cpp)
    target_sources(cuexis_player_control_tests PRIVATE player_gameplay_tests.cpp)
    target_link_libraries(cuexis_player_control_tests PRIVATE cuexis::cxc_candidate)
    add_test(NAME cuexis_gameplay_player_fixture COMMAND cuexis_playback_tests "[.candidate-gameplay-fixture]")
    set_tests_properties(cuexis_gameplay_player_fixture PROPERTIES
        FIXTURES_SETUP cuexis_gameplay_player_fixture LABELS "candidate;gameplay;player;headless"
        RESOURCE_LOCK cuexis_external_consumer)
    catch_discover_tests(cuexis_player_control_tests PROPERTIES FIXTURES_REQUIRED cuexis_gameplay_player_fixture)
else()
    catch_discover_tests(cuexis_player_control_tests)
endif()

# Shared-library consumer for the experimental laid-out frame surface. It is a separate executable
# on purpose: rr_frame_layout_shared runs it against the same Cuexis::Playback binary the real
# Player links, before the Player smoke run.
add_executable(cuexis_frame_layout_shared_consumer frame_layout_shared_consumer.cpp)
target_compile_features(cuexis_frame_layout_shared_consumer PRIVATE cxx_std_20)
target_compile_definitions(cuexis_frame_layout_shared_consumer PRIVATE
    CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(cuexis_frame_layout_shared_consumer PRIVATE
    "${PROJECT_SOURCE_DIR}/engine/playback/experimental_include")
target_link_libraries(cuexis_frame_layout_shared_consumer PRIVATE
    cuexis::playback
    cuexis::core
)

# Process-level D-16 startup windows: the Empty window with drawn Chinese strokes, Escape close, F5
# no-op, unrecovered/repeated failure windows, F5 recovery, bad chart, missing chart, missing
# resource, a successful load followed by an unresolved runtime/reload failure, and the no-hook
# Release probes. The real executable, window, event loop, framed pixels and exit code are exercised.
if(TARGET cuexis_player)
    set(cuexis_player_startup_cases
        no_source
        no_source_f5
        esc_close
        failed_unrecovered
        failed_repeated
        failed_recovered
        bad_chart
        missing_chart
        missing_resource
        loaded_then_runtime_failure
        reload_fail_after_success
        release_error_window
        no_source_release_probe
    )
    if(NOT (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CUEXIS_ENABLE_CHART_V5_CANDIDATE))
        # A Release production build has the D-16 windows but no automation hooks. Only the probes
        # that do not require closing the window through a hook are registered.
        set(cuexis_player_startup_cases
            release_error_window
            release_empty_window
            no_source_release_probe
        )
    endif()
    foreach(startup_case IN LISTS cuexis_player_startup_cases)
        add_test(
            NAME rr_player_startup_${startup_case}
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                "-DCUEXIS_CASE=${startup_case}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/run_player_startup.cmake"
        )
        set_tests_properties(rr_player_startup_${startup_case} PROPERTIES
            LABELS "player;startup;process"
            TIMEOUT 240
            RESOURCE_LOCK cuexis_external_consumer
        )
    endforeach()
    # Real rendered-window cases on a machine without a display: the script prints this line before
    # returning, and ctest turns it into Skipped instead of Passed.
    foreach(display_case IN ITEMS failed_recovered loaded_then_runtime_failure reload_fail_after_success)
        if(TEST rr_player_startup_${display_case})
            set_tests_properties(rr_player_startup_${display_case} PROPERTIES
                SKIP_REGULAR_EXPRESSION "skipped \\(no usable display\\)")
        endif()
    endforeach()
    if(NOT (CMAKE_BUILD_TYPE STREQUAL "Debug" OR CUEXIS_ENABLE_CHART_V5_CANDIDATE))
        set_tests_properties(rr_player_startup_no_source_release_probe PROPERTIES TIMEOUT 60)
    endif()
    # The real-window probes need Windows and PowerShell. Where the helper is unavailable the
    # script prints a skip line and ctest records Skipped, never Passed.
    foreach(probe_case IN ITEMS release_error_window release_empty_window)
        if(TEST rr_player_startup_${probe_case})
            set_tests_properties(rr_player_startup_${probe_case} PROPERTIES
                SKIP_REGULAR_EXPRESSION "skipped \\(helper unavailable\\)")
        endif()
    endforeach()
endif()
