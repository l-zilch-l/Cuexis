# P5-06 migration CLI gate (T-16).
#
# Drives the real cuexis_chart_migrator process: help/usage/exit codes, loss rejection with unchanged
# targets, and the two-file temporary/backup/publish protocol including injected publish and restore
# failures. File bytes are checked with SHA-256; stdout/stderr and exit codes are process results.

if(NOT DEFINED CUEXIS_CHART_MIGRATOR)
    message(FATAL_ERROR "CUEXIS_CHART_MIGRATOR is required")
endif()
if(NOT DEFINED CUEXIS_SOURCE_DIR)
    message(FATAL_ERROR "CUEXIS_SOURCE_DIR is required")
endif()
if(NOT DEFINED CUEXIS_CHART_MIGRATOR_WORK)
    message(FATAL_ERROR "CUEXIS_CHART_MIGRATOR_WORK is required")
endif()

set(failures)

function(run_migrator prefix)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE status
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
    )
    set(${prefix}_status "${status}" PARENT_SCOPE)
    set(${prefix}_out "${out}" PARENT_SCOPE)
    set(${prefix}_err "${err}" PARENT_SCOPE)
endfunction()

function(require_status label actual expected)
    if(NOT "${actual}" STREQUAL "${expected}")
        list(APPEND failures "${label}: exit ${actual}, expected ${expected}")
        set(failures "${failures}" PARENT_SCOPE)
    endif()
endfunction()

function(require_contains label text needle)
    if(NOT "${text}" MATCHES "${needle}")
        list(APPEND failures "${label}: output does not contain '${needle}': ${text}")
        set(failures "${failures}" PARENT_SCOPE)
    endif()
endfunction()

function(require_not_contains label text needle)
    if("${text}" MATCHES "${needle}")
        list(APPEND failures "${label}: output unexpectedly contains '${needle}': ${text}")
        set(failures "${failures}" PARENT_SCOPE)
    endif()
endfunction()

file(REMOVE_RECURSE "${CUEXIS_CHART_MIGRATOR_WORK}")
file(MAKE_DIRECTORY "${CUEXIS_CHART_MIGRATOR_WORK}")

set(v1_fixture "${CUEXIS_SOURCE_DIR}/tests/fixtures/stage2_migration_v1.cuexis.chart.json")
if(NOT EXISTS "${v1_fixture}")
    message(FATAL_ERROR "migration fixtures are missing: ${v1_fixture}")
endif()

# ---------------------------------------------------------------------------------------------
# Help: alone on stdout with exit 0 and no file side effects; mixed with options exits 2
# ---------------------------------------------------------------------------------------------

set(help_dir "${CUEXIS_CHART_MIGRATOR_WORK}/help")
file(MAKE_DIRECTORY "${help_dir}")
run_migrator(help "${CUEXIS_CHART_MIGRATOR}" --help)
require_status("help status" "${help_status}" "0")
if(NOT help_err STREQUAL "")
    list(APPEND failures "help: stderr must be empty, got: ${help_err}")
endif()
require_contains("help text" "${help_out}" "Usage: cuexis_chart_migrator")
require_contains("help options" "${help_out}" "--target 3\\|4")
file(GLOB help_files "${help_dir}/*")
if(help_files)
    list(APPEND failures "help: created files: ${help_files}")
endif()

run_migrator(mixed_help "${CUEXIS_CHART_MIGRATOR}" --help --input ignored)
require_status("mixed help status" "${mixed_help_status}" "2")
if(NOT mixed_help_out STREQUAL "")
    list(APPEND failures "mixed help: stdout must be empty, got: ${mixed_help_out}")
endif()
require_contains("mixed help reason" "${mixed_help_err}" "Usage: cuexis_chart_migrator")

run_migrator(no_arguments "${CUEXIS_CHART_MIGRATOR}")
require_status("no arguments status" "${no_arguments_status}" "2")
require_contains("no arguments usage" "${no_arguments_err}" "Usage: cuexis_chart_migrator")

# ---------------------------------------------------------------------------------------------
# Argument, read, and path failures keep the existing exit 2 classification
# ---------------------------------------------------------------------------------------------

set(failure_dir "${CUEXIS_CHART_MIGRATOR_WORK}/failures")
file(MAKE_DIRECTORY "${failure_dir}")
run_migrator(missing_input "${CUEXIS_CHART_MIGRATOR}"
    --input "${failure_dir}/missing.cuexis.chart.json"
    --output "${failure_dir}/out.cuexis.chart.json"
    --report "${failure_dir}/report.json")
