cmake_minimum_required(VERSION 3.25)
foreach(required IN ITEMS CUEXIS_SOURCE_DIR CUEXIS_BINARY_DIR CUEXIS_PLAYBACK_TESTS
        CUEXIS_GENERATOR CUEXIS_BUILD_TYPE CUEXIS_CXX_COMPILER)
    if(NOT DEFINED ${required} OR "${${required}}" STREQUAL "")
        message(FATAL_ERROR "${required} is required")
    endif()
endforeach()
function(run_checked description)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "${description} failed (${status}):\n${output}\n${errors}")
    endif()
    message(STATUS "${description}: ${output}")
endfunction()
function(run_expected_link_failure description expected_symbol)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
    set(diagnostics "${output}${errors}")
    if(status EQUAL 0)
        message(FATAL_ERROR "${description} unexpectedly linked; the detail seam is exported")
    endif()
    # Match the named symbol on the actual linker diagnostic, including ld64's continuation.
    set(undefined "LNK2019|LNK2001|unresolved external|undefined reference|undefined symbol")
    if(NOT diagnostics MATCHES "(${undefined})[^\r\n]*(${expected_symbol})" AND
       NOT diagnostics MATCHES "(${expected_symbol})[^\r\n]*\", referenced from:")
        message(FATAL_ERROR "${description} failed without the expected unresolved symbol:\n${diagnostics}")
    endif()
    message(STATUS "${description}: expected unresolved symbol (${status}):\n${diagnostics}")
endfunction()
set(nonce "$ENV{CUEXIS_GAMEPLAY_INSTALLED_NONCE}")
if(nonce STREQUAL "")
    string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef nonce)
else()
    if(nonce STREQUAL "." OR nonce STREQUAL "..")
        message(FATAL_ERROR "CUEXIS_GAMEPLAY_INSTALLED_NONCE must not be '.' or '..': ${nonce}")
    endif()
    if(NOT nonce MATCHES "^[A-Za-z0-9._-]+$")
        message(FATAL_ERROR
            "CUEXIS_GAMEPLAY_INSTALLED_NONCE is not a safe directory name: ${nonce}")
    endif()
endif()
set(installed_root "${CUEXIS_BINARY_DIR}/s7a78-installed")
set(work "${installed_root}/${nonce}")
# The lexical checks above reject separators and dot segments. Normalize both paths as a second
# guard so a future nonce rule cannot silently escape the dedicated installed-test directory.
cmake_path(ABSOLUTE_PATH installed_root NORMALIZE OUTPUT_VARIABLE installed_root_path)
cmake_path(ABSOLUTE_PATH work NORMALIZE OUTPUT_VARIABLE work_path)
cmake_path(IS_PREFIX installed_root_path "${work_path}" NORMALIZE contained_nonce)
if(NOT contained_nonce OR work_path STREQUAL installed_root_path)
    message(FATAL_ERROR "CUEXIS_GAMEPLAY_INSTALLED_NONCE escapes the installed-test root: ${nonce}")
endif()
set(prefix "${work}/prefix")
file(MAKE_DIRECTORY "${work}")
run_checked("Owning typed fixture" "${CUEXIS_PLAYBACK_TESTS}" "[.candidate-gameplay-fixture]")
run_checked("Realtime compiled fixture" "${CMAKE_COMMAND}" -E env "CUEXIS_B3_EXPORT_FILE=${work}/realtime.packed"
    "${CUEXIS_PLAYBACK_TESTS}" "Candidate realtime execution uses explicit profile and coherent clock")
run_checked("Clean experimental SDK installation" "${CMAKE_COMMAND}" --install "${CUEXIS_BINARY_DIR}"
    --prefix "${prefix}" --config "${CUEXIS_BUILD_TYPE}")
if(NOT EXISTS "${prefix}/include/cuexis/playback/gameplay_candidate.hpp")
    message(FATAL_ERROR "Candidate public header is missing")
endif()
foreach(private IN ITEMS judgement gameplay_packed runtime world)
    if(EXISTS "${prefix}/include/cuexis/${private}")
        message(FATAL_ERROR "Candidate SDK installed internal ${private} execution headers")
    endif()
endforeach()
set(common -G "${CUEXIS_GENERATOR}" "-DCMAKE_BUILD_TYPE=${CUEXIS_BUILD_TYPE}"
    "-DCMAKE_CXX_COMPILER=${CUEXIS_CXX_COMPILER}"
    "-DCuexis_DIR=${prefix}/lib/cmake/Cuexis"
    "-DCMAKE_PREFIX_PATH=${CUEXIS_VCPKG_INSTALLED_DIR}/${CUEXIS_VCPKG_TARGET_TRIPLET}")
if(CUEXIS_ENABLE_SANITIZERS)
    list(APPEND common
        "-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer"
        "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer")
