add_executable(cuexis_player_diagnostics_tests
    frame_diagnostics_tests.cpp
    "${PROJECT_SOURCE_DIR}/app/player/src/frame_diagnostics.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_state_name.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/snapshot_scene.cpp"
)
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    # compiled_clock_mapping.cpp is a candidate-only playback implementation unit; the helper it
    # exercises does not exist in the default library closure.
    target_sources(cuexis_player_diagnostics_tests PRIVATE compiled_clock_mapping_tests.cpp)
    if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
        # The clock mapping helper is private to the Playback library.
        target_sources(cuexis_player_diagnostics_tests PRIVATE
            "${PROJECT_SOURCE_DIR}/engine/playback/src/compiled_clock_mapping.cpp")
    endif()
endif()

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
# Build-tree-only SDL3 edge: the real SdlPlayerSurface cases inject SDL key events and the
# trajectory differential reads the production surface. This edge is PRIVATE to the test
# executable and does not enter any distribution or SDK install.
find_package(SDL3 CONFIG REQUIRED)

add_executable(cuexis_player_control_tests
    player_control_fixture.hpp
    frame_diagnostics_loop_tests.cpp
    player_control_load_tests.cpp
    player_control_reload_tests.cpp
    player_control_session_tests.cpp
    player_control_source_tests.cpp
    player_candidate_options_tests.cpp
    player_frame_selection_tests.cpp
    player_keymap_tests.cpp
    rr_player_startup_tests.cpp
    rr_player_commands_tests.cpp
    rr_player_trajectory_tests.cpp
    "${PROJECT_SOURCE_DIR}/app/player/src/player_options.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_frame_selection.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_keymap.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/player_assembly.cpp"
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
        # Test-only source-resolution read probe (R-08/RR-F506). The Player target never defines
        # this macro, so the probe and its counters stay in this test executable.
        CUEXIS_PLAYER_SOURCE_READ_PROBE=1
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
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    # Candidate control tests reuse the candidate-macro AudioWorker already compiled into
    # execution_host_support rather than compiling a second copy with different definitions.
    target_link_libraries(cuexis_player_control_tests PRIVATE cuexis::execution_host_support)
else()
    # Ordinary control tests compile the standalone, non-candidate AudioWorker directly.
    target_sources(cuexis_player_control_tests PRIVATE
        "${PROJECT_SOURCE_DIR}/app/execution_host/audio_worker.cpp")
endif()
target_link_libraries(cuexis_player_control_tests
    PRIVATE
        cuexis::audio
        # The real SdlPlayerSurface cases compile the production assembly unit, so the test
        # executable has the same build-tree device edges the Player links. These edges stay
        # PRIVATE and build-tree only; no SDK install or distribution changes.
        cuexis::audio_sdl
        cuexis::core
        cuexis::cxc
        cuexis::filesystem
        cuexis::json_support
        cuexis::playback
        cuexis::player_support
        cuexis::platform_sdl
        cuexis::presentation_renderer
        cuexis::render
        cuexis::render_opengl
        SDL3::SDL3
        spdlog::spdlog
        Catch2::Catch2WithMain
)

# The shared Playback library intentionally does not export the private Prepared framing attach
# seam. Reuse the production object compiled for both Playback flavors, as the render tests do,
# instead of duplicating its validator in this test executable.
if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
    target_sources(cuexis_player_control_tests PRIVATE
        $<TARGET_OBJECTS:cuexis_playback_frame_layout_attach_object>)
endif()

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
    catch_discover_tests(cuexis_player_control_tests
        PROPERTIES
            FIXTURES_REQUIRED cuexis_gameplay_player_fixture
            ENVIRONMENT "SDL_VIDEODRIVER=dummy")
else()
    catch_discover_tests(cuexis_player_control_tests
        PROPERTIES
            ENVIRONMENT "SDL_VIDEODRIVER=dummy")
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

# Process-level D-16 startup windows: the English Empty window, Escape close, F5 no-op,
# unrecovered/repeated failure windows, F5 recovery, bad chart, missing chart, missing resource, a
# successful load followed by an unresolved runtime/reload failure, and the no-hook Release probes.
# The real executable, window, event loop, framed pixels and exit code are exercised.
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
        reload_invalid_recovered
        release_error_window
        no_source_release_probe
    )
    if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
        list(APPEND cuexis_player_startup_cases judge_unsupported judge_keymap_unreadable)
    endif()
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
    foreach(display_case IN ITEMS
            failed_recovered loaded_then_runtime_failure reload_fail_after_success reload_invalid_recovered)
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
    if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
        # R-07/RR-F418: the execution test line refuses --frame-stats during parsing instead of
        # silently ignoring it. No window or device exists for this case.
        add_test(
            NAME rr_player_startup_execution_frame_stats_rejected
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                "-DCUEXIS_CASE=execution_frame_stats_rejected"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCMAKE_CURRENT_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/run_player_startup.cmake"
        )
        set_tests_properties(rr_player_startup_execution_frame_stats_rejected PROPERTIES
            LABELS "player;startup;process;cli"
            TIMEOUT 60
            RESOURCE_LOCK cuexis_external_consumer)
    endif()
