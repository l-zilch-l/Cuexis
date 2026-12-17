add_executable(cuexis_media_import_tests
    media_import_tests.cpp
)

target_compile_features(cuexis_media_import_tests PRIVATE cxx_std_20)
target_compile_definitions(cuexis_media_import_tests
    PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)
target_link_libraries(cuexis_media_import_tests
    PRIVATE
        cuexis::core
        cuexis::media_import
        Catch2::Catch2WithMain
)

if(WIN32)
    # RR-F143: the private worker process source is compiled into the test target so UTF-8 argument
    # conversion, Windows argv quoting, and the real child-process argv can be verified.
    target_sources(cuexis_media_import_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tools/media/media_importer/src/worker_process.cpp
    )
    target_include_directories(cuexis_media_import_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tools/media/media_importer/src
    )

    add_executable(cuexis_media_importer_worker_probe media_importer_worker_probe.cpp)
    target_compile_features(cuexis_media_importer_worker_probe PRIVATE cxx_std_20)
    if(MINGW)
        # Use the Unicode startup routine for the probe's wmain entry point.
        target_link_options(cuexis_media_importer_worker_probe PRIVATE -municode)
    endif()
    add_dependencies(cuexis_media_import_tests cuexis_media_importer_worker_probe)
    target_compile_definitions(cuexis_media_import_tests PRIVATE
        CUEXIS_MEDIA_IMPORTER_WORKER_PROBE="$<TARGET_FILE:cuexis_media_importer_worker_probe>"
    )
endif()

include(Catch)
catch_discover_tests(cuexis_media_import_tests)
