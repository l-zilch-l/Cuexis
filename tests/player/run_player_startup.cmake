# Process-level verification for the D-16 startup windows. Every case starts the real Player
# executable from this build tree, so the window, the event loop, the drawn pixels and the exit code
# are the production path. Debug/candidate builds read the CUEXIS_PLAYER_TEST_* variables; a Release
# build has the same D-16 behavior but no automation input.
#
# Empty and failure-only cases use the SDL dummy driver (the shell window has no OpenGL context).
# Cases that continue into the normal rendered Player use the real video driver and print
# "skipped (no usable display)" when this machine has no display; the ctest property
# SKIP_REGULAR_EXPRESSION turns that into a Skipped result.

# CMP0219 (backslashes in macro arguments): this script passes regex escapes through macros such as
# require_case_output. Opt into the new behavior explicitly so the policy warning cannot reappear.
if(POLICY CMP0219)
    cmake_policy(SET CMP0219 NEW)
endif()

if(NOT DEFINED CUEXIS_PLAYER OR NOT EXISTS "${CUEXIS_PLAYER}")
    message(FATAL_ERROR "CUEXIS_PLAYER must name an existing executable")
endif()

# Test-only override used to prove the SKIP_REGULAR_EXPRESSION wiring: no display is started and the
# script must be reported as Skipped by ctest, not Passed.
# Normalize Windows paths to CMake form: CMP0219 NEW makes macro argument expansion strict about
# undefined backslash escapes, so a raw drive path such as E:\cw-fix-t15\... must not reach the
# unquoted `${ARGN}` expansion of the run macros.
foreach(path_variable IN ITEMS CUEXIS_PLAYER CUEXIS_SOURCE_DIR CMAKE_CURRENT_BINARY_DIR)
    if(DEFINED ${path_variable})
        file(TO_CMAKE_PATH "${${path_variable}}" ${path_variable})
    endif()
endforeach()

if(DEFINED ENV{CUEXIS_PLAYER_TEST_FORCE_NO_DISPLAY})
    message(STATUS "skipped (no usable display)")
    return()
endif()

macro(run_player_case expected_result)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env ${ARGN}
        RESULT_VARIABLE case_result
        OUTPUT_VARIABLE case_stdout
        ERROR_VARIABLE case_stderr
        TIMEOUT 180
    )
    set(case_output "${case_stdout}\n${case_stderr}")
    if(NOT case_result EQUAL ${expected_result})
        message(FATAL_ERROR
            "Cuexis Player exited with ${case_result}, expected ${expected_result}\n"
            "stdout:\n${case_stdout}\n"
            "stderr:\n${case_stderr}")
    endif()
endmacro()

macro(run_player_case_allow_any_result)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env ${ARGN}
        RESULT_VARIABLE case_result
        OUTPUT_VARIABLE case_stdout
        ERROR_VARIABLE case_stderr
        TIMEOUT 180
    )
    set(case_output "${case_stdout}\n${case_stderr}")
endmacro()

# Short-timeout run for the no-hook Release probes: the window cannot close itself, so waiting the
# full case timeout would only delay the explicit window-alive probe below.
macro(run_player_case_probe)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env ${ARGN}
        RESULT_VARIABLE case_result
        OUTPUT_VARIABLE case_stdout
        ERROR_VARIABLE case_stderr
        TIMEOUT 8
    )
    set(case_output "${case_stdout}\n${case_stderr}")
endmacro()

# Functions, not macros: CMP0219 NEW makes macro arguments preserve backslashes, which silently
# double-escapes regex patterns such as "\\]" on newer CMake versions. Function arguments keep the
# caller's string as written, so the same regex works on both old and new CMake.
function(require_case_output expected_pattern)
    if(NOT case_output MATCHES "${expected_pattern}")
        message(FATAL_ERROR
            "Cuexis Player output did not match '${expected_pattern}'\n${case_output}")
    endif()
endfunction()

# Assert a pattern against a single log line. Splitting with string(ASCII) avoids escape
# ambiguities across CMake policy versions, and matching line by line means a pattern such as
# "shell_pixels\] non_background_pixels=..." can never match across two unrelated log lines.
function(require_case_line_output expected_pattern)
    string(ASCII 13 carriage_return)
    string(ASCII 10 line_feed)
    string(REPLACE "${carriage_return}" "" normalized "${case_output}")
    string(REPLACE "${line_feed}" ";" lines "${normalized}")
    foreach(line IN LISTS lines)
        if(line MATCHES "${expected_pattern}")
            return()
        endif()
    endforeach()
    message(FATAL_ERROR
        "No single Cuexis Player log line matched '${expected_pattern}'\n${case_output}")
