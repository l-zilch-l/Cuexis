cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CuexisVersion.cmake")

project(Cuexis VERSION ${CUEXIS_CMAKE_VERSION} LANGUAGES CXX)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CuexisMsvcDependencies.cmake")

# Catch2 and all C++ dependencies must use the same ABI as the active compiler.
# Fail during configure instead of deferring a toolchain mismatch to the linker.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND
   VCPKG_TARGET_TRIPLET MATCHES "windows" AND
   NOT VCPKG_TARGET_TRIPLET MATCHES "mingw")
    message(FATAL_ERROR
        "GNU/MinGW requires a *-mingw-* vcpkg triplet; got ${VCPKG_TARGET_TRIPLET}. "
        "Use the mingw-debug preset or configure with a matching triplet.")
endif()
if(MSVC AND VCPKG_TARGET_TRIPLET MATCHES "mingw")
    message(FATAL_ERROR
        "MSVC requires an MSVC vcpkg triplet; got ${VCPKG_TARGET_TRIPLET}.")
endif()

include(CTest)
include(CMakePackageConfigHelpers)
include(GNUInstallDirs)
include(GenerateExportHeader)

# Load the public library-type initialization before any option-dependent admission check reads
# CUEXIS_LIBRARY_TYPE. The observer/tooling gates below compare the resolved type, and an
# uninitialised cache variable would make a fresh observer-enabled Windows configuration fail
# before the project has a chance to resolve the default.
include("${PROJECT_SOURCE_DIR}/cmake/CuexisLibraryType.cmake")

if(PROJECT_IS_TOP_LEVEL)
    set(CUEXIS_TOP_LEVEL_DEFAULT ON)
    set(CUEXIS_TESTS_DEFAULT "${BUILD_TESTING}")
else()
    set(CUEXIS_TOP_LEVEL_DEFAULT OFF)
    set(CUEXIS_TESTS_DEFAULT OFF)
endif()

option(CUEXIS_BUILD_PLAYER "Build the Cuexis Player application" ${CUEXIS_TOP_LEVEL_DEFAULT})
option(CUEXIS_BUILD_SDL_ADAPTER "Build the SDL platform adapter" ${CUEXIS_BUILD_PLAYER})
option(CUEXIS_BUILD_AUDIO_SDL_ADAPTER "Build the SDL audio adapter" ${CUEXIS_BUILD_PLAYER})
option(CUEXIS_BUILD_OPENGL_ADAPTER "Build the OpenGL render adapter" ${CUEXIS_BUILD_PLAYER})
option(CUEXIS_BUILD_DEVELOPER_TOOLS "Build repository developer-only targets"
       ${CUEXIS_TOP_LEVEL_DEFAULT})
option(CUEXIS_BUILD_SHADER_TOOLS "Build the optional shader compiler module" OFF)
option(CUEXIS_BUILD_MEDIA_TOOLS "Build the optional offline media import library and tool" OFF)
option(CUEXIS_ENABLE_CHART_V5_CANDIDATE
       "Enable the experimental Chart v5 candidate Playback source path" OFF)
set(CUEXIS_BUILD_FLAVOR "production")
set(CUEXIS_EXPERIMENTAL_CONFIG_BLOCK "")
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    set(CUEXIS_BUILD_FLAVOR "experimental")
    add_compile_definitions(CUEXIS_EXPERIMENTAL_BUILD=1)
    set(CUEXIS_EXPERIMENTAL_CONFIG_BLOCK [=[
if(NOT Cuexis_ALLOW_EXPERIMENTAL)
    set(Cuexis_FOUND FALSE)
    set(Cuexis_NOT_FOUND_MESSAGE
        "Cuexis experimental package requires explicit Cuexis_ALLOW_EXPERIMENTAL=ON")
    return()
endif()
]=])
endif()
configure_file(cmake/CuexisInstallFlavor.cmake.in
    "${PROJECT_BINARY_DIR}/CuexisInstallFlavor.cmake" @ONLY)
