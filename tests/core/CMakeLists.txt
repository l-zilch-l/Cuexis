add_executable(cuexis_core_tests
    diagnostic_tests.cpp
    error_tests.cpp
    f135_interned_error_tests.cpp
    log_sink_tests.cpp
    math_tests.cpp
    result_tests.cpp
    sha256_tests.cpp
    thread_checker_tests.cpp
    uuid_tests.cpp
    version_tests.cpp
    ../support/f135_allocation_probe.cpp
)

if(CUEXIS_PD_METRICS_TEST_ONLY)
    target_sources(cuexis_core_tests PRIVATE
        ../pd/metrics_storage_tests.cpp
        ../pd/metrics_storage_other.cpp
    )
endif()

target_link_libraries(cuexis_core_tests
    PRIVATE
        cuexis::core
        Catch2::Catch2WithMain
)

if(MSVC AND CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
    # The executable's operator new/delete replacement cannot see allocations made inside a
    # shared cuexis_core. Debug builds use the process-wide CRT allocation hook; release builds
    # keep the owning-copy storage identity check and explicitly skip count-dependent cases.
    target_compile_definitions(cuexis_core_tests PRIVATE
        $<$<CONFIG:Debug>:CUEXIS_F135_USE_CRT_HOOK=1>
    )
endif()

include(Catch)
catch_discover_tests(cuexis_core_tests)