endfunction()

# Like require_case_line_output, but requires an exact number of matching log lines.
function(require_case_line_output_count expected_pattern expected_count)
    string(ASCII 13 carriage_return)
    string(ASCII 10 line_feed)
    string(REPLACE "${carriage_return}" "" normalized "${case_output}")
    string(REPLACE "${line_feed}" ";" lines "${normalized}")
    set(match_count 0)
    foreach(line IN LISTS lines)
        if(line MATCHES "${expected_pattern}")
            math(EXPR match_count "${match_count} + 1")
        endif()
    endforeach()
    if(NOT match_count EQUAL "${expected_count}")
        message(FATAL_ERROR
            "Expected ${expected_count} Cuexis Player log lines matching '${expected_pattern}', found ${match_count}\n${case_output}")
    endif()
endfunction()

function(require_case_absent_output forbidden_pattern)
    if(case_output MATCHES "${forbidden_pattern}")
        message(FATAL_ERROR
            "Cuexis Player output unexpectedly matched '${forbidden_pattern}'\n${case_output}")
    endif()
endfunction()

function(skip_without_display)
    # A runner without a usable display can fail either when creating the SDL window or, after the
    # startup error window recovers into the normal path, when the OpenGL backend cannot be created.
    # Both mean "this machine cannot run the real rendered-window case", so report a Skipped result
    # instead of failing on the machine's GL capability.
    if(case_output MATCHES "platform\\.sdl\\.(window_create_failed|init_failed)" OR
       case_output MATCHES
           "render\\.opengl\\.(version_unsupported|backend_unavailable|context_create_failed|profile_unsupported|loader_failed)")
        set(skip_without_display_result TRUE PARENT_SCOPE)
        message(STATUS "skipped (no usable display)")
    else()
        set(skip_without_display_result FALSE PARENT_SCOPE)
    endif()
endfunction()

# Requires the readback evidence that actual pixels differ from the background.
function(require_drawn_pixels)
    require_case_line_output("player.startup.shell_drawn\\] ascii_bytes=[1-9][0-9]*")
    require_case_line_output("player.startup.shell_pixels\\] non_background_pixels=[1-9][0-9]*")
    require_case_line_output("player.startup.shell_pixels\\] non_background_pixels=[1-9][0-9]* hash=[1-9][0-9]* size=[1-9][0-9]*x[1-9][0-9]*")
endfunction()

if(CUEXIS_CASE STREQUAL "no_source")
    run_player_case(0
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}"
    )
    require_case_output("player.startup.empty")
    require_case_line_output("player.startup.shell_drawn\\] ascii_bytes=[1-9][0-9]* draws=1")
    require_drawn_pixels()
    require_case_output("player.startup.empty_closed")
elseif(CUEXIS_CASE STREQUAL "no_source_f5")
    run_player_case(0
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=12
        CUEXIS_PLAYER_TEST_AUTORELOAD_FRAMES=4
        CUEXIS_PLAYER_TEST_AUTORELOAD_COUNT=2
        "${CUEXIS_PLAYER}"
    )
    require_case_output("player.startup.empty_reload_ignored")
    require_case_absent_output("player.startup.failure_window")
elseif(CUEXIS_CASE STREQUAL "esc_close")
    # A real SDL Escape key-down is pushed into the window queue; the surface maps it to Quit and the
    # Empty window closes with 0, without the auto-close frame counter.
    run_player_case(0
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_PRESS_ESCAPE_AFTER_FRAMES=5
        "${CUEXIS_PLAYER}"
    )
    require_case_output("player.startup.empty")
    require_case_output("player.startup.empty_closed")
elseif(CUEXIS_CASE STREQUAL "failed_unrecovered")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --project "${CUEXIS_PLAYER}.missing-project"
    )
    require_case_output("player.startup.failure_window")
    require_case_line_output("player.startup.shell_drawn\\] ascii_bytes=[1-9][0-9]* draws=1")
    require_drawn_pixels()
    require_case_output("player.project.load_failed")
    require_case_absent_output("player.startup.empty_closed")
