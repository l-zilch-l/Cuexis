cmake_minimum_required(VERSION 3.25)
project(CuexisCompiledReaderConsumer LANGUAGES CXX)
get_filename_component(CUEXIS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(CUEXIS_ENABLE_CHART_V5_CANDIDATE ON CACHE BOOL "" FORCE)
set(CUEXIS_LIBRARY_TYPE STATIC CACHE STRING "" FORCE)
foreach(option BUILD_PLAYER BUILD_SDL_ADAPTER BUILD_AUDIO_SDL_ADAPTER BUILD_OPENGL_ADAPTER
               BUILD_DEVELOPER_TOOLS BUILD_MEDIA_TOOLS BUILD_SHADER_TOOLS BUILD_TESTS)
    set(CUEXIS_${option} OFF CACHE BOOL "" FORCE)
endforeach()
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${CUEXIS_SOURCE_DIR}" cuexis EXCLUDE_FROM_ALL)
add_executable(rr_gameplay_compiled_reader main.cpp)
target_link_libraries(rr_gameplay_compiled_reader PRIVATE cuexis::gameplay_packed_read)
if(MSVC)
    target_link_options(rr_gameplay_compiled_reader PRIVATE "/MAP:${CMAKE_CURRENT_BINARY_DIR}/reader.map")
else()
    target_link_options(rr_gameplay_compiled_reader PRIVATE "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/reader.map")
endif()
enable_testing()
add_test(NAME rr_gameplay_compiled_reader COMMAND rr_gameplay_compiled_reader
    "${CUEXIS_SOURCE_DIR}/tests/playback/fixtures/settlement_buffer/source.capsule"
    "${CMAKE_CURRENT_SOURCE_DIR}/source.graph")

option(CUEXIS_READER_VERIFY_LEGACY_COMPATIBILITY
    "Run existing legacy author/Capsule cases beside the isolated Reader" OFF)
if(CUEXIS_READER_VERIFY_LEGACY_COMPATIBILITY)
    find_package(Catch2 3 CONFIG REQUIRED)
    add_executable(reader_legacy_compatibility EXCLUDE_FROM_ALL
        ../../judgement/gameplay_prepare_tests.cpp
        ../../judgement/gameplay_assembler_entry_tests.cpp
        ../../judgement/gameplay_identity_tests.cpp)
    target_link_libraries(reader_legacy_compatibility PRIVATE
        cuexis::judgement_compile Catch2::Catch2WithMain)
    add_test(NAME pa06_legacy_author_compatibility COMMAND reader_legacy_compatibility)

    add_executable(reader_legacy_capsule_compatibility EXCLUDE_FROM_ALL
        ../../gameplay_packed/gameplay_capsule_roundtrip_tests.cpp
        ../../gameplay_packed/gameplay_capsule_revision_tests.cpp
        ../../chart/packed_fixture_support.cpp)
    target_include_directories(reader_legacy_capsule_compatibility PRIVATE
        ../../judgement ../../chart
        "${CUEXIS_SOURCE_DIR}/engine/chart/src"
        "${CUEXIS_SOURCE_DIR}/engine/gameplay_packed/src")
    target_link_libraries(reader_legacy_capsule_compatibility PRIVATE
        cuexis::gameplay_packed cuexis::chart_tools cuexis::json_support Catch2::Catch2WithMain)
    add_test(NAME pa06_legacy_capsule_compatibility COMMAND reader_legacy_capsule_compatibility)
endif()
# Keep negative targets outside ALL. Compile each link probe independently first, so a missing
# header or an invalid forward declaration cannot satisfy an expected link failure.
function(reader_probe name kind expected)
    set(target reader_probe_${name})
    if(kind STREQUAL "header")
        set(src "${CMAKE_CURRENT_BINARY_DIR}/${target}.cpp")
        file(WRITE "${src}" "#include <${expected}>\nint main() { return 0; }\n")
        add_executable(${target} EXCLUDE_FROM_ALL "${src}")
    else()
        add_library(${target}_object OBJECT EXCLUDE_FROM_ALL negative_link.cpp)
        string(TOUPPER "${name}" macro)
        target_compile_definitions(${target}_object PRIVATE PROBE_${macro})
        target_link_libraries(${target}_object PRIVATE cuexis::gameplay_packed_read)
        add_executable(${target} EXCLUDE_FROM_ALL $<TARGET_OBJECTS:${target}_object>)
    endif()
    target_link_libraries(${target} PRIVATE cuexis::gameplay_packed_read)
    add_test(NAME pa06_${kind}_${name} COMMAND "${CMAKE_COMMAND}"
        "-Dbuild=${CMAKE_BINARY_DIR}" "-Dtarget=${target}" "-Dkind=${kind}" "-Dexpected=${expected}"
        "-Dconfig=$<CONFIG>" -P "${CMAKE_CURRENT_SOURCE_DIR}/verify_negative.cmake")
    set_tests_properties(pa06_${kind}_${name} PROPERTIES RESOURCE_LOCK reader_probe_build)
endfunction()
reader_probe(source_api header cuexis/gameplay_packed/compiled_source.hpp)
reader_probe(writer_api header cuexis/gameplay_packed/compiled_writer.hpp)
reader_probe(legacy_api header cuexis/gameplay_packed/gameplay_capsule.hpp)
reader_probe(author_api header cuexis/judgement/gameplay_assembler.hpp)
reader_probe(author_compiled header cuexis/judgement/gameplay_assembler_compiled.hpp)
reader_probe(author_prepare header cuexis/judgement/gameplay_prepare.hpp)
reader_probe(author_timebase header cuexis/judgement/timebase.hpp)
reader_probe(author_graph header cuexis/judgement/gameplay_graph.hpp)
reader_probe(chart_author header cuexis/chart/chart_v5_document.hpp)
reader_probe(cxt header cuexis/chart/cxt_v2_loader.hpp)
reader_probe(source link compilePreparedArtifact)
reader_probe(writer link encodeCompiledCapsule)
reader_probe(graph_writer link encodeCompiledGraph)
reader_probe(legacy link "gameplay_packed::encode\\(")
reader_probe(legacy_decode link "gameplay_packed::decode\\(")
reader_probe(legacy_graph link "gameplay_packed::decodeGraph\\(")
reader_probe(projection link "PresentationProjectionAdapter::prepare")
reader_probe(assemble link assembleGameplay)
reader_probe(reassemble link prepareResolvedGameplay)

if(CUEXIS_READER_VERIFY_LEGACY_COMPATIBILITY)
    # Reuse the exact Reader-only object in a positive control. This proves the narrow manual
    # declaration names a real symbol supplied by the explicitly added owner archive.
    foreach(probe source writer graph_writer legacy legacy_decode legacy_graph assemble reassemble)
        if(probe MATCHES "^(source|writer|graph_writer)$")
            set(owner cuexis::gameplay_packed_source)
        elseif(probe MATCHES "^(assemble|reassemble)$")
            set(owner cuexis::judgement_compile)
        else()
            set(owner cuexis::gameplay_packed)
        endif()
        add_executable(reader_control_${probe} EXCLUDE_FROM_ALL
            $<TARGET_OBJECTS:reader_probe_${probe}_object>)
        target_link_libraries(reader_control_${probe} PRIVATE ${owner})
        add_test(NAME pa06_control_${probe} COMMAND reader_control_${probe})
    endforeach()
endif()

# Record evaluated usage requirements rather than reconstructing include/link roots in Python.
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/reader-targets-$<CONFIG>.txt" CONTENT
"source=${CUEXIS_SOURCE_DIR}
compiler=${CMAKE_CXX_COMPILER}
nm=${CMAKE_NM}
consumer_includes=$<JOIN:$<TARGET_PROPERTY:rr_gameplay_compiled_reader,INCLUDE_DIRECTORIES>,|>
reader_includes=$<JOIN:$<TARGET_PROPERTY:cuexis_gameplay_packed_read,INCLUDE_DIRECTORIES>,|>
reader_sources=$<JOIN:$<TARGET_PROPERTY:cuexis_gameplay_packed_read,SOURCES>,|>
reader_links=$<JOIN:$<TARGET_PROPERTY:cuexis_gameplay_packed_read,LINK_LIBRARIES>,|>
reader_interface=$<JOIN:$<TARGET_PROPERTY:cuexis_gameplay_packed_read,INTERFACE_LINK_LIBRARIES>,|>
reader_archive=$<TARGET_FILE:cuexis_gameplay_packed_read>
judgement_archive=$<TARGET_FILE:cuexis_judgement>
")
if(CMAKE_GENERATOR MATCHES "Ninja")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME pa06_reader_closure COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/verify_closure.py" "${CMAKE_MAKE_PROGRAM}"
        "${CMAKE_BINARY_DIR}" "$<TARGET_FILE_NAME:rr_gameplay_compiled_reader>"
        "${CMAKE_CXX_OUTPUT_EXTENSION}" "$<CONFIG>")
    set_tests_properties(pa06_reader_closure PROPERTIES RESOURCE_LOCK reader_probe_build)
endif()
