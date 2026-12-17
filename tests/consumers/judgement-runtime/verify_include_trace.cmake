if(NOT DEFINED CUEXIS_CONSUMER_BINARY_DIR)
    message(FATAL_ERROR "CUEXIS_CONSUMER_BINARY_DIR is required")
endif()
if(NOT DEFINED CUEXIS_CONSUMER_MAKE_PROGRAM)
    message(FATAL_ERROR "CUEXIS_CONSUMER_MAKE_PROGRAM is required")
endif()
if(NOT DEFINED CUEXIS_CONSUMER_OBJECT_SUFFIX)
    message(FATAL_ERROR "CUEXIS_CONSUMER_OBJECT_SUFFIX is required")
endif()
if(NOT DEFINED CUEXIS_CONSUMER_RUNTIME_INCLUDE_ROOT)
    message(FATAL_ERROR "CUEXIS_CONSUMER_RUNTIME_INCLUDE_ROOT is required")
endif()
if(NOT EXISTS "${CUEXIS_CONSUMER_BINARY_DIR}/.ninja_deps")
    message(FATAL_ERROR "Ninja dependency data is missing; build the consumer before this test")
endif()

set(CUEXIS_FORBIDDEN_TRACE_PATTERNS
    "gameplay_assembler[^\n]*"
    "gameplay_graph[^\n]*"
    "gameplay_prepare\\.hpp"
    "kernel_types\\.hpp"
    "execution_profile\\.hpp"
    "timebase\\.hpp"
    "cuexis/timing/"
    "engine/judgement_compile/"
    "engine/judgement/internal/"
    "compiled_gameplay_context"
    "compiled_gameplay_rows"
)

function(check_probe_trace source)
    set(object "CMakeFiles/rr_judgement_runtime.dir/${source}${CUEXIS_CONSUMER_OBJECT_SUFFIX}")
    execute_process(
        COMMAND "${CUEXIS_CONSUMER_MAKE_PROGRAM}" -C "${CUEXIS_CONSUMER_BINARY_DIR}" -t deps
                "${object}"
        RESULT_VARIABLE trace_result
        OUTPUT_VARIABLE trace
        ERROR_VARIABLE trace_error
    )
    if(NOT trace_result EQUAL 0)
        message(FATAL_ERROR "Could not read the Ninja dependency trace for ${source}: ${trace_error}")
    endif()

    string(REPLACE "\\" "/" trace "${trace}")
    string(FIND "${trace}" "${object}: #deps " marker)
    if(marker EQUAL -1 OR trace MATCHES "#deps 0,")
        #  CMake's Ninja generator can leave the msvc dependency cache empty when the compiler's
        #  localized /showIncludes prefix is not recognized. Re-run the exact generated compile
        #  command and read its /showIncludes output instead of accepting a zero trace.
        execute_process(
            COMMAND "${CUEXIS_CONSUMER_MAKE_PROGRAM}" -C "${CUEXIS_CONSUMER_BINARY_DIR}"
                    -t commands "${object}"
            RESULT_VARIABLE command_result
            OUTPUT_VARIABLE compile_command
            ERROR_VARIABLE command_error
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(NOT command_result EQUAL 0 OR compile_command STREQUAL "")
            message(FATAL_ERROR
                "Could not obtain the compile command for ${source}: ${command_error}")
        endif()
        execute_process(
            COMMAND cmd.exe /d /s /c "${compile_command}"
            WORKING_DIRECTORY "${CUEXIS_CONSUMER_BINARY_DIR}"
            RESULT_VARIABLE compile_result
            OUTPUT_VARIABLE compile_output
            ERROR_VARIABLE compile_error
        )
        if(NOT compile_result EQUAL 0)
            message(FATAL_ERROR
                "Could not obtain /showIncludes data for ${source}: ${compile_error}")
        endif()
        set(trace "${compile_output}${compile_error}")
        if(trace STREQUAL "")
            message(FATAL_ERROR
                "The fallback dependency trace for ${source} is empty")
        endif()
    endif()
    string(REPLACE "\\" "/" trace "${trace}")
    file(WRITE "${CUEXIS_CONSUMER_BINARY_DIR}/include-trace-${source}.txt" "${trace}")

    foreach(required_header IN LISTS ARGN)
        set(required_absolute
            "${CUEXIS_CONSUMER_RUNTIME_INCLUDE_ROOT}/cuexis/judgement/${required_header}")
        string(REPLACE "\\" "/" required_absolute "${required_absolute}")
        file(RELATIVE_PATH required_relative "${CUEXIS_CONSUMER_BINARY_DIR}"
            "${CUEXIS_CONSUMER_RUNTIME_INCLUDE_ROOT}/cuexis/judgement/${required_header}")
        string(REPLACE "\\" "/" required_relative "${required_relative}")
        string(FIND "${trace}" "${required_absolute}" header_position)
        if(header_position EQUAL -1)
            string(FIND "${trace}" "${required_relative}" header_position)
        endif()
        if(header_position EQUAL -1)
            string(LENGTH "${trace}" trace_length)
            message(FATAL_ERROR
                "The dependency trace for ${source} does not contain ${required_header} "
                "(trace length ${trace_length})")
        endif()
    endforeach()

    foreach(forbidden IN LISTS CUEXIS_FORBIDDEN_TRACE_PATTERNS)
        if(trace MATCHES "${forbidden}")
            message(FATAL_ERROR
                "The dependency trace for ${source} reaches forbidden include pattern ${forbidden}")
        endif()
    endforeach()
endfunction()

check_probe_trace(main.cpp
    advance.hpp
    advance_kernel.hpp
    judgement_session_runtime.hpp
    normalized_score.hpp
    phase_types.hpp
    prepared_gameplay.hpp
    prepared_gameplay_records.hpp
    prepared_identity.hpp
)
check_probe_trace(prepared_identity_self_contained.cpp prepared_identity.hpp)
check_probe_trace(phase_types_self_contained.cpp phase_types.hpp)
check_probe_trace(normalized_score_self_contained.cpp normalized_score.hpp)
check_probe_trace(advance_self_contained.cpp advance.hpp)
check_probe_trace(prepared_gameplay_records_self_contained.cpp prepared_gameplay_records.hpp)
check_probe_trace(prepared_gameplay_self_contained.cpp prepared_gameplay.hpp)
check_probe_trace(advance_kernel_self_contained.cpp advance_kernel.hpp)
check_probe_trace(judgement_session_self_contained.cpp judgement_session_runtime.hpp)
check_probe_trace(runtime_input_self_contained.cpp runtime_input.hpp)
check_probe_trace(runtime_recovery_self_contained.cpp runtime_recovery.hpp)

message(STATUS "rr_judgement_runtime include trace: runtime-only and non-empty")