elseif(CUEXIS_CASE STREQUAL "failed_repeated")
    # Two F5 retries both fail; the window text must show each current attempt's own reason. The
    # third attempt stays unresolved and closing must be non-zero.
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_FAIL_PREPARE_COUNT=3
        CUEXIS_PLAYER_TEST_AUTORELOAD_FRAMES=4
        CUEXIS_PLAYER_TEST_AUTORELOAD_COUNT=2
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=20
        "${CUEXIS_PLAYER}" --project "${CUEXIS_PLAYER}.missing-project"
    )
    require_case_line_output("player.startup.shell_text_updated\\] attempt=2 ascii_bytes=[0-9]+ reason=Injected startup prepare failure attempt 2")
    require_case_line_output("player.startup.shell_text_updated\\] attempt=3 ascii_bytes=[0-9]+ reason=Injected startup prepare failure attempt 3")
    # Same-line check without regex newline escapes (CMP0219-safe): no attempt-1 reason may appear
    # after the attempt=3 update. The info-level window updates go to stdout; stderr repeats the
    # failure diagnostics, so the ordering check uses stdout.
    string(FIND "${case_stdout}" "attempt=3" attempt3_position)
    if(attempt3_position EQUAL -1)
        message(FATAL_ERROR "Cuexis Player stdout has no attempt=3 window update\n${case_stdout}")
    endif()
    string(SUBSTRING "${case_stdout}" ${attempt3_position} -1 after_attempt3)
    string(FIND "${after_attempt3}" "failure attempt 1" stale_reason_position)
    if(NOT stale_reason_position EQUAL -1)
        message(FATAL_ERROR
            "Cuexis Player kept an old attempt-1 reason after attempt=3\n${case_stdout}")
    endif()
    require_case_output("player.startup.unrecovered_close")
elseif(CUEXIS_CASE STREQUAL "failed_recovered")
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(stage3_project "${CUEXIS_SOURCE_DIR}/assets/projects/stage3_project")
    if(NOT EXISTS "${stage3_project}")
        message(FATAL_ERROR "Missing sample project ${stage3_project}")
    endif()
    run_player_case_allow_any_result(
        CUEXIS_PLAYER_TEST_FAIL_PREPARE_COUNT=1
        CUEXIS_PLAYER_TEST_AUTORELOAD_FRAMES=4
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=240
        CUEXIS_PLAYER_TEST_QUIT_AFTER_RECOVERY=1
        "${CUEXIS_PLAYER}" --project "${stage3_project}"
    )
    skip_without_display()
    if(skip_without_display_result)
        return()
    endif()
    if(NOT case_result EQUAL 0)
        message(FATAL_ERROR "Cuexis Player exited with ${case_result}, expected 0\n${case_output}")
    endif()
    require_case_output("player.startup.failure_window")
    require_case_output("player.test.injected_startup_failure")
    require_case_output("player.startup.reload")
    require_case_output("player.startup.recovered")
    require_case_output("player.startup.recovered_paused")
    require_case_absent_output("player.startup.unrecovered_close")
