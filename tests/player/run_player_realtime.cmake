# Process-level S2 negative checks for the candidate realtime entry (--execution-test-only).
#
# These cases cover the production entry selection, single device stack, and the admission
# failures that must stay explicit diagnostics rather than silently falling back to the legacy
# path. Positive Stop/Quit/Retry/close-failure coverage runs through
# run_player_positive_realtime.ps1 over the compiled carrier fixtures in fixtures/realtime-carrier/
# (4 ctest cases registered in tests/player/CMakeLists.txt). Every case runs the real
# cuexis_player.exe.
cmake_minimum_required(VERSION 3.24)

foreach(required IN ITEMS CUEXIS_PLAYER CUEXIS_CASE CUEXIS_SOURCE_DIR CUEXIS_BINARY_DIR)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "run_player_realtime.cmake: missing -D${required}")
    endif()
endforeach()

set(player "${CUEXIS_PLAYER}")
set(case "${CUEXIS_CASE}")
set(fixture_dir "${CUEXIS_SOURCE_DIR}/tests/player/fixtures")
set(cxc "${fixture_dir}/realtime-legacy-gameplay.cxc")
set(configuration "${fixture_dir}/realtime-testonly-configuration.json")
set(budget "1048576,64,4096,100000,10000")
set(log "${CUEXIS_BINARY_DIR}/realtime-${case}.log")

function(fail message)
    message(FATAL_ERROR "rr_player_realtime_${case}: ${message}")
endfunction()

if(case STREQUAL "requires_config")
    execute_process(
        COMMAND "${player}" --execution-test-only
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 120
    )
    set(combined "${output}\n${error}")
    if(NOT result EQUAL 1)
        fail("expected exit 1 before device creation, got ${result}")
    endif()
    if(NOT combined MATCHES "Gameplay requires explicit entry, configuration, budget and H/T steps")
        fail("the explicit-configuration admission diagnostic is missing")
    endif()
    if(combined MATCHES "player.sdl\\] Video driver")
        fail("a rejected realtime admission opened a window/backend")
    endif()
elseif(case STREQUAL "missing_config")
    execute_process(
        COMMAND "${player}"
            --cxc "${cxc}" --candidate-entry "compiled/gameplay.packed"
            --execution-test-only
            --gameplay-configuration "${fixture_dir}/absent-configuration.json"
            --gameplay-config-budget "${budget}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 120
    )
    set(combined "${output}\n${error}")
    if(NOT result EQUAL 1)
        fail("expected exit 1 for an unreadable explicit configuration, got ${result}")
    endif()
    if(NOT combined MATCHES "Gameplay configuration unavailable or exceeds explicit byte bound")
        fail("the configuration-read diagnostic is missing")
    endif()
    if(combined MATCHES "player.sdl\\] Video driver")
        fail("an unreadable realtime configuration opened a window/backend")
    endif()
elseif(case STREQUAL "profile_rejected")
    execute_process(
        COMMAND "${player}"
            --cxc "${cxc}" --candidate-entry "compiled/gameplay.packed"
            --execution-test-only
            --gameplay-configuration "${configuration}"
            --gameplay-config-budget "${budget}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 180
    )
    set(combined "${output}\n${error}")
    file(WRITE "${log}" "${combined}")
    if(combined MATCHES "player\\.sdl\\] Video driver: dummy")
        # No GL context is available on this machine; the window/backend half of the case is not
        # observable. ctest maps the printed line to Skipped, never Passed.
        message("skipped (no usable display)")
        return()
    endif()
    if(NOT result EQUAL 1)
        fail("expected the mismatched gameplay package to be rejected with exit 1, got ${result}")
    endif()
    if(NOT combined MATCHES "player\\.execution")
        fail("the realtime branch was not selected (no player.execution line)")
    endif()
    if(NOT combined MATCHES "playback\\.gameplay\\.invalid")
        fail("the gameplay package mismatch diagnostic is missing")
    endif()
    string(REGEX MATCHALL "player\\.opengl\\] Version:" backend_lines "${combined}")
    list(LENGTH backend_lines backend_count)
    if(NOT backend_count EQUAL 1)
        fail("expected exactly one backend/device stack, saw ${backend_count}")
    endif()
    string(REGEX MATCHALL "player\\.sdl\\] Video driver:" window_lines "${combined}")
    list(LENGTH window_lines window_count)
    if(NOT window_count EQUAL 1)
        fail("expected exactly one window, saw ${window_count}")
    endif()
else()
    message(FATAL_ERROR "run_player_realtime.cmake: unknown case '${case}'")
endif()

message("rr_player_realtime_${case}: ok")