require_status("missing input status" "${missing_input_status}" "2")
require_contains("missing input code" "${missing_input_err}" "chart.migration.input_unreadable")
file(GLOB missing_input_files "${failure_dir}/*")
if(missing_input_files)
    list(APPEND failures "missing input: created files: ${missing_input_files}")
endif()

run_migrator(path_conflict "${CUEXIS_CHART_MIGRATOR}"
    --input "${v1_fixture}" --output "${v1_fixture}" --report "${failure_dir}/report.json")
require_status("path conflict status" "${path_conflict_status}" "2")
require_contains("path conflict code" "${path_conflict_err}" "chart.migration.path_conflict")

run_migrator(bad_target "${CUEXIS_CHART_MIGRATOR}"
    --input "${v1_fixture}" --output "${failure_dir}/out.cuexis.chart.json"
    --report "${failure_dir}/report.json" --target 5)
require_status("bad target status" "${bad_target_status}" "2")
require_contains("bad target usage" "${bad_target_err}" "Usage: cuexis_chart_migrator")

# ---------------------------------------------------------------------------------------------
# Successful migration replaces existing targets only after both temporaries are ready
# ---------------------------------------------------------------------------------------------

set(success_dir "${CUEXIS_CHART_MIGRATOR_WORK}/success")
file(MAKE_DIRECTORY "${success_dir}")
set(output_path "${success_dir}/out.cuexis.chart.json")
set(report_path "${success_dir}/out.report.json")
file(WRITE "${output_path}" "sentinel-output")
file(WRITE "${report_path}" "sentinel-report")
file(SHA256 "${v1_fixture}" input_before)

run_migrator(success "${CUEXIS_CHART_MIGRATOR}"
    --input "${v1_fixture}" --output "${output_path}" --report "${report_path}")
require_status("success status" "${success_status}" "0")
require_contains("success stdout" "${success_out}" "Migrated Cuexis Chart v1 to v3")
file(SHA256 "${v1_fixture}" input_after)
if(NOT input_before STREQUAL input_after)
    list(APPEND failures "success: the input file changed")
endif()
file(READ "${output_path}" output_text)
file(READ "${report_path}" report_text)
require_contains("success chart version" "${output_text}" "\"version\": 3")
require_contains("success report target" "${report_text}" "\"targetVersion\": 3")
# The v3 report has no discardedFields member; only the v4 report carries it (empty on success).
require_not_contains("v3 report discard member" "${report_text}" "\"discardedFields\"")
file(GLOB success_leftovers "${success_dir}/*.cuexis-*")
if(success_leftovers)
    list(APPEND failures "success: temporary files survived: ${success_leftovers}")
endif()

file(WRITE "${output_path}" "sentinel-output")
file(WRITE "${report_path}" "sentinel-report")
run_migrator(success_v4 "${CUEXIS_CHART_MIGRATOR}"
    --input "${v1_fixture}" --output "${output_path}" --report "${report_path}" --target 4)
require_status("v4 success status" "${success_v4_status}" "0")
file(READ "${report_path}" report_v4_text)
require_contains("v4 report target" "${report_v4_text}" "\"targetVersion\": 4")
require_contains("v4 report discard" "${report_v4_text}" "\"discardedFields\": \\[\\]")
require_not_contains("v4 report loss" "${report_v4_text}" "data_loss")

# ---------------------------------------------------------------------------------------------
# A lossy source is rejected with exit 1, the concrete code/path on stderr, and unchanged targets
# ---------------------------------------------------------------------------------------------

file(READ "${v1_fixture}" lossy_source)
string(REPLACE "\"extensions\": {}"
    "\"extensions\": {\"org.example\": {\"keep\": true}}"
    lossy_source "${lossy_source}")
set(lossy_path "${CUEXIS_CHART_MIGRATOR_WORK}/lossy.cuexis.chart.json")
file(WRITE "${lossy_path}" "${lossy_source}")
file(WRITE "${output_path}" "sentinel-output")
file(WRITE "${report_path}" "sentinel-report")
run_migrator(lossy "${CUEXIS_CHART_MIGRATOR}"
    --input "${lossy_path}" --output "${output_path}" --report "${report_path}")
require_status("lossy status" "${lossy_status}" "1")
require_contains("lossy code" "${lossy_err}" "chart.migration.data_loss")
require_contains("lossy path" "${lossy_err}"
    "\\$/templates/@019c0000-0000-7abc-8def-000000000220/extensions")