elseif(CUEXIS_CASE STREQUAL "bad_chart")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_bad_chart.json" "{ not json\n")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_bad_chart.json"
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("playback.chart.load_failed")
    require_case_absent_output("player.startup.empty_closed")
elseif(CUEXIS_CASE STREQUAL "judge_unsupported")
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(chart "${CUEXIS_SOURCE_DIR}/assets/charts/stage1a_example.cuexis.chart.json")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${chart}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.judge.profile_unsupported")
    require_case_absent_output("player.startup_phase\] transport_playing")

    set(v3_chart "${CUEXIS_SOURCE_DIR}/assets/charts/stage2_example.cuexis.chart.json")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${v3_chart}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.judge.profile_unsupported")
    require_case_absent_output("playback.capability.preflight_failed")
    require_case_absent_output("player.startup_phase\] transport_playing")

    set(v4_chart "${CUEXIS_SOURCE_DIR}/tests/fixtures/chart_format_update/valid/chart_v4_static_migration.json")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${v4_chart}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.judge.profile_unsupported")
    require_case_absent_output("playback.capability.preflight_failed")
    require_case_absent_output("player.startup_phase\] transport_playing")

    # A malformed opened chart must keep the ordinary Reader error instead of being reported as
    # an unsupported judgement profile. The same single read supplies the validation.
    set(bad_chart "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_judge_bad_chart.json")
    file(WRITE "${bad_chart}" "{\"format\":\n")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${bad_chart}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("playback.chart.load_failed")
    require_case_output("diagnostic_code=json.parse.syntax_error")
    require_case_absent_output("player.judge.profile_unsupported")
    require_case_absent_output("player.startup_phase\] transport_playing")

    # Automatic mode prepares the main-music Project before formal admission. Explicit mode
    # conflicts and Reader failures keep their own diagnostics.
    set(audio_project "${CUEXIS_SOURCE_DIR}/assets/projects/stage1d_project")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --project "${audio_project}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.judge.profile_unsupported")
    require_case_absent_output("playback.mode.content_mismatch")
    require_case_absent_output("player.startup_phase\] transport_playing")

    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --project "${audio_project}" --mode chart --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("playback.mode.content_mismatch")
    require_case_absent_output("player.judge.profile_unsupported")
    require_case_absent_output("player.startup_phase\] transport_playing")

    # Opening the same music Chart directly supplies no asset database. Automatic mode must
    # reach audio resource acquisition and surface its error before formal admission.
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart
            "${audio_project}/assets/charts/stage1d_example.cuexis.chart.json" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("playback.content.asset_database_missing")
    require_case_absent_output("player.judge.profile_unsupported")
    require_case_absent_output("playback.mode.content_mismatch")
    require_case_absent_output("player.startup_phase\] transport_playing")

    set(bad_audio_parent "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_judge_audio_bad")
    file(COPY "${CUEXIS_SOURCE_DIR}/assets/projects/stage1d_project" DESTINATION "${bad_audio_parent}")
    set(bad_audio_project "${bad_audio_parent}/stage1d_project")
    file(WRITE "${bad_audio_project}/assets/charts/stage1d_example.cuexis.chart.json" "{\"format\":\n")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --project "${bad_audio_project}" --judge
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("playback.chart.load_failed")
    require_case_output("diagnostic_code=json.parse.syntax_error")
    require_case_absent_output("player.judge.profile_unsupported")
    require_case_absent_output("playback.mode.content_mismatch")
    require_case_absent_output("player.startup_phase\] transport_playing")
elseif(CUEXIS_CASE STREQUAL "judge_keymap_unreadable")
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(chart "${CUEXIS_SOURCE_DIR}/assets/charts/stage1a_example.cuexis.chart.json")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${chart}" --judge
            --keymap "${CMAKE_CURRENT_BINARY_DIR}/missing-player-keymap.json"
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.judge.keymap_unreadable")
    require_case_absent_output("player.startup_phase\] transport_playing")
elseif(CUEXIS_CASE STREQUAL "missing_chart")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_missing_chart.json"
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_output("player.chart.open_failed")
elseif(CUEXIS_CASE STREQUAL "missing_resource")
    # Copy the sample project and remove one referenced asset: the content is syntactically valid
    # but its resource closure cannot be prepared, which must keep the error window open.
    set(project_copy "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_missing_resource")
    file(REMOVE_RECURSE "${project_copy}")
    file(COPY "${CUEXIS_SOURCE_DIR}/assets/projects/stage3_project" DESTINATION "${project_copy}")
    file(REMOVE "${project_copy}/stage3_project/assets/textures/checker.texture.bin")
    run_player_case(1
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --project "${project_copy}/stage3_project"
    )
    require_case_output("player.startup.failure_window")
    require_drawn_pixels()
    require_case_absent_output("player.startup.empty_closed")
elseif(CUEXIS_CASE STREQUAL "loaded_then_runtime_failure")
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(stage3_project "${CUEXIS_SOURCE_DIR}/assets/projects/stage3_project")
    run_player_case_allow_any_result(
        CUEXIS_PLAYER_TEST_FAIL_RUNTIME_AFTER_FRAMES=3
        "${CUEXIS_PLAYER}" --project "${stage3_project}"
    )
    skip_without_display()
    if(skip_without_display_result)
        return()
    endif()
    if(NOT case_result EQUAL 1)
        message(FATAL_ERROR "Cuexis Player exited with ${case_result}, expected 1\n${case_output}")
    endif()
    require_case_line_output("player.startup_phase\\] transport_playing")
    require_case_output("player.test.injected_runtime_failure")