endif()
foreach(optional IN ITEMS CMAKE_MAKE_PROGRAM CMAKE_RC_COMPILER CMAKE_MT)
    if(DEFINED ${optional} AND NOT "${${optional}}" STREQUAL "")
        list(APPEND common "-D${optional}=${${optional}}")
    endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -S "${CUEXIS_SOURCE_DIR}/tests/external/find_package_gameplay"
    -B "${work}/default-off" ${common} RESULT_VARIABLE rejected OUTPUT_VARIABLE output ERROR_VARIABLE errors)
if(rejected EQUAL 0 OR NOT "${output}${errors}" MATCHES "experimental")
    message(FATAL_ERROR "The installed candidate SDK was not rejected without explicit opt-in: ${output}${errors}")
endif()
run_checked("Installed consumer configure" "${CMAKE_COMMAND}"
    -S "${CUEXIS_SOURCE_DIR}/tests/external/find_package_gameplay" -B "${work}/consumer"
    ${common} -DCuexis_ALLOW_EXPERIMENTAL=ON)
run_checked("Installed consumer build" "${CMAKE_COMMAND}" --build "${work}/consumer" --config "${CUEXIS_BUILD_TYPE}")
# Only shared libraries enforce this dynamic export boundary.
load_cache("${CUEXIS_BINARY_DIR}" READ_WITH_PREFIX installed_ CUEXIS_LIBRARY_TYPE)
if(installed_CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
    run_checked("Installed settlement buffer negative export configure" "${CMAKE_COMMAND}"
        -S "${CUEXIS_SOURCE_DIR}/tests/external/find_package_gameplay_negative_export"
        -B "${work}/negative-export" ${common} -DCuexis_ALLOW_EXPERIMENTAL=ON)
    run_expected_link_failure("Installed settlement buffer negative export link"
        "GameplaySettlementAccess::prepareBuffer|[?]prepareBuffer@GameplaySettlementAccess"
        "${CMAKE_COMMAND}" --build "${work}/negative-export" --config "${CUEXIS_BUILD_TYPE}")
elseif(NOT installed_CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    message(FATAL_ERROR "Unknown installed library type: ${installed_CUEXIS_LIBRARY_TYPE}")
endif()
set(program "${work}/consumer/cuexis_gameplay_consumer${CMAKE_EXECUTABLE_SUFFIX}")
if(WIN32)
    set(program "${work}/consumer/cuexis_gameplay_consumer.exe")
    set(ENV{PATH} "${prefix}/bin;${CUEXIS_VCPKG_INSTALLED_DIR}/${CUEXIS_VCPKG_TARGET_TRIPLET}/debug/bin;${CUEXIS_VCPKG_INSTALLED_DIR}/${CUEXIS_VCPKG_TARGET_TRIPLET}/bin;$ENV{PATH}")
elseif(UNIX AND NOT APPLE)
    set(ENV{LD_LIBRARY_PATH} "${prefix}/lib")
endif()
run_checked("Actual installed GameplayOnly lifecycle" "${program}" "${CUEXIS_BINARY_DIR}/s7a78-public-fixture/main.packed" "${work}/realtime.packed")
set(settlement_program "${work}/consumer/cuexis_gameplay_settlement_buffer_consumer${CMAKE_EXECUTABLE_SUFFIX}")
if(WIN32)
    set(settlement_program "${work}/consumer/cuexis_gameplay_settlement_buffer_consumer.exe")
endif()
run_checked("Actual installed settlement buffer facade" "${settlement_program}"
    "${CUEXIS_SOURCE_DIR}/tests/playback/fixtures/settlement_buffer/source.capsule")
message(STATUS "S7A78 installed Gameplay-only consumer passed; work=${work}")

if(DEFINED CUEXIS_GAMEPLAY_TOOL AND NOT "${CUEXIS_GAMEPLAY_TOOL}" STREQUAL "")
    run_checked("Installed reference host configure" "${CMAKE_COMMAND}"
        -S "${CUEXIS_SOURCE_DIR}/examples/reference_host" -B "${work}/host"
        ${common} -DCuexis_ALLOW_EXPERIMENTAL=ON)
    run_checked("Installed reference host build" "${CMAKE_COMMAND}" --build "${work}/host")
    set(host "${work}/host/cuexis_reference_host")
    if(WIN32)
        string(APPEND host ".exe")
    endif()
    find_program(gameplay_python NAMES python3 python REQUIRED)
    run_checked("Installed reference host Gameplay matrix" "${gameplay_python}" -B
        "${CUEXIS_SOURCE_DIR}/tools/verification/check_gameplay_host_tests.py"
        --host "${host}" --tool "${CUEXIS_GAMEPLAY_TOOL}"
        --fixture "${CUEXIS_BINARY_DIR}/s7a78-public-fixture" --log-dir "${work}/host-logs")
endif()
