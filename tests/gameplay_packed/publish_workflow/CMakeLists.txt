cmake_minimum_required(VERSION 3.25)
get_filename_component(PA04_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_LIST_DIR)
    project(CuexisCompiledWriterPublication LANGUAGES CXX)
    set(CUEXIS_ENABLE_CHART_V5_CANDIDATE ON CACHE BOOL "" FORCE)
    set(CUEXIS_LIBRARY_TYPE STATIC CACHE STRING "" FORCE)
    foreach(option BUILD_PLAYER BUILD_SDL_ADAPTER BUILD_AUDIO_SDL_ADAPTER BUILD_OPENGL_ADAPTER
                   BUILD_DEVELOPER_TOOLS BUILD_MEDIA_TOOLS BUILD_SHADER_TOOLS BUILD_TESTS)
        set(CUEXIS_${option} OFF CACHE BOOL "" FORCE)
    endforeach()
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    add_subdirectory("${PA04_SOURCE_DIR}" cuexis EXCLUDE_FROM_ALL)
    enable_testing()
endif()

find_package(Catch2 3 CONFIG REQUIRED)
add_executable(pa04_compiled_contracts
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_chart_scene_tests.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_chart_graph_tests.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_source_roundtrip_tests.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_payload_literal_tests.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_artifact_contract_tests.cpp")
target_include_directories(pa04_compiled_contracts PRIVATE
    "${PA04_SOURCE_DIR}/engine/gameplay_packed/src")
target_link_libraries(pa04_compiled_contracts PRIVATE
    cuexis::gameplay_packed_source cuexis::project cuexis::json_support Catch2::Catch2WithMain)
add_test(NAME pa01_pa04_compiled_contracts COMMAND pa04_compiled_contracts)
set(PA04_PUBLISH_SOURCE "${PA04_SOURCE_DIR}/tools/gameplay/gameplay_assembler/src/beat_us_publish.cpp")
add_executable(pa04_compiled_writer_publish
    "${CMAKE_CURRENT_LIST_DIR}/../compiled_writer_publish_tests.cpp"
    "${PA04_PUBLISH_SOURCE}"
    "${PA04_SOURCE_DIR}/tools/gameplay/gameplay_assembler/src/compiled_directory.cpp"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src/asset_publish.cpp"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src/asset_publish_generation.cpp"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src/asset_publish_marker.cpp"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src/asset_publish_package.cpp"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src/publish_fs_internal.cpp")
# Only this test compilation renames the compiler return point. The actual Writers, Readers,
# directory generation, staging, read-back and atomic publication implementations are linked.
set_source_files_properties("${PA04_PUBLISH_SOURCE}" PROPERTIES
    COMPILE_DEFINITIONS "compilePreparedArtifact=compiledArtifactForPublicationTest")
target_compile_features(pa04_compiled_writer_publish PRIVATE cxx_std_20)
target_include_directories(pa04_compiled_writer_publish PRIVATE
    "${PA04_SOURCE_DIR}/tools/gameplay/gameplay_assembler/src"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/src"
    "${PA04_SOURCE_DIR}/tools/common/asset_publish/include"
    "${PA04_SOURCE_DIR}/engine/gameplay_packed/src"
    "${PA04_SOURCE_DIR}/engine/chart/src"
    "${PA04_SOURCE_DIR}/engine/judgement/include"
    "${PA04_SOURCE_DIR}/engine/judgement/src"
    "${PA04_SOURCE_DIR}/engine/judgement/internal")
target_link_libraries(pa04_compiled_writer_publish PRIVATE
    cuexis::gameplay_packed_source cuexis::cxc_candidate
    cuexis::json_support Catch2::Catch2WithMain)
add_test(NAME pa04_compiled_writer_publish COMMAND pa04_compiled_writer_publish)