endif()

# S2 production entry selection: the candidate realtime branch must keep its explicit admission
# diagnostics, open only one window/backend stack, and never silently fall back to the legacy
# controller. Positive Stop/Quit process coverage needs a Player-admissible compiled (capsule.5)
# RPA source carrier; the current source-json practice pipeline produces capsule.3 and the beat-us
# publish path cannot yet produce a project the Player loader accepts (see the T-15 S2 evidence
# notes), so these cases cover only the failures that are executable today.
if(TARGET cuexis_player AND CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    foreach(realtime_case IN ITEMS requires_config missing_config profile_rejected)
        add_test(
            NAME rr_player_realtime_${realtime_case}
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                "-DCUEXIS_CASE=${realtime_case}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/run_player_realtime.cmake"
        )
        set_tests_properties(rr_player_realtime_${realtime_case} PROPERTIES
            LABELS "player;realtime;process"
            TIMEOUT 240
            RESOURCE_LOCK cuexis_external_consumer
        )
    endforeach()
    set_tests_properties(rr_player_realtime_profile_rejected PROPERTIES
        SKIP_REGULAR_EXPRESSION "skipped \\(no usable display\\)")
endif()

# S2 positive process evidence over the real candidate Player: the compiled RPA carrier exercises
# the production window/owner/host route and the Debug/candidate-only key hooks. The closing
# cases exercise real host cleanup, with persistent failure under Debug only.
if(WIN32 AND TARGET cuexis_player AND CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    get_property(player_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    foreach(positive_case IN ITEMS
            stop_quit quit_only stop_retry_ignored retry_stop retry_reload retry_cxc_entry
            f506_retry_reload_source_swap f506_delayed_source_swap
            close_failure reload_close_failure close_budget_exhausted frozen_resume silent_natural
            audio_wait_unbounded_retry audio_wait_unbounded_quit
            audio_wait_short_retry audio_wait_short_quit
            audio_wait_long_retry audio_wait_long_quit)
        set(positive_configurations)
        if(positive_case MATCHES "^(close_budget_exhausted|reload_close_failure|f506_retry_reload_source_swap|f506_delayed_source_swap|frozen_resume|audio_wait_.+)$")
            if(player_multi_config)
                set(positive_configurations CONFIGURATIONS Debug)
            elseif(NOT CMAKE_BUILD_TYPE MATCHES "^[Dd][Ee][Bb][Uu][Gg]$")
                continue()
            endif()
        endif()
        add_test(
            NAME rr_player_realtime_positive_${positive_case}
            COMMAND pwsh -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/run_player_positive_realtime.ps1"
                -Player "$<TARGET_FILE:cuexis_player>"
                -Fixture "${PROJECT_SOURCE_DIR}/tests/player/fixtures/realtime-carrier"
                -Case "${positive_case}"
                -LogPath "${CMAKE_CURRENT_BINARY_DIR}/realtime-positive-${positive_case}.log"
            ${positive_configurations})
        set_tests_properties(rr_player_realtime_positive_${positive_case} PROPERTIES
            LABELS "player;realtime;process;positive"
            TIMEOUT 240
            RESOURCE_LOCK cuexis_external_consumer
            SKIP_REGULAR_EXPRESSION "skipped \(no usable display\)")
    endforeach()
endif()