elseif(CUEXIS_CASE STREQUAL "reload_fail_after_success")
    # A successful load and play, then F5 reloads the same source after the test scenario removes it:
    # the unresolved reload failure closes non-zero.
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(project_copy "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_reload_fail")
    file(REMOVE_RECURSE "${project_copy}")
    file(COPY "${CUEXIS_SOURCE_DIR}/assets/projects/stage3_project" DESTINATION "${project_copy}")
    run_player_case_allow_any_result(
        CUEXIS_PLAYER_TEST_RELOAD_AFTER_FRAMES=10
        CUEXIS_PLAYER_TEST_RELOAD_REMOVE_SOURCE=1
        "${CUEXIS_PLAYER}" --project "${project_copy}/stage3_project"
    )
    skip_without_display()
    if(skip_without_display_result)
        return()
    endif()
    if(NOT case_result EQUAL 1)
        message(FATAL_ERROR "Cuexis Player exited with ${case_result}, expected 1\n${case_output}")
    endif()
    require_case_line_output("player.startup_phase\\] transport_playing")
    require_case_line_output("player\\.reload\\.error_page\\] message=Reload failed.*commands=[1-9][0-9]*")
    require_case_output("player.session.failure_unresolved")
elseif(CUEXIS_CASE STREQUAL "reload_invalid_recovered")
    # Use a fresh case-only copy of the demo package. The product hook replaces only
    # rr-reload-test.cxc with the adjacent rr-reload-test.cxc.invalid bytes, then restores it
    # after exercising F5 recovery into paused playback.
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    set(reload_case_dir
        "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_reload_invalid_recovered")
    file(REMOVE_RECURSE "${reload_case_dir}")
    file(MAKE_DIRECTORY "${reload_case_dir}")
    set(reload_package "${reload_case_dir}/rr-reload-test.cxc")
    set(reload_invalid_package "${reload_package}.invalid")
    file(COPY_FILE "${CUEXIS_SOURCE_DIR}/assets/projects/demo20s.cxc" "${reload_package}")
    file(WRITE "${reload_invalid_package}" "not a valid CXC package\n")
    run_player_case_allow_any_result(
        CUEXIS_PLAYER_TEST_RELOAD_AFTER_FRAMES=5
        CUEXIS_PLAYER_TEST_RELOAD_INVALID_CXC=1
        "${CUEXIS_PLAYER}" --cxc "${reload_package}" --mode chart
    )
    skip_without_display()
    if(skip_without_display_result)
        return()
    endif()
    if(NOT case_result EQUAL 0)
        message(FATAL_ERROR "Cuexis Player exited with ${case_result}, expected 0\n${case_output}")
    endif()
    require_case_line_output_count(
        "player\\.reload\\.error_page\\] message=Invalid CXC package.*F5: retry.*Esc: close.*commands=[1-9][0-9]*"
        2)
    require_case_output("playback\\.source\\.cxc_invalid")
    require_case_line_output("player\\.reload\\.recovered\\] state=paused")
elseif(CUEXIS_CASE STREQUAL "release_error_window")
    # Registered in both configurations. Debug/candidate builds close through the automation hooks;
    # a hook-less Release build must keep the real error window open, report the diagnostic on
    # stderr and exit non-zero when the process is terminated.
    run_player_case_probe(
        SDL_VIDEODRIVER=dummy
        CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
        "${CUEXIS_PLAYER}" --chart "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_missing_chart.json"
    )
    if(case_result EQUAL 1)
        require_case_output("player.startup.failure_window")
        require_drawn_pixels()
        require_case_output("player.chart.open_failed")
    elseif(case_result MATCHES "timeout")
        if(NOT DEFINED CUEXIS_SOURCE_DIR)
            message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
        endif()
        find_program(CUEXIS_PWSH_EXECUTABLE NAMES pwsh powershell)
        if(NOT CUEXIS_PWSH_EXECUTABLE)
            message(STATUS "skipped (helper unavailable)")
            return()
        endif()
        execute_process(
            COMMAND "${CUEXIS_PWSH_EXECUTABLE}" -NoProfile -File
                    "${CUEXIS_SOURCE_DIR}/cmake/VerifyPlayerWindowAlive.ps1"
                    -Player "${CUEXIS_PLAYER}"
                    -Mode chart
                    -Target "${CMAKE_CURRENT_BINARY_DIR}/rr_player_startup_missing_chart.json"
                    -ExpectedCode "player.chart.open_failed"
            RESULT_VARIABLE probe_result
            OUTPUT_VARIABLE probe_output
            ERROR_VARIABLE probe_error
            TIMEOUT 60
        )
        if(probe_result EQUAL 2)
            message(STATUS "skipped (helper unavailable)")
            return()
        endif()
        if(NOT probe_result EQUAL 0)
            message(FATAL_ERROR "The no-hook error-window probe failed: ${probe_error}\n${probe_output}")
        endif()
        if(NOT probe_output MATCHES "real_exit_code=[1-9][0-9]*")
            message(FATAL_ERROR "The probe did not report a real non-zero close: ${probe_output}")
        endif()
        if(NOT probe_output MATCHES "window_title=Cuexis Player")
            message(FATAL_ERROR "The probe did not report the real error-window title: ${probe_output}")
        endif()
        message(STATUS "no-hook error window real close: ${probe_output}")
    else()
        message(FATAL_ERROR "Unexpected Player result ${case_result}\n${case_output}")
    endif()