# Register before subdirectories install any files. A prefix cannot change flavor in place.
install(SCRIPT "${PROJECT_BINARY_DIR}/CuexisInstallFlavor.cmake")
option(CUEXIS_BUILD_TESTS "Build the Cuexis test suite" ${CUEXIS_TESTS_DEFAULT})
option(CUEXIS_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(CUEXIS_ENABLE_CLANG_TIDY "Run clang-tidy while compiling Cuexis targets" OFF)
option(CUEXIS_ENABLE_COVERAGE "Enable compiler coverage instrumentation" OFF)
option(CUEXIS_PD_METRICS_TEST_ONLY "Enable bounded internal PD stage measurements (not production)" OFF)
option(CUEXIS_EXECUTION_DIAGNOSTICS_TEST_ONLY "Enable internal execution diagnostics (not production)" OFF)
if(CUEXIS_EXECUTION_DIAGNOSTICS_TEST_ONLY)
    if(NOT CUEXIS_BUILD_TESTS)
        message(FATAL_ERROR "Execution diagnostics require the test suite")
    endif()
    add_compile_definitions(CUEXIS_EXECUTION_DIAGNOSTICS_TEST_ONLY=1)
endif()
option(CUEXIS_RPA_OBSERVATION_TEST_ONLY "Enable F5/R0 owner-local read-only observation channel (not production)" OFF)
if(CUEXIS_RPA_OBSERVATION_TEST_ONLY)
    if(NOT CUEXIS_BUILD_TESTS)
        message(FATAL_ERROR "RPA observation requires the test suite")
    endif()
    add_compile_definitions(CUEXIS_RPA_OBSERVATION_TEST_ONLY=1)
endif()
option(CUEXIS_ALLOCATION_LIFETIME_OBSERVER "Enable opt-in PD allocation lifetime observer (not production)" OFF)
option(CUEXIS_EXECUTION_ALLOCATION_OBSERVER "Enable extended execution allocation attribution (not production)" OFF)
if(CUEXIS_EXECUTION_ALLOCATION_OBSERVER)
    if(NOT CUEXIS_ALLOCATION_LIFETIME_OBSERVER OR NOT CUEXIS_BUILD_TESTS)
        message(FATAL_ERROR "Execution allocation attribution requires the test lifetime observer")
    endif()
    add_compile_definitions(CUEXIS_EXECUTION_ALLOCATION_OBSERVER=1)
endif()
option(CUEXIS_PLAYBACK_TRACE_HARNESS "Enable internal scripted Player measurement (not production)" OFF)
if(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    if(NOT WIN32 OR NOT CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
        message(FATAL_ERROR "PD allocation observer requires Windows STATIC")
    endif()
    add_compile_definitions(CUEXIS_ALLOCATION_LIFETIME_OBSERVER=1)
endif()
if(CUEXIS_PD_METRICS_TEST_ONLY)
    add_compile_definitions(CUEXIS_PD_METRICS_TEST_ONLY=1)
endif()
set(CUEXIS_IMPLEMENTATION_SHA "" CACHE STRING
    "Git commit SHA recorded by deterministic implementation evidence")

if(CUEXIS_BUILD_TESTS AND NOT BUILD_TESTING)
    enable_testing()
endif()

if(CUEXIS_BUILD_OPENGL_ADAPTER AND NOT CUEXIS_BUILD_SDL_ADAPTER)
    message(FATAL_ERROR "CUEXIS_BUILD_OPENGL_ADAPTER requires CUEXIS_BUILD_SDL_ADAPTER")
endif()
if(CUEXIS_BUILD_PLAYER AND
   (NOT CUEXIS_BUILD_SDL_ADAPTER OR NOT CUEXIS_BUILD_AUDIO_SDL_ADAPTER OR
    NOT CUEXIS_BUILD_OPENGL_ADAPTER))
    message(FATAL_ERROR
        "CUEXIS_BUILD_PLAYER requires the SDL platform, SDL audio, and OpenGL adapters")
endif()

if(CUEXIS_ENABLE_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "CUEXIS_ENABLE_SANITIZERS requires Clang or GCC")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
endif()

if(CUEXIS_ENABLE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "CUEXIS_ENABLE_COVERAGE requires Clang or GCC")
    endif()
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif()

if(CUEXIS_ENABLE_CLANG_TIDY)
    find_program(CUEXIS_CLANG_TIDY_EXECUTABLE NAMES clang-tidy REQUIRED)
    set(CMAKE_CXX_CLANG_TIDY
        "${CUEXIS_CLANG_TIDY_EXECUTABLE};--config-file=${PROJECT_SOURCE_DIR}/.clang-tidy"
    )
endif()

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib")
endif()

configure_file(
    "${PROJECT_SOURCE_DIR}/cmake/version.hpp.in"
    "${PROJECT_BINARY_DIR}/generated/cuexis/version.hpp"
    @ONLY
)

include("${PROJECT_SOURCE_DIR}/cmake/CuexisWarnings.cmake")
include("${PROJECT_SOURCE_DIR}/cmake/VerifyArchitecture.cmake")

# The execution host is one owner-thread state machine split across units, so every target that
# exercises it compiles the same list. Keeping the list in one place is what stops a probe or a
# test target from linking only part of the state machine.
set(CUEXIS_EXECUTION_HOST_SOURCES
    "${PROJECT_SOURCE_DIR}/app/player/src/execution_host.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/execution_host_close.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/execution_host_frame.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/execution_host_replay.cpp"
    "${PROJECT_SOURCE_DIR}/app/player/src/execution_host_rpa.cpp"
)

add_subdirectory(engine)

# Application support libraries are created from the root so the engine tree only ever creates
# engine targets. A Player OFF headless configuration still builds and tests the support library;
# the candidate execution host is created before the window application because the candidate
# Player links it. Only the window application directory is entered for a Player build.
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE AND (CUEXIS_BUILD_PLAYER OR (BUILD_TESTING AND CUEXIS_BUILD_TESTS)))
    add_subdirectory("${PROJECT_SOURCE_DIR}/app/execution_host" "${PROJECT_BINARY_DIR}/app/execution_host")
endif()
if(CUEXIS_BUILD_PLAYER)
    add_subdirectory(app)
elseif(CUEXIS_BUILD_TESTS)
    add_subdirectory("${PROJECT_SOURCE_DIR}/app/player_support" "${PROJECT_BINARY_DIR}/app/player_support")
endif()

if(CUEXIS_BUILD_DEVELOPER_TOOLS OR CUEXIS_BUILD_MEDIA_TOOLS OR CUEXIS_BUILD_SHADER_TOOLS)
    add_subdirectory(tools)
endif()

if(CUEXIS_BUILD_TESTS)
    add_subdirectory(tests)
endif()

# Opt-in physical-device evidence. Never discovered by CTest or required by headless CI.
if(BUILD_TESTING AND CUEXIS_BUILD_TESTS AND CUEXIS_ENABLE_CHART_V5_CANDIDATE
   AND TARGET cuexis_platform_sdl AND TARGET cuexis_audio_sdl AND TARGET cuexis_render_opengl)
    find_package(Catch2 CONFIG REQUIRED)
    find_package(glad CONFIG REQUIRED)
    add_executable(cuexis_execution_device_probe
        tests/player/execution_device_probe.cpp
        tests/player/gpu_throughput_probe.cpp
        tests/player/pixel_readback_probe.cpp
        tests/pd/pd5_device_probe.cpp
        engine/render_opengl/src/gpu_timer.cpp
        ${CUEXIS_EXECUTION_HOST_SOURCES}
        app/player/src/snapshot_scene.cpp
    )
    target_compile_features(cuexis_execution_device_probe PRIVATE cxx_std_20)
    target_include_directories(cuexis_execution_device_probe PRIVATE
        "${PROJECT_SOURCE_DIR}/engine/judgement/internal"
        "${PROJECT_SOURCE_DIR}/engine/render_opengl/internal"
        "${PROJECT_SOURCE_DIR}/engine/playback/internal")
    target_compile_definitions(cuexis_execution_device_probe PRIVATE
        CUEXIS_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
        CUEXIS_PD5_CAPACITY_SOURCE_SHA="${CUEXIS_IMPLEMENTATION_SHA}"
    )
    target_link_libraries(cuexis_execution_device_probe PRIVATE
        cuexis::execution_host_support
        cuexis::playback cuexis::audio_sdl cuexis::platform_sdl cuexis::render_opengl cuexis::render
        cuexis::judgement cuexis::gameplay_packed Catch2::Catch2WithMain glad::glad
    )
endif()

if(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    foreach(probe cuexis_pd_host_probe cuexis_execution_device_probe)
        if(TARGET ${probe})
            if(CUEXIS_EXECUTION_ALLOCATION_OBSERVER)
                target_sources(${probe} PRIVATE tests/pd/execution_memory_observer.cpp
                    tests/pd/execution_memory_tests.cpp)
            else()
                target_sources(${probe} PRIVATE tests/pd/pd5_memory_observer.cpp)
            endif()
            target_link_libraries(${probe} PRIVATE psapi)
        endif()
    endforeach()
endif()

set(CUEXIS_ACTIVE_TARGETS
    cuexis_core
    cuexis_audio
    cuexis_filesystem
    cuexis_content
    cuexis_json_support
    cuexis_timing
    cuexis_project
    cuexis_world
    cuexis_assets
    cuexis_chart
    cuexis_animation
    cuexis_cxc
    cuexis_behavior
    cuexis_gameplay
    cuexis_judgement
    cuexis_render
    cuexis_debug
    cuexis_runtime
    cuexis_playback
    cuexis_playback_frame_layout_attach_object
    cuexis_playback_frame_helpers_object
    cuexis_presentation_renderer
)

# Application support targets are registered only when the root created them, so an application-free
# SDK configure keeps an exact active-target list instead of an expected one.
if(TARGET cuexis_player_support)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_player_support)
endif()

if(TARGET cuexis_judgement_compile)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_judgement_compile)
endif()

if(TARGET cuexis_execution_host_support)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_execution_host_support)
endif()
if(TARGET cuexis_cxc_candidate)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_cxc_candidate)
endif()
if(TARGET cuexis_chart_codec)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_chart_codec)
endif()
if(TARGET cuexis_chart_tools)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_chart_tools)
endif()
if(TARGET cuexis_gameplay_packed_source_tests)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_packed_source_tests)
endif()
if(TARGET cuexis_gameplay_packed_read)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_packed_read cuexis_gameplay_packed_source)
endif()
if(TARGET cuexis_gameplay_packed)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_packed)
endif()
if(CUEXIS_BUILD_SDL_ADAPTER)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_platform_sdl)
endif()
if(CUEXIS_BUILD_AUDIO_SDL_ADAPTER)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_audio_sdl)
endif()
if(CUEXIS_BUILD_OPENGL_ADAPTER)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_render_opengl)
endif()
if(TARGET cuexis_shader_cache)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_shader_cache)
endif()
if(TARGET cuexis_shader)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_shader)
endif()
if(TARGET cuexis_asset_importer)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_asset_importer)
endif()
if(CUEXIS_BUILD_PLAYER)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_player)
endif()
if(CUEXIS_BUILD_DEVELOPER_TOOLS)
    list(APPEND CUEXIS_ACTIVE_TARGETS
        cuexis_chart_migrator
        cuexis_chart_validator
        cuexis_cxc_pack
        cuexis_cxc_tool_common
        cuexis_cxc_unpack
        cuexis_cxc_validate
        cuexis_gameplay_author
        cuexis_chart_candidate
    )
endif()
if(TARGET cuexis_playback_entry_object)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_playback_entry_object)
endif()
if(TARGET cuexis_gameplay_author_cli)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_author_cli)
endif()
if(TARGET cuexis_gameplay_assemble)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_assemble)
endif()
if(TARGET cuexis_asset_publish)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_asset_publish)
endif()
if(CUEXIS_BUILD_MEDIA_TOOLS)
    list(APPEND CUEXIS_ACTIVE_TARGETS
        cuexis_media_import
        cuexis_media_importer
    )
endif()

