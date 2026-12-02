cmake_minimum_required(VERSION 3.25)

# Independent reference-host operation-failure test.
#
# The current Playback SDK reports failures through core::Result and never writes
# SessionState::Failed. The normal reference-host run exercises a provider failure during reload,
# then proves that the active session and frame survive. This script turns that existing evidence
# into an exact assertion, checks that process termination is deterministic, and self-tests the
# assertion by rejecting a report with the wrong failure reason. A second negative run uses an
# absent project and requires a stable load failure code.
foreach(required IN ITEMS
        CUEXIS_REFERENCE_HOST_EXE
        CUEXIS_REFERENCE_HOST_CONTENT
        CUEXIS_REFERENCE_HOST_WORK_DIR)
    if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
        message(FATAL_ERROR "${required} is required")
    endif()
endforeach()

if(NOT EXISTS "${CUEXIS_REFERENCE_HOST_EXE}")
    message(FATAL_ERROR "Reference host executable not found: ${CUEXIS_REFERENCE_HOST_EXE}")
endif()
if(NOT IS_DIRECTORY "${CUEXIS_REFERENCE_HOST_CONTENT}")
    message(FATAL_ERROR "Reference content directory not found: ${CUEXIS_REFERENCE_HOST_CONTENT}")
endif()

file(MAKE_DIRECTORY "${CUEXIS_REFERENCE_HOST_WORK_DIR}")

function(reference_host_operation_failure_shape report_path output)
    set(shape_ok FALSE)
    if(EXISTS "${report_path}")
        file(READ "${report_path}" report_text)
        set(rejection_line
            "host.rejection step=reload-failed code=playback.session.prepare_failed")
        string(FIND "${report_text}" "${rejection_line}" rejection_pos)
        string(FIND "${report_text}" "host.active " active_pos)
        string(FIND "${report_text}" "preserved=yes" preserved_pos)
        string(FIND "${report_text}" "host.summary outcome=ok" summary_pos)
        string(FIND "${report_text}" "host.failure " failure_pos)
        if(rejection_pos GREATER_EQUAL 0
           AND active_pos GREATER rejection_pos
           AND preserved_pos GREATER active_pos
           AND summary_pos GREATER active_pos
           AND failure_pos EQUAL -1)
            set(shape_ok TRUE)
        endif()
    endif()
    set(${output} "${shape_ok}" PARENT_SCOPE)
endfunction()

set(good_report "${CUEXIS_REFERENCE_HOST_WORK_DIR}/operation-failure-good.txt")
execute_process(
    COMMAND "${CUEXIS_REFERENCE_HOST_EXE}"
        --content "${CUEXIS_REFERENCE_HOST_CONTENT}"
        --report "${good_report}"
    RESULT_VARIABLE good_result
    OUTPUT_VARIABLE good_output
    ERROR_VARIABLE good_error)
if(NOT good_result EQUAL 0)
    message(FATAL_ERROR
        "Reference host operation-failure run did not terminate successfully: ${good_result}\n"
        "stdout:\n${good_output}\nstderr:\n${good_error}")
endif()

reference_host_operation_failure_shape("${good_report}" good_shape)
if(NOT good_shape)
    file(READ "${good_report}" good_report_text)
    message(FATAL_ERROR
        "Reference host did not preserve active content after the reload operation failure\n"
        "record:\n${good_report_text}")
endif()

# Mutation self-test: the same checker must reject a report that preserves the shape but loses the
# SDK reason. This prevents an exit-only assertion from masquerading as a failure-path test.
file(READ "${good_report}" good_report_text)
string(REPLACE
    "host.rejection step=reload-failed code=playback.session.prepare_failed"
    "host.rejection step=reload-failed code=playback.session.wrong_reason"
    mutated_report_text "${good_report_text}")
if(mutated_report_text STREQUAL good_report_text)
    message(FATAL_ERROR "The operation-failure report mutation did not change the failure reason")
endif()
set(mutated_report "${CUEXIS_REFERENCE_HOST_WORK_DIR}/operation-failure-wrong-reason.txt")
file(WRITE "${mutated_report}" "${mutated_report_text}")
reference_host_operation_failure_shape("${mutated_report}" mutated_shape)
if(mutated_shape)
    message(FATAL_ERROR "The operation-failure checker accepted a wrong SDK reason")
endif()

set(absent_content "${CUEXIS_REFERENCE_HOST_WORK_DIR}/absent-project")
file(REMOVE_RECURSE "${absent_content}")
set(failure_report "${CUEXIS_REFERENCE_HOST_WORK_DIR}/operation-failure-load.txt")
execute_process(
    COMMAND "${CUEXIS_REFERENCE_HOST_EXE}"
        --content "${absent_content}"
        --report "${failure_report}"
    RESULT_VARIABLE failure_result
    OUTPUT_VARIABLE failure_output
    ERROR_VARIABLE failure_error)
if(failure_result EQUAL 0)
    message(FATAL_ERROR
        "The absent-project run was accepted instead of ending with a load failure\n"
        "stdout:\n${failure_output}\nstderr:\n${failure_error}")
endif()
if(NOT EXISTS "${failure_report}")
    message(FATAL_ERROR "The absent-project run produced no report")
endif()
file(READ "${failure_report}" failure_report_text)
string(FIND "${failure_report_text}"
    "host.failure step=load message=host.content.chart_missing" failure_line_pos)
string(FIND "${failure_report_text}"
    "host.summary outcome=failed" failure_summary_pos)
string(FIND "${failure_report_text}"
    "host.rejection step=reload-failed" rejected_reload_pos)
if(failure_line_pos EQUAL -1
   OR failure_summary_pos EQUAL -1
   OR NOT rejected_reload_pos EQUAL -1)
    message(FATAL_ERROR
        "The absent-project run did not terminate with the expected load reason\n"
        "record:\n${failure_report_text}")
endif()

message(STATUS "Reference host operation-failure positive and negative checks passed")
