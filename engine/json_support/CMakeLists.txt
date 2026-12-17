find_package(nlohmann_json CONFIG REQUIRED)
find_package(nlohmann_json_schema_validator CONFIG REQUIRED)

add_library(cuexis_json_support STATIC)
add_library(cuexis::json_support ALIAS cuexis_json_support)

include("${PROJECT_SOURCE_DIR}/cmake/CuexisSchemaEmbed.cmake")

#  Embed each schema as adjacent raw-string literals (shared module
#  cmake/CuexisSchemaEmbed.cmake); older cl (VS2022) rejects one long literal with C2026.

set(CUEXIS_AUTHOR_SCHEMA_FILE "${PROJECT_SOURCE_DIR}/schemas/candidate/cuexis.gameplay-author.t4-k4.v1.schema.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CUEXIS_AUTHOR_SCHEMA_FILE}")
file(READ "${CUEXIS_AUTHOR_SCHEMA_FILE}" CUEXIS_AUTHOR_SCHEMA)
cuexis_embed_schema_literals(CUEXIS_AUTHOR_SCHEMA CUEXIS_AUTHOR_SCHEMA_LITERALS)
configure_file(src/gameplay_author_schema.hpp.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/gameplay_author_schema.hpp" @ONLY)
set(CUEXIS_INLINE_SCHEMA_FILE "${PROJECT_SOURCE_DIR}/schemas/candidate/cuexis.gameplay-inline.t4-k4.v1.schema.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CUEXIS_INLINE_SCHEMA_FILE}")
file(READ "${CUEXIS_INLINE_SCHEMA_FILE}" CUEXIS_INLINE_SCHEMA)
cuexis_embed_schema_literals(CUEXIS_INLINE_SCHEMA CUEXIS_INLINE_SCHEMA_LITERALS)
configure_file(src/gameplay_inline_schema.hpp.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/gameplay_inline_schema.hpp" @ONLY)
target_include_directories(cuexis_json_support PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

set_target_properties(cuexis_json_support PROPERTIES EXPORT_NAME InternalJsonSupport)

#  In the experimental flavor the shared Playback DLL pulls this static library and therefore
#  carries the nlohmann_json_schema_validator runtime dependency. The SDK install prefix must
#  carry that DLL: the staging reference-host gate only puts prefix/bin/*.dll on the sanitized
#  PATH, and the Player distribution collects its own closure through GET_RUNTIME_DEPENDENCIES
#  (cmake/PackagePlayer.cmake). The imported target is visible only in this directory scope.
if(CUEXIS_BUILD_FLAVOR STREQUAL "experimental"
   AND CUEXIS_LIBRARY_TYPE STREQUAL "SHARED" AND WIN32)
    install(IMPORTED_RUNTIME_ARTIFACTS nlohmann_json_schema_validator::validator
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

target_sources(cuexis_json_support
    PRIVATE
        src/bounded_parse.cpp
        src/json_conversion.hpp
        src/gameplay_author.cpp
        src/parse.cpp
        src/reader.cpp
        src/schema.cpp
        src/serialize.cpp
        src/value.cpp
    PRIVATE
        FILE_SET HEADERS
        BASE_DIRS include
        FILES
            include/cuexis/json/parse.hpp
            include/cuexis/json/reader.hpp
            include/cuexis/json/schema.hpp
            include/cuexis/json/value.hpp
)

target_include_directories(cuexis_json_support PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_features(cuexis_json_support PUBLIC cxx_std_20)

if(CUEXIS_BUILD_TESTS)
    target_compile_definitions(cuexis_json_support PRIVATE CUEXIS_JSON_PARSE_TEST_PROBE=1)
endif()

target_link_libraries(cuexis_json_support
    PUBLIC
        cuexis::core
    PRIVATE
        nlohmann_json::nlohmann_json
        nlohmann_json_schema_validator::validator
)