if(CUEXIS_BUILD_TESTS)
    list(APPEND CUEXIS_ACTIVE_TARGETS
        cuexis_core_tests
        cuexis_audio_tests
        cuexis_filesystem_tests
        cuexis_content_tests
        cuexis_json_support_tests
        cuexis_timing_tests
        cuexis_project_tests
        cuexis_assets_tests
        cuexis_assets_scope_injected_tests
        cuexis_chart_tests
        cuexis_animation_tests
        cuexis_cxc_tests
        cuexis_behavior_tests
        cuexis_gameplay_tests
        cuexis_judgement_tests
        cuexis_rpa_tests
        cuexis_gameplay_packed_tests

        cuexis_debug_tests
        cuexis_render_tests
        cuexis_presentation_renderer_tests
        cuexis_player_support_tests
        cuexis_runtime_tests
        cuexis_world_tests
        cuexis_playback_tests
        cuexis_playback_allocation_tests
        cuexis_presentation_validation_tests
        cuexis_cfu_f_headless_consumer
        cuexis_cfu_f4_performance_probe
        cuexis_chart_capacity_probe
        cuexis_s4g_performance_probe
        cuexis_s5h_performance_probe
    )

    if(TARGET cuexis_host_protocol_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_host_protocol_tests)
    endif()
    if(TARGET cuexis_pd_baseline_probe)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_pd_baseline_probe)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_pd_allocation_probe)
    endif()
    if(TARGET cuexis_pd_host_probe)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_pd_host_probe)
    endif()
    if(TARGET cuexis_execution_host_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_execution_host_tests)
    endif()
    if(TARGET cuexis_execution_device_probe)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_execution_device_probe)
    endif()
    if(TARGET cuexis_platform_sdl_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_platform_sdl_tests)
    endif()
    if(TARGET cuexis_audio_sdl_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_audio_sdl_tests)
    endif()
    if(TARGET cuexis_render_opengl_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_render_opengl_tests)
    endif()
    if(TARGET cuexis_player_diagnostics_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_player_diagnostics_tests)
    endif()
    if(TARGET cuexis_player_control_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_player_control_tests)
    endif()
    if(TARGET cuexis_frame_layout_shared_consumer)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_frame_layout_shared_consumer)
    endif()
    if(TARGET cuexis_shader_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_shader_tests)
    endif()
    if(TARGET cuexis_media_import_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_media_import_tests)
    endif()
    if(TARGET cuexis_media_importer_worker_probe)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_media_importer_worker_probe)
    endif()
    if(TARGET cuexis_asset_publish_tests)
        list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_asset_publish_tests)
    endif()

    add_test(
        NAME cuexis_architecture_tests
        COMMAND "${CMAKE_COMMAND}"
            "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            -P "${PROJECT_SOURCE_DIR}/cmake/VerifyArchitecture.cmake"
    )
    if(CUEXIS_ENABLE_CHART_V5_CANDIDATE AND TARGET cuexis_gameplay_assemble AND
       TARGET cuexis_chart_candidate AND TARGET cuexis_cxc_pack)
        find_program(CUEXIS_COMPILE_PACK_PYTHON NAMES python python3 REQUIRED)
        add_test(NAME rr_compile_pack_cli COMMAND "${CUEXIS_COMPILE_PACK_PYTHON}" -I -B
            "${PROJECT_SOURCE_DIR}/tests/cxc/compile_pack_cli.py"
            "$<TARGET_FILE:cuexis_gameplay_assemble>" "$<TARGET_FILE:cuexis_chart_candidate>"
            "$<TARGET_FILE:cuexis_cxc_pack>")
        set_tests_properties(rr_compile_pack_cli PROPERTIES LABELS "candidate;cxc;cli" TIMEOUT 180)
    endif()
    if(TARGET cuexis_chart_migrator)
        add_test(
            NAME rr_chart_migrator_cli
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_CHART_MIGRATOR=$<TARGET_FILE:cuexis_chart_migrator>"
                "-DCUEXIS_CHART_MIGRATOR_WORK=${CMAKE_BINARY_DIR}/rr_chart_migrator_cli_work"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_CHART_MIGRATOR_TEST_ACCESS=${CUEXIS_BUILD_TESTS}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyChartMigratorCli.cmake"
        )
        set_tests_properties(rr_chart_migrator_cli PROPERTIES
            LABELS "chart;migration;cli" TIMEOUT 180)
    endif()
    if(TARGET cuexis_player)
        set(cuexis_rr_player_target ON)
    else()
        set(cuexis_rr_player_target OFF)
    endif()
    if(BUILD_TESTING AND CUEXIS_BUILD_TESTS)
        set(cuexis_rr_tests_enabled ON)
    else()
        set(cuexis_rr_tests_enabled OFF)
    endif()
    file(GLOB cuexis_codemodel_replies
        "${CMAKE_BINARY_DIR}/.cmake/api/v1/reply/codemodel-v2-*.json")
    if(cuexis_codemodel_replies)
        add_test(
            NAME cuexis_rr_playback_isolation
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_BINARY_DIR=${CMAKE_BINARY_DIR}"
                "-DCUEXIS_ENABLE_CHART_V5_CANDIDATE=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
                "-DCUEXIS_PLAYER_TARGET=${cuexis_rr_player_target}"
                "-DCUEXIS_LIBRARY_TYPE=${CUEXIS_LIBRARY_TYPE}"
                "-DCUEXIS_BUILD_DEVELOPER_TOOLS=${CUEXIS_BUILD_DEVELOPER_TOOLS}"
                "-DCUEXIS_BUILD_TESTS=${cuexis_rr_tests_enabled}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlaybackCandidateIsolation.cmake"
        )
        set_tests_properties(cuexis_rr_playback_isolation PROPERTIES
            LABELS "r1;playback;isolation"
            TIMEOUT 120
        )
    else()
        message(STATUS
            "cuexis_rr_playback_isolation: not registered; configure this build with the "
            "CMake File API codemodel query to run the target-graph gate")
    endif()
    #  RR-F302: the static installation and the pure Chart codec consumer are the installed-prefix
    #  half of the Chart source split. The install gate re-installs this configuration into a
    #  scratch prefix and checks the archive/header/export shape; the consumer gate builds the
    #  out-of-tree codec consumer and its Chart-tools negative translation units. A shared
    #  installation exports public libraries only, so the archive assertions apply to static.
    if(PROJECT_IS_TOP_LEVEL AND CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
        add_test(
            NAME cuexis_rr_timing_install_isolation
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_BINARY_DIR=${CMAKE_BINARY_DIR}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_ENABLE_CHART_V5_CANDIDATE=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
                "-DCUEXIS_LIBRARY_TYPE=${CUEXIS_LIBRARY_TYPE}"
                "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                "-DCUEXIS_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/rr-timing-install/prefix"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyTimingInstallIsolation.cmake"
        )
        set_tests_properties(cuexis_rr_timing_install_isolation PROPERTIES
            LABELS "chart;isolation;install" TIMEOUT 300
        )
    endif()
    if(PROJECT_IS_TOP_LEVEL AND CUEXIS_ENABLE_CHART_V5_CANDIDATE AND TARGET cuexis_chart_codec
       AND TARGET cuexis_chart_tools)
        add_test(
            NAME cuexis_rr_chart_codec_consumer
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_BINARY_DIR=${CMAKE_BINARY_DIR}"
                "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                "-DCUEXIS_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                "-DCUEXIS_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
                "-DCUEXIS_RC_COMPILER=${CMAKE_RC_COMPILER}"
                "-DCUEXIS_MT=${CMAKE_MT}"
                "-DCUEXIS_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
                "-DCUEXIS_VCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}"
                "-DCUEXIS_VCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}"
                "-DCUEXIS_CONSUMER_WORK_ROOT=${CMAKE_BINARY_DIR}/rr-chart-codec-consumer"
                "-DCUEXIS_REPORT_FILE=${CMAKE_BINARY_DIR}/rr-chart-codec-consumer-report.txt"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyChartCodecConsumer.cmake"
        )
        set_tests_properties(cuexis_rr_chart_codec_consumer PROPERTIES
            LABELS "chart;isolation;external"
            RESOURCE_LOCK cuexis_external_consumer
            TIMEOUT 900
        )
    endif()
    # R5 shared acceptance: the in-repo consumer and the real Player both run against the shared
    # Playback binary this build produced. It needs a real GL context; headless presets do not
    # build the Player and skip this registration.
    if(TARGET cuexis_player AND TARGET cuexis_frame_layout_shared_consumer)
        add_test(
            NAME rr_frame_layout_shared
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                "-DCUEXIS_PLAYER_DIR=$<TARGET_FILE_DIR:cuexis_player>"
                "-DCUEXIS_CONSUMER=$<TARGET_FILE:cuexis_frame_layout_shared_consumer>"
                -P "${PROJECT_SOURCE_DIR}/tests/player/run_frame_layout_shared.cmake"
        )
        set_tests_properties(rr_frame_layout_shared PROPERTIES
            LABELS "shared;r5;device"
            TIMEOUT 420
            RESOURCE_LOCK cuexis_external_consumer
        )
    endif()
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND CMAKE_GENERATOR MATCHES "^Ninja"
       AND NOT CMAKE_CROSSCOMPILING)
        add_test(NAME cuexis_msvc_dependency_tracking
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_VERIFY_DIR=${PROJECT_BINARY_DIR}/verification"
                "-DCUEXIS_VERIFY_COMPILER=${CMAKE_CXX_COMPILER}"
                "-DCUEXIS_VERIFY_COMPILER_ARG1=${CMAKE_CXX_COMPILER_ARG1}"
                "-DCUEXIS_VERIFY_NINJA=${CMAKE_MAKE_PROGRAM}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyMsvcDependencyTracking.cmake")
        set_tests_properties(cuexis_msvc_dependency_tracking PROPERTIES
            LABELS "build;dependencies" RUN_SERIAL TRUE TIMEOUT 120)
    endif()
    #  Round-6 diagnostic gate (CM-D04 / P1-09): the Gameplay V2 diagnostic code table must
    #  be registered centrally and validate before any code string may enter a public header.
    #  Script mode only, so it adds no cuexis_* target.
    add_test(
        NAME cuexis_gameplay_diagnostics_codes
        COMMAND "${CMAKE_COMMAND}"
            "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DCUEXIS_DIAGNOSTIC_CODES_FILE=${PROJECT_SOURCE_DIR}/schemas/cuexis.gameplay-diagnostics.v2.codes.json"
            -P "${PROJECT_SOURCE_DIR}/cmake/VerifyGameplayDiagnosticsCodes.cmake"
    )
    set_tests_properties(cuexis_gameplay_diagnostics_codes PROPERTIES
        LABELS "gameplay;judgement;diagnostics;schemas"
        TIMEOUT 60
    )
    foreach(diagnostic_mode IN ITEMS residuals negatives)
        set(diagnostic_extra_args "")
        if(diagnostic_mode STREQUAL "negatives")
            set(diagnostic_extra_args "--self-test")
        endif()
        add_test(NAME cuexis_gameplay_diagnostic_${diagnostic_mode}
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_DIAGNOSTIC_EXTRA_ARGS=${diagnostic_extra_args}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyGameplayDiagnosticFormalization.cmake")
        set_tests_properties(cuexis_gameplay_diagnostic_${diagnostic_mode} PROPERTIES
            LABELS "gameplay;judgement;diagnostics" TIMEOUT 120)
    endforeach()
    if(CUEXIS_BUILD_DEVELOPER_TOOLS)
        add_test(
            NAME cuexis_cxc_tools
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_CXC_PACK=$<TARGET_FILE:cuexis_cxc_pack>"
                "-DCUEXIS_CXC_VALIDATE=$<TARGET_FILE:cuexis_cxc_validate>"
                "-DCUEXIS_CXC_UNPACK=$<TARGET_FILE:cuexis_cxc_unpack>"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyCxcTools.cmake"
        )
        set_tests_properties(cuexis_cxc_tools PROPERTIES LABELS "cxc;tools" TIMEOUT 120)

        set(cuexis_implementation_sha "${CUEXIS_IMPLEMENTATION_SHA}")
        if(cuexis_implementation_sha STREQUAL "")
            find_package(Git QUIET)
            if(Git_FOUND)
                execute_process(
                    COMMAND "${GIT_EXECUTABLE}" -C "${PROJECT_SOURCE_DIR}" rev-parse HEAD
                    RESULT_VARIABLE cuexis_git_sha_result
                    OUTPUT_VARIABLE cuexis_implementation_sha
                    OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET
                )
            endif()
            if(NOT Git_FOUND OR NOT cuexis_git_sha_result EQUAL 0)
                message(FATAL_ERROR
                    "CFU-F3 requires CUEXIS_IMPLEMENTATION_SHA or a Git worktree")
            endif()
        endif()
        string(TOLOWER "${cuexis_implementation_sha}" cuexis_implementation_sha)
        string(LENGTH "${cuexis_implementation_sha}" cuexis_implementation_sha_length)
        if(NOT cuexis_implementation_sha_length EQUAL 40 OR
           NOT cuexis_implementation_sha MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR
                "CUEXIS_IMPLEMENTATION_SHA must be a full 40-character hexadecimal SHA")
        endif()

        add_test(
            NAME cuexis_cfu_f3_determinism
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_CXC_PACK=$<TARGET_FILE:cuexis_cxc_pack>"
                "-DCUEXIS_CHART_MIGRATOR=$<TARGET_FILE:cuexis_chart_migrator>"
                "-DCUEXIS_HEADLESS_CONSUMER=$<TARGET_FILE:cuexis_cfu_f_headless_consumer>"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                "-DCUEXIS_IMPLEMENTATION_SHA=${cuexis_implementation_sha}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyContentDeterminism.cmake"
        )
        set_tests_properties(cuexis_cfu_f3_determinism PROPERTIES
            LABELS "cfu-f;cfu-f3;determinism;cxc;chart;playback"
            TIMEOUT 120
        )
    endif()
    if(CUEXIS_BUILD_PLAYER)
        add_test(
            NAME cuexis_player_rejects_unknown_argument
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=unknown_argument
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_reports_sdl_init_failure
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=sdl_init
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_requires_chart_path_value
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=missing_chart_argument
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_reports_missing_chart
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=chart_open
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_requires_project_path_value
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=missing_project_argument
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_rejects_project_chart_conflict
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=project_chart_conflict
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        add_test(
            NAME cuexis_player_reports_missing_project
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_PLAYER=$<TARGET_FILE:cuexis_player>"
                -DCUEXIS_FAILURE_CASE=project_open
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerFailure.cmake"
        )
        # Without the Debug/candidate automation hooks these two cases need the Windows window
        # probe. A host without it reports a skip line that must become Skipped, not Passed.
        set_tests_properties(
            cuexis_player_reports_missing_chart
            cuexis_player_reports_missing_project
            PROPERTIES SKIP_REGULAR_EXPRESSION "skipped \\(helper unavailable\\)"
        )
    endif()

    if(PROJECT_IS_TOP_LEVEL)
        # Two different tools are needed, so they get two different variables.
        #
        # The export gate reads the *dynamic symbol table*, and `nm -D
        # --defined-only` is the right reader for ELF. PE uses its export directory.
        #
        # The reference-host gate reads the *import list*, and `nm` cannot serve
        # it on either non-MSVC format:
        #  - PE/COFF (MinGW): the import table is not a symbol table at all;
        #    `nm` answers "no symbols". objdump prints "DLL Name: <name>".
        #  - ELF (Linux): dependencies are DT_NEEDED entries, while `nm -D`
        #    prints symbols (libc_start_main@GLIBC_...), never library file
        #    names. objdump prints "NEEDED <name>".
        #
        # Sharing one variable pair between the two gates is what broke
        # cuexis_shared_export_surface on Linux: repurposing it to objdump fed
        # nm-only flags (`--defined-only`) to objdump.
        if(MSVC)
            find_program(CUEXIS_SYMBOL_TOOL NAMES dumpbin REQUIRED)
            set(CUEXIS_SYMBOL_TOOL_KIND dumpbin)
            set(CUEXIS_IMPORT_TOOL "${CUEXIS_SYMBOL_TOOL}")
            set(CUEXIS_IMPORT_TOOL_KIND "${CUEXIS_SYMBOL_TOOL_KIND}")
        elseif(WIN32)
            # PE exports live in the export directory, not an ELF dynamic symbol table.
            find_program(CUEXIS_PE_EXPORT_TOOL NAMES objdump REQUIRED)
            set(CUEXIS_SYMBOL_TOOL "${CUEXIS_PE_EXPORT_TOOL}")
            set(CUEXIS_SYMBOL_TOOL_KIND objdump)
            set(CUEXIS_IMPORT_TOOL "${CUEXIS_SYMBOL_TOOL}")
            set(CUEXIS_IMPORT_TOOL_KIND objdump)
        else()
            find_program(CUEXIS_SYMBOL_TOOL NAMES nm REQUIRED)
            set(CUEXIS_SYMBOL_TOOL_KIND nm)
            find_program(CUEXIS_IMPORT_TOOL NAMES objdump REQUIRED)
            set(CUEXIS_IMPORT_TOOL_KIND objdump)
        endif()
        foreach(consumer_mode IN ITEMS
                add_subdirectory
                add_subdirectory_playback
                add_subdirectory_audio_sdl
                find_package
                find_package_playback
                find_package_core
                find_package_audio_sdl)
            add_test(
                NAME cuexis_external_consumer_${consumer_mode}
                COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_CONSUMER_MODE=${consumer_mode}"
                    "-DCUEXIS_EXPERIMENTAL=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
                    "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                    "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                    "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                    "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                    "-DCUEXIS_LIBRARY_TYPE=${CUEXIS_LIBRARY_TYPE}"
                    "-DCUEXIS_SDK_API_VERSION=${CUEXIS_SDK_API_VERSION}"
                    "-DCUEXIS_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                    "-DCUEXIS_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
                    "-DCUEXIS_RC_COMPILER=${CMAKE_RC_COMPILER}"
                    "-DCUEXIS_MT=${CMAKE_MT}"
                    "-DCUEXIS_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
                    "-DCUEXIS_VCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}"
                    "-DCUEXIS_VCPKG_MANIFEST_MODE=${VCPKG_MANIFEST_MODE}"
                    "-DCUEXIS_VCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}"
                    -P "${PROJECT_SOURCE_DIR}/cmake/VerifyExternalConsumer.cmake"
            )
            set(external_consumer_labels "external;package")
            if(consumer_mode STREQUAL "add_subdirectory_playback" OR
               consumer_mode STREQUAL "find_package_playback")
                list(APPEND external_consumer_labels cfu-f cfu-f2 playback cxc headless)
            endif()
            set_tests_properties(cuexis_external_consumer_${consumer_mode} PROPERTIES
                LABELS "${external_consumer_labels}"
                RESOURCE_LOCK cuexis_external_consumer
                TIMEOUT 900
            )
        endforeach()
        if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
            set(gameplay_host_tool_arguments)
            if(TARGET cuexis_chart_candidate)
                list(APPEND gameplay_host_tool_arguments "-DCUEXIS_GAMEPLAY_TOOL=$<TARGET_FILE:cuexis_chart_candidate>")
            endif()
            add_test(NAME cuexis_gameplay_installed_consumer
                COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                    "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                    "-DCUEXIS_PLAYBACK_TESTS=$<TARGET_FILE:cuexis_playback_tests>"
                    "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                    "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                    "-DCUEXIS_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                    "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
                    "-DCMAKE_RC_COMPILER=${CMAKE_RC_COMPILER}"
                    "-DCMAKE_MT=${CMAKE_MT}"
                    "-DCUEXIS_VCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}"
                    "-DCUEXIS_VCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}"
                    "-DCUEXIS_ENABLE_SANITIZERS=${CUEXIS_ENABLE_SANITIZERS}"
                    ${gameplay_host_tool_arguments}
                    -P "${PROJECT_SOURCE_DIR}/cmake/VerifyGameplayInstalledConsumer.cmake")
            set_tests_properties(cuexis_gameplay_installed_consumer PROPERTIES
                LABELS "candidate;gameplay;external;package;headless"
                RESOURCE_LOCK cuexis_external_consumer TIMEOUT 900)
            add_test(NAME cuexis_rr_sdk_facade_compat
                COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                    "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                    "-DCUEXIS_PLAYBACK_TESTS=$<TARGET_FILE:cuexis_playback_tests>"
                    "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                    "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                    "-DCUEXIS_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                    "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
                    "-DCMAKE_RC_COMPILER=${CMAKE_RC_COMPILER}"
                    "-DCMAKE_MT=${CMAKE_MT}"
                    "-DCUEXIS_VCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}"
                    "-DCUEXIS_VCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}"
                    -P "${PROJECT_SOURCE_DIR}/cmake/VerifySdkFacadeCompat.cmake")
            set_tests_properties(cuexis_rr_sdk_facade_compat PROPERTIES
                LABELS "candidate;gameplay;external;package;headless;rpa"
                RESOURCE_LOCK cuexis_external_consumer TIMEOUT 900)
            if(TARGET cuexis_gameplay_assemble)
                add_test(NAME cuexis_gameplay_assembler_cli
                    COMMAND "${CMAKE_COMMAND}"
                        "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                        "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                        "-DCUEXIS_PLAYBACK_TESTS=$<TARGET_FILE:cuexis_playback_tests>"
                        "-DCUEXIS_ENABLE_SANITIZERS=${CUEXIS_ENABLE_SANITIZERS}"
                    ${gameplay_host_tool_arguments}
                        -P "${PROJECT_SOURCE_DIR}/cmake/VerifyGameplayAssemblerCli.cmake")
                set_tests_properties(cuexis_gameplay_assembler_cli PROPERTIES
                    LABELS "candidate;gameplay;assembler;package;headless"
                    RESOURCE_LOCK cuexis_external_consumer TIMEOUT 300)
            endif()
        endif()
        set(candidate_host_arguments)
        if(TARGET cuexis_chart_candidate)
            list(APPEND candidate_host_arguments
                "-DCUEXIS_CHART_TESTS=$<TARGET_FILE:cuexis_chart_tests>"
                "-DCUEXIS_CANDIDATE_TOOL=$<TARGET_FILE:cuexis_chart_candidate>")
        endif()
        add_test(
            NAME cuexis_reference_host_staging
            COMMAND "${CMAKE_COMMAND}"
                "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                "-DCUEXIS_LIBRARY_TYPE=${CUEXIS_LIBRARY_TYPE}"
                "-DCUEXIS_EXPERIMENTAL=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
                ${candidate_host_arguments}
                "-DCUEXIS_ENABLE_SANITIZERS=${CUEXIS_ENABLE_SANITIZERS}"
                "-DCUEXIS_ENABLE_COVERAGE=${CUEXIS_ENABLE_COVERAGE}"
                "-DCUEXIS_SDK_API_VERSION=${CUEXIS_SDK_API_VERSION}"
                "-DCUEXIS_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
                "-DCUEXIS_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
                "-DCUEXIS_RC_COMPILER=${CMAKE_RC_COMPILER}"
                "-DCUEXIS_MT=${CMAKE_MT}"
                "-DCUEXIS_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}"
                "-DCUEXIS_VCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}"
                "-DCUEXIS_VCPKG_MANIFEST_MODE=${VCPKG_MANIFEST_MODE}"
                "-DCUEXIS_VCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}"
                "-DCUEXIS_IMPORT_TOOL=${CUEXIS_IMPORT_TOOL}"
                "-DCUEXIS_IMPORT_TOOL_KIND=${CUEXIS_IMPORT_TOOL_KIND}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyReferenceHost.cmake"
        )
        set_tests_properties(cuexis_reference_host_staging PROPERTIES
            LABELS "external;package;s6-c4;reference-host"
            RESOURCE_LOCK cuexis_external_consumer
            TIMEOUT 900
        )
        # The command case parser is checked by a second, independent script. The
        # gate is the only judge of the command cases, so a defect in the gate
        # cannot be seen from the gate's own success count; this test reads the
        # same declaration data with a different algorithm (R9 D9/D10). It needs no
        # build, so it is also runnable on its own as
        #   cmake -P cmake/VerifyReferenceHostCommandParser.cmake
        # which is how the pinned lower-bound CMake job exercises it.
        add_test(
            NAME cuexis_reference_host_command_parser
            COMMAND "${CMAKE_COMMAND}"
                -P "${PROJECT_SOURCE_DIR}/cmake/VerifyReferenceHostCommandParser.cmake"
        )
        set_tests_properties(cuexis_reference_host_command_parser PROPERTIES
            LABELS "gate;reference-host;s6-c4"
            TIMEOUT 120
        )
        if(CUEXIS_BUILD_PLAYER)
            add_test(
                NAME cuexis_player_distribution
                COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
                    "-DCUEXIS_BINARY_DIR=${PROJECT_BINARY_DIR}"
                    "-DCUEXIS_GENERATOR=${CMAKE_GENERATOR}"
                    "-DCUEXIS_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
                    "-DCUEXIS_LIBRARY_TYPE=${CUEXIS_LIBRARY_TYPE}"
                    "-DCUEXIS_ENABLE_SANITIZERS=${CUEXIS_ENABLE_SANITIZERS}"
                    "-DCUEXIS_ENABLE_COVERAGE=${CUEXIS_ENABLE_COVERAGE}"
                    "-DCUEXIS_VERSION_DISPLAY=${CUEXIS_VERSION_DISPLAY}"
                    "-DCUEXIS_SDK_API_VERSION=${CUEXIS_SDK_API_VERSION}"
                    -P "${PROJECT_SOURCE_DIR}/cmake/VerifyPlayerDistribution.cmake"
            )
            set_tests_properties(cuexis_player_distribution PROPERTIES
                LABELS "external;package;s6-c4;player-distribution"
                RESOURCE_LOCK cuexis_external_consumer
                TIMEOUT 900
            )
        endif()
        if(CUEXIS_LIBRARY_TYPE STREQUAL "SHARED")
            add_test(
                NAME cuexis_shared_export_surface
                COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_SHARED_LIBRARY=$<TARGET_FILE:cuexis_playback>"
                    "-DCUEXIS_SYMBOL_TOOL=${CUEXIS_SYMBOL_TOOL}"
                    "-DCUEXIS_SYMBOL_TOOL_KIND=${CUEXIS_SYMBOL_TOOL_KIND}"
                    "-DCUEXIS_GAMEPLAY_CANDIDATE=${CUEXIS_ENABLE_CHART_V5_CANDIDATE}"
                    -P "${PROJECT_SOURCE_DIR}/cmake/VerifySharedExports.cmake"
            )
            set_tests_properties(cuexis_shared_export_surface PROPERTIES
                LABELS "shared;package"
            )
            if(CUEXIS_SYMBOL_TOOL_KIND STREQUAL "objdump")
                find_program(CUEXIS_EXPORT_GATE_PYTHON NAMES python3 python REQUIRED)
                add_test(NAME cuexis_pe_export_gate_negatives
                    COMMAND "${CUEXIS_EXPORT_GATE_PYTHON}" -B
                        "${PROJECT_SOURCE_DIR}/tools/verification/check_pe_export_gate.py"
                        --dll "$<TARGET_FILE:cuexis_playback>"
                        --objdump "${CUEXIS_SYMBOL_TOOL}" --cmake "${CMAKE_COMMAND}"
                        --candidate "${CUEXIS_ENABLE_CHART_V5_CANDIDATE}")
                set_tests_properties(cuexis_pe_export_gate_negatives PROPERTIES LABELS "shared;package")
            endif()
            if(MSVC)
                add_test(
                    NAME cuexis_shared_consumer_imports
                    COMMAND "${CMAKE_COMMAND}"
                        "-DCUEXIS_CONSUMER=${PROJECT_BINARY_DIR}/ec/p/build/cuexis_external_consumer.exe"
                        "-DCUEXIS_DUMPBIN=${CUEXIS_SYMBOL_TOOL}"
                        "-DCUEXIS_AUDIO_LIBRARY=$<TARGET_FILE_NAME:cuexis_audio>"
                        "-DCUEXIS_CORE_LIBRARY=$<TARGET_FILE_NAME:cuexis_core>"
                        "-DCUEXIS_CONTENT_LIBRARY=$<TARGET_FILE_NAME:cuexis_content>"
                        "-DCUEXIS_PLAYBACK_LIBRARY=$<TARGET_FILE_NAME:cuexis_playback>"
                        "-DCUEXIS_PLAYBACK_RUNTIME=$<TARGET_FILE:cuexis_playback>"
                        -P "${PROJECT_SOURCE_DIR}/cmake/VerifySharedConsumerImports.cmake"
                )
                set_tests_properties(cuexis_shared_consumer_imports PROPERTIES
                    DEPENDS cuexis_external_consumer_find_package
                    LABELS "shared;external;package"
                    RESOURCE_LOCK cuexis_external_consumer
                )
                add_test(
                    NAME cuexis_shared_playback_consumer_imports
                    COMMAND "${CMAKE_COMMAND}"
                        "-DCUEXIS_CONSUMER=${PROJECT_BINARY_DIR}/ec/pp/build/cuexis_external_consumer.exe"
                        "-DCUEXIS_DUMPBIN=${CUEXIS_SYMBOL_TOOL}"
                        "-DCUEXIS_AUDIO_LIBRARY=$<TARGET_FILE_NAME:cuexis_audio>"
                        "-DCUEXIS_CORE_LIBRARY=$<TARGET_FILE_NAME:cuexis_core>"
                        "-DCUEXIS_CONTENT_LIBRARY=$<TARGET_FILE_NAME:cuexis_content>"
                        "-DCUEXIS_PLAYBACK_LIBRARY=$<TARGET_FILE_NAME:cuexis_playback>"
                        "-DCUEXIS_PLAYBACK_RUNTIME=$<TARGET_FILE:cuexis_playback>"
                        -DCUEXIS_REQUIRE_CONTENT_IMPORT=OFF
                        -P "${PROJECT_SOURCE_DIR}/cmake/VerifySharedConsumerImports.cmake"
                )
                set_tests_properties(cuexis_shared_playback_consumer_imports PROPERTIES
                    DEPENDS cuexis_external_consumer_find_package_playback
                    LABELS "shared;external;package"
                    RESOURCE_LOCK cuexis_external_consumer
                )
            endif()
        endif()
    endif()
endif()

if(TARGET cuexis_gameplay_author_tests)
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_gameplay_author_tests)
endif()

foreach(target IN LISTS CUEXIS_ACTIVE_TARGETS)
    cuexis_enable_warnings(${target})
endforeach()

if(CUEXIS_BUILD_DEVELOPER_TOOLS)
    file(GLOB_RECURSE CUEXIS_FORMAT_FILES CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/app/*.cpp"
        "${PROJECT_SOURCE_DIR}/app/*.hpp"
        "${PROJECT_SOURCE_DIR}/cmake/*.hpp.in"
        "${PROJECT_SOURCE_DIR}/engine/*.cpp"
        "${PROJECT_SOURCE_DIR}/engine/*.hpp"
        "${PROJECT_SOURCE_DIR}/tests/*.cpp"
        "${PROJECT_SOURCE_DIR}/tests/*.hpp"
        "${PROJECT_SOURCE_DIR}/tools/*.cpp"
        "${PROJECT_SOURCE_DIR}/tools/*.hpp"
    )

    find_program(CUEXIS_CLANG_FORMAT_EXECUTABLE NAMES clang-format)
    if(CUEXIS_CLANG_FORMAT_EXECUTABLE)
        string(REPLACE ";" "\n" cuexis_format_file_lines "${CUEXIS_FORMAT_FILES}")
        file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/cuexis-format-files.txt"
            CONTENT "${cuexis_format_file_lines}\n")
        add_custom_target(cuexis_format_check
            COMMAND "${CMAKE_COMMAND}"
                    "-DCUEXIS_CLANG_FORMAT_EXECUTABLE=${CUEXIS_CLANG_FORMAT_EXECUTABLE}"
                    "-DCUEXIS_FORMAT_FILE_LIST=${CMAKE_BINARY_DIR}/cuexis-format-files.txt"
                    -P "${PROJECT_SOURCE_DIR}/cmake/CheckFormatting.cmake"
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            VERBATIM
        )
    else()
        add_custom_target(cuexis_format_check
            COMMAND "${CMAKE_COMMAND}" -E echo "clang-format was not found in PATH"
            COMMAND "${CMAKE_COMMAND}" -E false
            VERBATIM
        )
    endif()

    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_format_check)
endif()

if(CUEXIS_BUILD_PLAYER)
    # Custom target: it has no compilable sources, so it is registered after the
    # warning-flag loop.
    list(APPEND CUEXIS_ACTIVE_TARGETS cuexis_player_dist)
endif()

string(REPLACE ";" "\n" CUEXIS_ACTIVE_TARGETS_TEXT "${CUEXIS_ACTIVE_TARGETS}")
file(GENERATE
    OUTPUT "${PROJECT_BINARY_DIR}/generated/cuexis-targets.txt"
    CONTENT "${CUEXIS_ACTIVE_TARGETS_TEXT}\n"
)

set(CUEXIS_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/Cuexis"
    CACHE STRING "Cuexis CMake package installation directory"
)
set(CUEXIS_PUBLIC_EXPORT_TARGETS
    cuexis_core
    cuexis_audio
    cuexis_content
    cuexis_playback
)
set(CUEXIS_STATIC_IMPLEMENTATION_TARGETS
    cuexis_filesystem
    cuexis_json_support
    cuexis_timing
    cuexis_project
    cuexis_world
    cuexis_assets
    cuexis_chart
    cuexis_animation
    cuexis_cxc
    cuexis_behavior
    cuexis_gameplay
    cuexis_judgement
    cuexis_render
    cuexis_runtime
)
if(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    set_target_properties(cuexis_gameplay_packed_read PROPERTIES EXPORT_NAME InternalGameplayPackedRead)
    list(APPEND CUEXIS_STATIC_IMPLEMENTATION_TARGETS
        cuexis_gameplay_packed
        cuexis_gameplay_packed_read
        cuexis_gameplay_packed_source
        cuexis_cxc_candidate
        cuexis_chart_codec
        cuexis_chart_tools
        cuexis_judgement_compile
    )
endif()
install(TARGETS ${CUEXIS_PUBLIC_EXPORT_TARGETS}
    EXPORT CuexisTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    FILE_SET HEADERS DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
if(CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    install(TARGETS ${CUEXIS_STATIC_IMPLEMENTATION_TARGETS}
        EXPORT CuexisTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    )
endif()
if(TARGET cuexis_audio_sdl)
    install(TARGETS cuexis_audio_sdl
        EXPORT CuexisAudioSDLTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        FILE_SET HEADERS DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
endif()
install(FILES "${PROJECT_BINARY_DIR}/generated/cuexis/version.hpp"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cuexis"
)

if(CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    set(CUEXIS_STATIC_DEPENDENCY_BLOCK [=[
find_dependency(glm CONFIG)
find_dependency(EnTT CONFIG)
find_dependency(nlohmann_json CONFIG)
find_dependency(nlohmann_json_schema_validator CONFIG)
find_dependency(minizip-ng CONFIG)
]=])
else()
    set(CUEXIS_STATIC_DEPENDENCY_BLOCK "")
endif()

configure_package_config_file(
    "${PROJECT_SOURCE_DIR}/cmake/CuexisConfig.cmake.in"
    "${PROJECT_BINARY_DIR}/CuexisConfig.cmake"
    INSTALL_DESTINATION "${CUEXIS_INSTALL_CMAKEDIR}"
)
write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/CuexisConfigVersion.cmake"
    VERSION "${CUEXIS_SDK_API_VERSION}"
    COMPATIBILITY SameMinorVersion
)
install(EXPORT CuexisTargets
    FILE CuexisTargets.cmake
    NAMESPACE Cuexis::
    DESTINATION "${CUEXIS_INSTALL_CMAKEDIR}"
)
if(TARGET cuexis_audio_sdl)
    install(EXPORT CuexisAudioSDLTargets
        FILE CuexisAudioSDLTargets.cmake
        NAMESPACE Cuexis::
        DESTINATION "${CUEXIS_INSTALL_CMAKEDIR}"
    )
endif()
install(FILES
    "${PROJECT_BINARY_DIR}/CuexisConfig.cmake"
    "${PROJECT_BINARY_DIR}/CuexisConfigVersion.cmake"
    DESTINATION "${CUEXIS_INSTALL_CMAKEDIR}"
)
install(FILES
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/NOTICE"
    "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/Cuexis"
)
install(FILES "${PROJECT_SOURCE_DIR}/third_party/sha_intrinsics/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/Cuexis/licenses" RENAME sha-intrinsics-copyright)
install(FILES "${PROJECT_SOURCE_DIR}/third_party/fnv/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/Cuexis/licenses" RENAME fnv-copyright)

set(CUEXIS_DISTRIBUTED_VCPKG_PORTS
    entt
    glm
    json-schema-validator
    nlohmann-json
    tl-expected
)
if(CUEXIS_LIBRARY_TYPE STREQUAL "STATIC")
    list(APPEND CUEXIS_DISTRIBUTED_VCPKG_PORTS minizip-ng)
endif()
if(TARGET cuexis_audio_sdl)
    list(APPEND CUEXIS_DISTRIBUTED_VCPKG_PORTS sdl3)
endif()
foreach(port IN LISTS CUEXIS_DISTRIBUTED_VCPKG_PORTS)
    set(copyright_file
        "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/share/${port}/copyright")
    if(EXISTS "${copyright_file}")
        install(FILES "${copyright_file}"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/Cuexis/licenses"
            RENAME "${port}-copyright.txt"
        )
    endif()
endforeach()

cuexis_verify_target_dependencies(cuexis_core
    ALLOWED
        tl::expected
        glm::glm
)
cuexis_verify_target_dependencies(cuexis_audio
    ALLOWED
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_filesystem
    ALLOWED
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_content
    ALLOWED
        cuexis::core
        cuexis::filesystem
)
if(TARGET cuexis_execution_host_support)
    cuexis_verify_target_dependencies(cuexis_execution_host_support ALLOWED cuexis::playback)
endif()
if(TARGET cuexis_platform_sdl)
    cuexis_verify_target_dependencies(cuexis_platform_sdl
        ALLOWED
            cuexis::core
            SDL3::SDL3
    )
endif()
if(TARGET cuexis_audio_sdl)
    cuexis_verify_target_dependencies(cuexis_audio_sdl
        ALLOWED
            cuexis::audio
            SDL3::SDL3
    )
endif()
cuexis_verify_target_dependencies(cuexis_json_support
    ALLOWED
        cuexis::core
        nlohmann_json::nlohmann_json
        nlohmann_json_schema_validator::validator
)
cuexis_verify_target_dependencies(cuexis_timing
    ALLOWED
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_project
    ALLOWED
        cuexis::core
        cuexis::filesystem
        cuexis::json_support
)
cuexis_verify_target_dependencies(cuexis_world
    ALLOWED
        cuexis::core
        EnTT::EnTT
)
cuexis_verify_target_dependencies(cuexis_assets
    ALLOWED
        cuexis::content
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_chart
    ALLOWED
        cuexis::core
        cuexis::timing
        cuexis::json_support
)
cuexis_verify_target_dependencies(cuexis_animation
    ALLOWED
        cuexis::core
        cuexis::chart
        cuexis::world
)
if(TARGET cuexis_shader_cache)
    cuexis_verify_target_dependencies(cuexis_shader_cache
        ALLOWED
            cuexis::core
    )
endif()
if(TARGET cuexis_shader)
    # Imported names are owned by vcpkg ports shaderc / spirv-cross / spirv-tools.
    # They must not appear in installed CuexisConfig.cmake or the Playback link closure.
    cuexis_verify_target_dependencies(cuexis_shader
        ALLOWED
            cuexis::core
            cuexis::shader_cache
            unofficial::shaderc::shaderc
            spirv-cross-core
            spirv-cross-glsl
            spirv-cross-reflect
            SPIRV-Tools-static
    )
endif()
cuexis_verify_target_dependencies(cuexis_cxc
    ALLOWED
        cuexis::core
        cuexis::content
        cuexis::filesystem
        cuexis::project
        cuexis::chart
        cuexis::json_support
        MINIZIP::minizip-ng
)
if(TARGET cuexis_cxc_candidate)
    cuexis_verify_target_dependencies(cuexis_cxc_candidate
        ALLOWED
            cuexis::cxc
            cuexis::core
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            cuexis::json_support
    )
endif()
if(TARGET cuexis_chart_codec)
    cuexis_verify_target_dependencies(cuexis_chart_codec
        ALLOWED
            cuexis::chart
            cuexis::core
            cuexis::timing
    )
endif()
if(TARGET cuexis_chart_tools)
    cuexis_verify_target_dependencies(cuexis_chart_tools
        ALLOWED
            cuexis::chart
            cuexis::chart_codec
            cuexis::core
            cuexis::json_support
    )
endif()
cuexis_verify_target_dependencies(cuexis_behavior
    ALLOWED
        cuexis::core
        cuexis::world
)
cuexis_verify_target_dependencies(cuexis_gameplay
    ALLOWED
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_judgement
    ALLOWED
        cuexis::core
)
if(TARGET cuexis_judgement_compile)
    cuexis_verify_target_dependencies(cuexis_judgement_compile
        ALLOWED
            cuexis::judgement
            cuexis::timing
            cuexis::core
    )
endif()
if(TARGET cuexis_gameplay_packed_read)
    cuexis_verify_target_dependencies(cuexis_gameplay_packed_read ALLOWED
        cuexis::core cuexis::judgement cuexis::timing cuexis::chart cuexis::chart_codec cuexis::json_support)
    cuexis_verify_target_dependencies(cuexis_gameplay_packed_source ALLOWED
        cuexis::gameplay_packed_read cuexis::judgement_compile cuexis::chart cuexis::chart_codec
        cuexis::chart_tools cuexis::timing cuexis::core cuexis::json_support)
endif()
if(TARGET cuexis_gameplay_packed)
    cuexis_verify_target_dependencies(cuexis_gameplay_packed
        ALLOWED
            cuexis::json_support
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            cuexis::judgement
            cuexis::judgement_compile
            cuexis::filesystem
            cuexis::core
    )
endif()
if(TARGET cuexis_gameplay_author_tests)
    cuexis_verify_target_dependencies(cuexis_gameplay_author_tests
        ALLOWED cuexis::gameplay_author cuexis::chart_tools Catch2::Catch2WithMain)
endif()
if(TARGET cuexis_gameplay_author)
    cuexis_verify_target_dependencies(cuexis_gameplay_author
        ALLOWED cuexis::core cuexis::json_support cuexis::chart cuexis::chart_codec
                cuexis::chart_tools cuexis::judgement cuexis::gameplay_packed)
endif()
if(TARGET cuexis_gameplay_author_cli)
    cuexis_verify_target_dependencies(cuexis_gameplay_author_cli
        ALLOWED cuexis::gameplay_author cuexis::core cuexis::chart_tools cuexis::playback
                cuexis::cxc cuexis::cxc_candidate cuexis::asset_publish cuexis::gameplay_packed_source)
endif()
if(TARGET cuexis_gameplay_assemble)
    cuexis_verify_target_dependencies(cuexis_gameplay_assemble ALLOWED
        cuexis::gameplay_author_cli)
endif()
if(TARGET cuexis_chart_candidate)
    cuexis_verify_target_dependencies(cuexis_chart_candidate
        ALLOWED cuexis::chart cuexis::chart_codec cuexis::chart_tools cuexis::cxc
                cuexis::cxc_candidate cuexis::core cuexis::json_support
                cuexis::asset_publish cuexis::playback cuexis::gameplay_author_cli)
endif()
cuexis_verify_target_dependencies(cuexis_render
    ALLOWED
        cuexis::assets
        cuexis::core
)
cuexis_verify_target_dependencies(cuexis_debug
    ALLOWED
        cuexis::core
        cuexis::render
        cuexis::world
)
cuexis_verify_target_dependencies(cuexis_runtime
    ALLOWED
        cuexis::animation
        cuexis::assets
        cuexis::behavior
        cuexis::chart
        cuexis::core
        cuexis::gameplay
        cuexis::render
        cuexis::world
)
if(TARGET cuexis_render_opengl)
    set(cuexis_render_opengl_allowed
        cuexis::render
        cuexis::platform_sdl
        cuexis::playback
        cuexis::presentation_renderer
        cuexis::shader_cache
        glad::glad
        SDL3::SDL3
    )
    if(TARGET cuexis_shader)
        list(APPEND cuexis_render_opengl_allowed cuexis::shader)
    endif()
    cuexis_verify_target_dependencies(cuexis_render_opengl
        ALLOWED ${cuexis_render_opengl_allowed}
    )
endif()
cuexis_verify_target_dependencies(cuexis_playback
    ALLOWED
        cuexis::json_support
        cuexis::audio
        cuexis::content
        cuexis::core
        cuexis::animation
        cuexis::assets
        cuexis::chart
        cuexis::cxc
        cuexis::filesystem
        cuexis::project
        cuexis::render
        cuexis::runtime
        cuexis::world
        cuexis::judgement
        cuexis::judgement_compile
        cuexis::gameplay_packed
        cuexis::gameplay_packed_read
        cuexis::gameplay_packed_source
        cuexis::cxc_candidate
        cuexis::chart_codec
        cuexis::chart_tools
)
if(TARGET cuexis_playback_entry_object)
    cuexis_verify_target_dependencies(cuexis_playback_entry_object
        ALLOWED cuexis::audio cuexis::content cuexis::core cuexis::gameplay_packed
                cuexis::judgement cuexis::json_support
    )
endif()
cuexis_verify_target_dependencies(cuexis_playback_frame_helpers_object
    ALLOWED cuexis::audio cuexis::content cuexis::core
)
cuexis_verify_target_dependencies(cuexis_playback_frame_layout_attach_object
    ALLOWED
        cuexis::audio
        cuexis::content
        cuexis::core
        cuexis::animation
        cuexis::assets
        cuexis::chart
        cuexis::cxc
        cuexis::filesystem
        cuexis::project
        cuexis::runtime
        cuexis::render
        cuexis::world
        cuexis::judgement
        cuexis::judgement_compile
        cuexis::gameplay_packed
        cuexis::json_support
)

cuexis_verify_target_dependencies(cuexis_presentation_renderer
    ALLOWED
        cuexis::core
        cuexis::playback
        cuexis::render
)
if(TARGET cuexis_player_support)
    cuexis_verify_target_dependencies(cuexis_player_support
        ALLOWED
            cuexis::core
            cuexis::json_support
    )
endif()
if(TARGET cuexis_player)
    cuexis_verify_target_dependencies(cuexis_player
        ALLOWED cuexis::execution_host_support
            cuexis::audio
            cuexis::audio_sdl
            cuexis::playback
            cuexis::core
            # Reference Player source-only CXC projection reads candidate metadata.
            cuexis::cxc_candidate
            cuexis::filesystem
            # The formal keymap reader and support-table admission use the bounded JSON adapter.
            cuexis::json_support
            cuexis::platform_sdl
            cuexis::render
            cuexis::render_opengl
            cuexis::player_support
            spdlog::spdlog
            ole32 uuid
    )
endif()
if(TARGET cuexis_chart_migrator)
    cuexis_verify_target_dependencies(cuexis_chart_migrator
        ALLOWED
            cuexis::chart
            cuexis::chart_tools
    )
endif()
if(TARGET cuexis_chart_validator)
    cuexis_verify_target_dependencies(cuexis_chart_validator
        ALLOWED
            cuexis::chart
    )
endif()
if(TARGET cuexis_cxc_tool_common)
    cuexis_verify_target_dependencies(cuexis_cxc_tool_common
        ALLOWED
            cuexis_cxc
            cuexis::cxc_candidate
            cuexis::filesystem
            cuexis::json_support
            cuexis::project
            cuexis::chart
    )
endif()
if(TARGET cuexis_cxc_pack)
    cuexis_verify_target_dependencies(cuexis_cxc_pack
        ALLOWED
            cuexis::cxc_tool_common
    )
endif()
if(TARGET cuexis_cxc_validate)
    cuexis_verify_target_dependencies(cuexis_cxc_validate
        ALLOWED
            cuexis::cxc_tool_common
    )
endif()
if(TARGET cuexis_cxc_unpack)
    cuexis_verify_target_dependencies(cuexis_cxc_unpack
        ALLOWED
            cuexis::cxc_tool_common
    )
endif()
if(TARGET cuexis_asset_importer)
    cuexis_verify_target_dependencies(cuexis_asset_importer
        ALLOWED
            cuexis::shader
    )
endif()

if(TARGET cuexis_asset_publish)
    cuexis_verify_target_dependencies(cuexis_asset_publish
        ALLOWED
            cuexis::core
            cuexis_cxc
    )
endif()
if(TARGET cuexis_media_import)
    cuexis_verify_target_dependencies(cuexis_media_import
        ALLOWED
            cuexis::core
            FLAC::FLAC
            JPEG::JPEG
            Ogg::ogg
            PNG::PNG
            Vorbis::vorbis
            ZLIB::ZLIB
    )
endif()
if(TARGET cuexis_media_importer)
    cuexis_verify_target_dependencies(cuexis_media_importer
        ALLOWED
            cuexis::asset_publish
            cuexis::core
            cuexis::media_import
    )
endif()
if(TARGET cuexis_asset_publish_tests)
    cuexis_verify_target_dependencies(cuexis_asset_publish_tests
        ALLOWED
            cuexis::asset_publish
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            Catch2::Catch2WithMain
    )
endif()
if(TARGET cuexis_media_import_tests)
    cuexis_verify_target_dependencies(cuexis_media_import_tests
        ALLOWED
            cuexis::core
            cuexis::media_import
            Catch2::Catch2WithMain
    )
endif()

if(CUEXIS_BUILD_TESTS)
    cuexis_verify_target_dependencies(cuexis_core_tests
        ALLOWED
            cuexis::core
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_audio_tests
        ALLOWED
            cuexis::audio
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_filesystem_tests
        ALLOWED
            cuexis::filesystem
            Catch2::Catch2WithMain
    )

    cuexis_verify_target_dependencies(cuexis_content_tests
        ALLOWED
            cuexis::content
            Catch2::Catch2WithMain
    )
    if(TARGET cuexis_platform_sdl_tests)
        cuexis_verify_target_dependencies(cuexis_platform_sdl_tests
            ALLOWED
                cuexis::platform_sdl
                Catch2::Catch2WithMain
                SDL3::SDL3
        )
    endif()
    if(TARGET cuexis_audio_sdl_tests)
        cuexis_verify_target_dependencies(cuexis_audio_sdl_tests
            ALLOWED
                cuexis::audio
                cuexis::audio_sdl
                Catch2::Catch2WithMain
        )
    endif()
    cuexis_verify_target_dependencies(cuexis_json_support_tests
        ALLOWED
            cuexis::json_support
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_timing_tests
        ALLOWED
            cuexis::timing
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_project_tests
        ALLOWED
            cuexis::project
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_assets_tests
        ALLOWED
            cuexis::assets
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_assets_scope_injected_tests
        ALLOWED
            cuexis::assets
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_chart_tests
        ALLOWED
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            cuexis::json_support
            cuexis::behavior
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_animation_tests
        ALLOWED
            cuexis::animation
            Catch2::Catch2WithMain
    )
    if(TARGET cuexis_shader_tests)
        set(cuexis_shader_tests_allowed cuexis::shader_cache Catch2::Catch2WithMain)
        if(TARGET cuexis_shader)
            list(APPEND cuexis_shader_tests_allowed cuexis::shader)
        endif()
        cuexis_verify_target_dependencies(cuexis_shader_tests
            ALLOWED ${cuexis_shader_tests_allowed}
        )
    endif()
    cuexis_verify_target_dependencies(cuexis_s4g_performance_probe
        ALLOWED
            cuexis::animation
            Psapi
    )
    cuexis_verify_target_dependencies(cuexis_s5h_performance_probe
        ALLOWED
            cuexis::playback
            Psapi
    )
    cuexis_verify_target_dependencies(cuexis_cxc_tests
        ALLOWED
            cuexis::json_support
            cuexis::playback
            cuexis::gameplay_packed_source
            cuexis::gameplay_author_cli
            cuexis_cxc
            cuexis::cxc_candidate
            cuexis::cxc_tool_common
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_behavior_tests
        ALLOWED
            cuexis::behavior
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_gameplay_tests
        ALLOWED
            cuexis::gameplay
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_judgement_tests
        ALLOWED
            cuexis::judgement
            cuexis::judgement_compile
            cuexis::gameplay_packed_source
            # The candidate-only capsule fixture uses the build-only legacy read/write adapter as
            # its byte oracle, matching cuexis_gameplay_packed_tests above.
            cuexis::gameplay_packed
            cuexis::chart_tools
            cuexis::json_support
            cuexis::timing
            Catch2::Catch2WithMain
    )
    if(TARGET cuexis_pd_baseline_probe)
        cuexis_verify_target_dependencies(cuexis_pd_baseline_probe
            ALLOWED cuexis::playback cuexis::judgement cuexis::gameplay_packed
                cuexis::execution_host_support cuexis::presentation_renderer Catch2::Catch2WithMain)
        cuexis_verify_target_dependencies(cuexis_pd_allocation_probe
            ALLOWED cuexis::playback cuexis::judgement cuexis::gameplay_packed
                cuexis::execution_host_support cuexis::presentation_renderer Catch2::Catch2WithMain)
    endif()
    if(TARGET cuexis_pd_host_probe)
        cuexis_verify_target_dependencies(cuexis_pd_host_probe
            ALLOWED cuexis::execution_host_support cuexis::playback cuexis::presentation_renderer
                cuexis::render cuexis::judgement cuexis::gameplay_packed Catch2::Catch2WithMain
                psapi)
    endif()
    cuexis_verify_target_dependencies(cuexis_rpa_tests
        ALLOWED
            cuexis::playback
            cuexis::judgement
            cuexis::judgement_compile
            Catch2::Catch2WithMain
    )
    if(TARGET cuexis_host_protocol_tests)
        cuexis_verify_target_dependencies(cuexis_host_protocol_tests
            ALLOWED cuexis::execution_host_support
                cuexis::playback
                cuexis::presentation_renderer
                Catch2::Catch2WithMain
        )
    endif()
    if(TARGET cuexis_execution_host_tests)
        cuexis_verify_target_dependencies(cuexis_execution_host_tests
            ALLOWED cuexis::execution_host_support cuexis::playback cuexis::presentation_renderer cuexis::render cuexis::judgement
                    cuexis::gameplay_packed Catch2::Catch2WithMain
        )
    endif()
    if(TARGET cuexis_execution_device_probe)
        cuexis_verify_target_dependencies(cuexis_execution_device_probe
            ALLOWED cuexis::execution_host_support cuexis::playback cuexis::audio_sdl cuexis::platform_sdl cuexis::render_opengl cuexis::render
                    cuexis::judgement cuexis::gameplay_packed Catch2::Catch2WithMain glad::glad
                    psapi
        )
    endif()
    if(TARGET cuexis_gameplay_packed_source_tests)
        cuexis_verify_target_dependencies(cuexis_gameplay_packed_source_tests ALLOWED
            cuexis::gameplay_packed_source cuexis::project cuexis::json_support Catch2::Catch2WithMain)
    endif()
    cuexis_verify_target_dependencies(cuexis_gameplay_packed_tests
        ALLOWED
            cuexis::gameplay_packed
            cuexis::chart_tools
            cuexis::json_support
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_debug_tests
        ALLOWED
            cuexis::debug
            Catch2::Catch2WithMain
    )
    if(TARGET cuexis_render_opengl_tests)
        cuexis_verify_target_dependencies(cuexis_render_opengl_tests
            ALLOWED
                cuexis_playback_frame_layout_attach_object
                cuexis::playback
                cuexis::platform_sdl
                cuexis::render_opengl
                SDL3::SDL3
                Catch2::Catch2
        )
    endif()
    if(TARGET cuexis_player_diagnostics_tests)
        cuexis_verify_target_dependencies(cuexis_player_diagnostics_tests
            ALLOWED
                cuexis::audio
                cuexis::core
                cuexis::playback
                cuexis::render
                Catch2::Catch2WithMain
        )
    endif()
    if(TARGET cuexis_player_control_tests)
        cuexis_verify_target_dependencies(cuexis_player_control_tests
            ALLOWED
                cuexis::audio
                # The real SdlPlayerSurface cases compile the production assembly unit; these are
                # build-tree test-only device edges (PRIVATE, not installed, not distributed).
                cuexis::audio_sdl
                cuexis::core
                cuexis::cxc
                # Candidate control tests reuse the candidate-macro AudioWorker from the existing
                # application support archive; ordinary builds compile that unit directly.
                cuexis::execution_host_support
                # The Player control tests compile the production source projection unit.
                cuexis::cxc_candidate
                cuexis::filesystem
                cuexis::json_support
                cuexis::playback
                cuexis::player_support
                cuexis::platform_sdl
                cuexis::presentation_renderer
                cuexis::render
                cuexis::render_opengl
                SDL3::SDL3
                spdlog::spdlog
                Catch2::Catch2WithMain
        )
    endif()
    cuexis_verify_target_dependencies(cuexis_render_tests
        ALLOWED
            cuexis::render
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_presentation_renderer_tests
        ALLOWED
            cuexis::presentation_renderer
            Catch2::Catch2
    )
    cuexis_verify_target_dependencies(cuexis_player_support_tests
        ALLOWED
            cuexis::player_support
            Catch2::Catch2
    )
    cuexis_verify_target_dependencies(cuexis_runtime_tests
        ALLOWED
            cuexis::animation
            cuexis::assets
            cuexis::behavior
            cuexis::chart
            cuexis::chart_tools
            cuexis::gameplay
            cuexis::render
            cuexis::runtime
            cuexis::world
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_world_tests
        ALLOWED
            cuexis::world
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_playback_tests
        ALLOWED cuexis::execution_host_support
            cuexis::audio
            # rr_r1_playback_sources includes the private session header, which includes the
            # animation public header; test-only edge, the Playback library keeps its own list.
            cuexis::animation
            cuexis::assets
            cuexis::chart
            cuexis::chart_tools
            cuexis::cxc
            cuexis::cxc_candidate
            cuexis::playback
            cuexis::presentation_renderer
            cuexis::gameplay_packed_read
            cuexis::gameplay_packed_source
            cuexis::project
            cuexis::gameplay_packed
            cuexis::judgement
            cuexis::judgement_compile
            Catch2::Catch2WithMain
            cuexis::json_support
    )
    cuexis_verify_target_dependencies(cuexis_playback_allocation_tests
        ALLOWED
            cuexis::playback
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_presentation_validation_tests
        ALLOWED
            cuexis::playback
            Catch2::Catch2WithMain
    )
    cuexis_verify_target_dependencies(cuexis_cfu_f_headless_consumer
        ALLOWED
            cuexis::playback
    )
    cuexis_verify_target_dependencies(cuexis_cfu_f4_performance_probe
        ALLOWED
            cuexis_cxc
            cuexis::playback
            Psapi
    )
    cuexis_verify_target_dependencies(cuexis_chart_capacity_probe
        ALLOWED
            cuexis::chart
            cuexis::chart_codec
            cuexis::chart_tools
            Psapi
    )
endif()

cuexis_verify_application_boundaries()

cuexis_verify_active_targets(
    SOURCE_DIR "${PROJECT_SOURCE_DIR}"
    ALLOWED ${CUEXIS_ACTIVE_TARGETS}
)
