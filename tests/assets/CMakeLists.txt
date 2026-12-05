set(cuexis_f207_scope_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/f207")
set(cuexis_f207_scope_generated_source
    "${cuexis_f207_scope_generated_dir}/resource_scope_injected.cpp"
)
add_custom_command(
    OUTPUT "${cuexis_f207_scope_generated_source}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${cuexis_f207_scope_generated_dir}"
    COMMAND "${CMAKE_COMMAND}"
        "-DINPUT=${PROJECT_SOURCE_DIR}/engine/assets/src/resource_scope.cpp"
        "-DOUTPUT=${cuexis_f207_scope_generated_source}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/generate_f207_scope.cmake"
    DEPENDS
        "${PROJECT_SOURCE_DIR}/engine/assets/src/resource_scope.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/generate_f207_scope.cmake"
    VERBATIM
)

add_executable(cuexis_assets_tests
    asset_database_tests.cpp
    asset_types_tests.cpp
    resource_manager_tests.cpp
)

target_link_libraries(cuexis_assets_tests
    PRIVATE
        cuexis::assets
        Catch2::Catch2WithMain
)

add_executable(cuexis_assets_scope_injected_tests
    f207_scope_transaction_tests.cpp
    "${cuexis_f207_scope_generated_source}"
)
target_include_directories(cuexis_assets_scope_injected_tests PRIVATE
    "${PROJECT_SOURCE_DIR}/engine/assets/include"
    "${PROJECT_SOURCE_DIR}/engine/assets/src"
)

if(MSVC)
    set_source_files_properties("${cuexis_f207_scope_generated_source}"
        PROPERTIES COMPILE_OPTIONS
        "/FI${CMAKE_CURRENT_SOURCE_DIR}/f207_scope_faults.hpp"
    )
else()
    set_source_files_properties("${cuexis_f207_scope_generated_source}"
        PROPERTIES COMPILE_OPTIONS
        "-include;${CMAKE_CURRENT_SOURCE_DIR}/f207_scope_faults.hpp"
    )
endif()
set_source_files_properties("${cuexis_f207_scope_generated_source}"
    PROPERTIES COMPILE_DEFINITIONS
    "CUEXIS_F207_CAPTURE_ERRORS=1"
)

target_link_libraries(cuexis_assets_scope_injected_tests
    PRIVATE
        cuexis::assets
        Catch2::Catch2WithMain
)
add_dependencies(cuexis_assets_tests cuexis_assets_scope_injected_tests)

include(Catch)
catch_discover_tests(cuexis_assets_tests)
catch_discover_tests(cuexis_assets_scope_injected_tests)
