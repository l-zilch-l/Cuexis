add_library(cuexis_gameplay_author STATIC src/gameplay_author.cpp)
add_library(cuexis::gameplay_author ALIAS cuexis_gameplay_author)
target_include_directories(cuexis_gameplay_author PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(cuexis_gameplay_author PRIVATE "${PROJECT_SOURCE_DIR}/engine/gameplay_packed/src")
target_compile_features(cuexis_gameplay_author PUBLIC cxx_std_20)
# The author library is pure authoring: source parsing, compilation and encoding. It never links
# Playback, CXC or asset publication; the CLI wiring that needs those lives in the separate
# `cuexis_gameplay_author_cli` archive below.
target_link_libraries(cuexis_gameplay_author PUBLIC
    cuexis::core cuexis::json_support cuexis::chart cuexis::chart_codec cuexis::chart_tools
    cuexis::judgement cuexis::gameplay_packed)

if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    add_library(cuexis_gameplay_author_cli STATIC src/assembler_cli.cpp src/beat_us_publish.cpp src/compiled_directory.cpp)
    if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
        target_sources(cuexis_gameplay_author_cli PRIVATE $<TARGET_OBJECTS:cuexis_playback_entry_object>)
    endif()
    add_library(cuexis::gameplay_author_cli ALIAS cuexis_gameplay_author_cli)
    target_include_directories(cuexis_gameplay_author_cli PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_include_directories(cuexis_gameplay_author_cli PRIVATE
        "${PROJECT_SOURCE_DIR}/engine/core/internal" "${PROJECT_SOURCE_DIR}/engine/playback/src"
        "${PROJECT_SOURCE_DIR}/engine/judgement/internal" "${PROJECT_SOURCE_DIR}/engine/judgement/src"
        "${PROJECT_SOURCE_DIR}/engine/gameplay_packed/src" "${PROJECT_SOURCE_DIR}/engine/chart/src"
        "${PROJECT_SOURCE_DIR}/tools/common/asset_publish/src")
    target_compile_features(cuexis_gameplay_author_cli PUBLIC cxx_std_20)
    target_link_libraries(cuexis_gameplay_author_cli
        PUBLIC
            cuexis::gameplay_author
        PRIVATE
            cuexis::core cuexis::chart_tools cuexis::playback cuexis::cxc cuexis::cxc_candidate
            cuexis::asset_publish cuexis::gameplay_packed_source)

    add_executable(cuexis_gameplay_assemble src/main.cpp)
    target_compile_features(cuexis_gameplay_assemble PRIVATE cxx_std_20)
    target_link_libraries(cuexis_gameplay_assemble PRIVATE cuexis::gameplay_author_cli)
endif()
