if(NOT DEFINED CUEXIS_PLAYER OR NOT EXISTS "${CUEXIS_PLAYER}")
    message(FATAL_ERROR "CUEXIS_PLAYER must name an existing executable")
endif()

if(CUEXIS_FAILURE_CASE STREQUAL "unknown_argument")
    execute_process(
        COMMAND "${CUEXIS_PLAYER}" --cuexis-invalid-option
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.arguments.unknown")
elseif(CUEXIS_FAILURE_CASE STREQUAL "missing_chart_argument")
    execute_process(
        COMMAND "${CUEXIS_PLAYER}" --chart
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.arguments.chart_path_missing")
elseif(CUEXIS_FAILURE_CASE STREQUAL "chart_open")
    # D-16: a failed explicit source keeps a closable error window, so the test must close it.
    # The variables are read only by Debug/candidate builds; a Release build exits before a window.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEODRIVER=dummy
            CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
            "${CUEXIS_PLAYER}" --chart "${CUEXIS_PLAYER}.missing-chart"
        RESULT_VARIABLE result
        TIMEOUT 12
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.chart.open_failed")
elseif(CUEXIS_FAILURE_CASE STREQUAL "missing_project_argument")
    execute_process(
        COMMAND "${CUEXIS_PLAYER}" --project
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.arguments.project_path_missing")
elseif(CUEXIS_FAILURE_CASE STREQUAL "project_chart_conflict")
    execute_process(
        COMMAND "${CUEXIS_PLAYER}" --project ignored-project --chart ignored-chart
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.arguments.project_chart_conflict")
elseif(CUEXIS_FAILURE_CASE STREQUAL "project_open")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEODRIVER=dummy
            CUEXIS_PLAYER_TEST_AUTOCLOSE_FRAMES=6
            "${CUEXIS_PLAYER}" --project "${CUEXIS_PLAYER}.missing-project"
        RESULT_VARIABLE result
        TIMEOUT 12
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "player.project.load_failed")
elseif(CUEXIS_FAILURE_CASE STREQUAL "sdl_init")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            SDL_VIDEODRIVER=cuexis-invalid-driver
            "${CUEXIS_PLAYER}" --smoke-test
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error
    )
    set(expected_code "platform.sdl.init_failed")
else()
    message(FATAL_ERROR "Unknown CUEXIS_FAILURE_CASE '${CUEXIS_FAILURE_CASE}'")
endif()

if(result MATCHES "timeout")
    # A build without the Debug/candidate automation hooks keeps the real D-16 error window open.
    # A real WM_CLOSE must make the Player end through its own close path; the probe then asserts the
    # product exit code (non-zero), the title's short reason and the stderr diagnostic. It never
    # treats a killed process's code as evidence. Where no helper is available the case is Skipped
    # through the test's SKIP_REGULAR_EXPRESSION, never Passed.
    # Test-only override that proves the SKIP_REGULAR_EXPRESSION wiring without removing the
    # helper from the tree.
    if(DEFINED ENV{CUEXIS_VERIFY_FORCE_NO_HELPER})
        message(STATUS "skipped (helper unavailable)")
        return()
    endif()
    if(NOT WIN32)
        message(STATUS "skipped (helper unavailable)")
        return()
    endif()
    find_program(CUEXIS_PWSH_EXECUTABLE NAMES pwsh powershell)
    if(NOT CUEXIS_PWSH_EXECUTABLE)
        message(STATUS "skipped (helper unavailable)")
        return()
    endif()
    if(CUEXIS_FAILURE_CASE STREQUAL "chart_open")
        set(window_probe_mode chart)
        set(window_probe_target "${CUEXIS_PLAYER}.missing-chart")
    else()
        set(window_probe_mode project)
        set(window_probe_target "${CUEXIS_PLAYER}.missing-project")
    endif()
    execute_process(
        COMMAND "${CUEXIS_PWSH_EXECUTABLE}" -NoProfile -File
                "${CMAKE_CURRENT_LIST_DIR}/VerifyPlayerWindowAlive.ps1"
                -Player "${CUEXIS_PLAYER}"
                -Mode "${window_probe_mode}"
                -Target "${window_probe_target}"
                -ExpectedCode "${expected_code}"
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
        message(FATAL_ERROR
            "The no-hook error-window probe failed: ${probe_error}\n${probe_output}")
    endif()
    message(STATUS "Cuexis Player real window close: ${probe_output}")
    return()
endif()

if(NOT result EQUAL 1)
    message(FATAL_ERROR
        "Expected Cuexis Player to exit with code 1, got ${result}\n"
        "stdout:\n${standard_output}\n"
        "stderr:\n${standard_error}"
    )
endif()

set(combined_output "${standard_output}\n${standard_error}")
if(NOT combined_output MATCHES "${expected_code}")
    message(FATAL_ERROR
        "Cuexis Player output did not contain '${expected_code}'\n${combined_output}"
    )
endif()