file(READ "${output_path}" lossy_output_after)
file(READ "${report_path}" lossy_report_after)
if(NOT lossy_output_after STREQUAL "sentinel-output")
    list(APPEND failures "lossy: the existing output changed")
endif()
if(NOT lossy_report_after STREQUAL "sentinel-report")
    list(APPEND failures "lossy: the existing report changed")
endif()
file(GLOB lossy_leftovers "${success_dir}/*.cuexis-*")
if(lossy_leftovers)
    list(APPEND failures "lossy: temporary files were created: ${lossy_leftovers}")
endif()

# ---------------------------------------------------------------------------------------------
# Injected publish failure withdraws the new output and restores both previous targets
# ---------------------------------------------------------------------------------------------

if("${CUEXIS_CHART_MIGRATOR_TEST_ACCESS}" STREQUAL "ON")
    set(commit_dir "${CUEXIS_CHART_MIGRATOR_WORK}/commit")
    file(MAKE_DIRECTORY "${commit_dir}")
    set(commit_output "${commit_dir}/out.cuexis.chart.json")
    set(commit_report "${commit_dir}/out.report.json")
    file(WRITE "${commit_output}" "sentinel-output")
    file(WRITE "${commit_report}" "sentinel-report")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "CUEXIS_CHART_MIGRATOR_TEST_FAIL=publish_report"
            "${CUEXIS_CHART_MIGRATOR}" --input "${v1_fixture}"
            --output "${commit_output}" --report "${commit_report}"
        RESULT_VARIABLE publish_status
        OUTPUT_VARIABLE publish_out
        ERROR_VARIABLE publish_err
    )
    if(NOT publish_status EQUAL 2)
        list(APPEND failures "publish failure: exit ${publish_status}, expected 2: ${publish_err}")
    endif()
    if(NOT publish_err MATCHES "chart.migration.output_commit_failed stage=publish_report")
        list(APPEND failures
            "publish failure: expected stage=publish_report, got: ${publish_err}")
    endif()
    file(READ "${commit_output}" publish_output_after)
    file(READ "${commit_report}" publish_report_after)
    if(NOT publish_output_after STREQUAL "sentinel-output")
        list(APPEND failures "publish failure: the output was not restored")
    endif()
    if(NOT publish_report_after STREQUAL "sentinel-report")
        list(APPEND failures "publish failure: the report was not restored")
    endif()
    file(GLOB publish_leftovers "${commit_dir}/*.cuexis-*")
    if(publish_leftovers)
        list(APPEND failures "publish failure: temporary files survived: ${publish_leftovers}")
    endif()

    # A failing restore keeps the backup so the previous bytes remain recoverable.
    file(WRITE "${commit_output}" "sentinel-output")
    file(WRITE "${commit_report}" "sentinel-report")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env
            "CUEXIS_CHART_MIGRATOR_TEST_FAIL=publish_report,restore_output"
            "${CUEXIS_CHART_MIGRATOR}" --input "${v1_fixture}"
            --output "${commit_output}" --report "${commit_report}"
        RESULT_VARIABLE restore_status
        OUTPUT_VARIABLE restore_out
        ERROR_VARIABLE restore_err
    )
    if(NOT restore_status EQUAL 2)
        list(APPEND failures
            "restore failure: exit ${restore_status}, expected 2: ${restore_err}")
    endif()
    if(NOT restore_err MATCHES "chart.migration.output_commit_failed stage=restore_output")
        list(APPEND failures
            "restore failure: expected stage=restore_output, got: ${restore_err}")
    endif()
    set(restore_backup "${commit_output}.cuexis-output-backup")
    if(NOT EXISTS "${restore_backup}")
        list(APPEND failures "restore failure: the backup was removed: ${restore_backup}")
    else()
        file(READ "${restore_backup}" backup_text)
        if(NOT backup_text STREQUAL "sentinel-output")
            list(APPEND failures "restore failure: the backup bytes changed")
        endif()
    endif()
    file(SHA256 "${v1_fixture}" input_after_restore)
    if(NOT input_before STREQUAL input_after_restore)
        list(APPEND failures "restore failure: the input file changed")
    endif()
else()
    message(STATUS "chart migrator CLI gate: commit-failure injection is not compiled in")
endif()

if(failures)
    message(FATAL_ERROR "rr_chart_migrator_cli failures:\n${failures}")
endif()
message(STATUS "rr_chart_migrator_cli passed")