elseif(CUEXIS_CASE STREQUAL "release_empty_window")
    # Release/no-hook Empty window: a real WM_CLOSE must end the process with its own exit code 0 and
    # the title must carry the English "No source" marker (asserted inside the helper).
    if(NOT DEFINED CUEXIS_SOURCE_DIR)
        message(FATAL_ERROR "CUEXIS_SOURCE_DIR must name the source tree")
    endif()
    find_program(CUEXIS_PWSH_EXECUTABLE NAMES pwsh powershell)
    if(NOT CUEXIS_PWSH_EXECUTABLE)
        message(STATUS "skipped (helper unavailable)")
        return()
    endif()
    execute_process(
        COMMAND "${CUEXIS_PWSH_EXECUTABLE}" -NoProfile -File
                "${CUEXIS_SOURCE_DIR}/cmake/VerifyPlayerWindowAlive.ps1"
                -Player "${CUEXIS_PLAYER}"
                -Mode empty
        RESULT_VARIABLE probe_result
        OUTPUT_VARIABLE probe_output
        ERROR_VARIABLE probe_error
        TIMEOUT 60
    )
    if(probe_result EQUAL 2)
        message(STATUS "skipped (helper unavailable)")
        return()
    endif()
    if(NOT probe_result EQUAL 0)
        message(FATAL_ERROR "The no-hook Empty-window probe failed: ${probe_error}\n${probe_output}")
    endif()
    if(NOT probe_output MATCHES "real_exit_code=0")
        message(FATAL_ERROR "The Empty window did not close with the product exit code 0: ${probe_output}")
    endif()
    message(STATUS "no-hook Empty window real close: ${probe_output}")
elseif(CUEXIS_CASE STREQUAL "no_source_release_probe")
    # A configuration without automation hooks cannot close itself. A still-running process whose
    # output already contains the Empty marker and the readback evidence proves the no-source branch
    # entered the real window path; the timeout is the expected end of this probe.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEODRIVER=dummy
            "${CUEXIS_PLAYER}"
        RESULT_VARIABLE case_result
        OUTPUT_VARIABLE case_stdout
        ERROR_VARIABLE case_stderr
        TIMEOUT 6
    )
    set(case_output "${case_stdout}\n${case_stderr}")
    if(NOT case_result MATCHES "timeout")
        message(FATAL_ERROR "The no-source window closed before the probe timeout (${case_result})\n${case_output}")
    endif()
    require_case_output("player.startup.empty")
    require_case_line_output("player.startup.shell_drawn\\] ascii_bytes=[1-9][0-9]* draws=1")
    require_drawn_pixels()
    require_case_absent_output("player.candidate.disabled")
elseif(CUEXIS_CASE STREQUAL "execution_frame_stats_rejected")
    # R-07/RR-F418: the execution test line does not export FrameDiagnostics, so the combination is
    # refused while parsing; no window, device or SDL driver is required for this case.
    run_player_case(1
        "${CUEXIS_PLAYER}" --execution-test-only --frame-stats "${CMAKE_CURRENT_BINARY_DIR}/frame-stats-prefix"
    )
    require_case_output("player.arguments.unknown")
    require_case_output("The frame stats option is unavailable for execution test mode")
    require_case_absent_output("player.startup")
else()
    message(FATAL_ERROR "Unknown CUEXIS_CASE '${CUEXIS_CASE}'")
endif()

message(STATUS "rr_player_startup_${CUEXIS_CASE}: passed")
