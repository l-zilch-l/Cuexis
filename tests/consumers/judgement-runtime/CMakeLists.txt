cmake_minimum_required(VERSION 3.25)

project(CuexisJudgementRuntimeConsumer LANGUAGES CXX)

if(NOT DEFINED CUEXIS_SOURCE_DIR)
    message(FATAL_ERROR "CUEXIS_SOURCE_DIR is required")
endif()

set(CUEXIS_BUILD_PLAYER OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_SDL_ADAPTER OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_AUDIO_SDL_ADAPTER OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_OPENGL_ADAPTER OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_DEVELOPER_TOOLS OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_MEDIA_TOOLS OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_SHADER_TOOLS OFF CACHE BOOL "" FORCE)
set(CUEXIS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

add_subdirectory("${CUEXIS_SOURCE_DIR}" cuexis)

set(CUEXIS_JUDGEMENT_RUNTIME_COMPILE_PROBES
    prepared_identity_self_contained.cpp
    phase_types_self_contained.cpp
    normalized_score_self_contained.cpp
    advance_self_contained.cpp
    prepared_gameplay_records_self_contained.cpp
    prepared_gameplay_self_contained.cpp
    advance_kernel_self_contained.cpp
    judgement_session_self_contained.cpp
    runtime_input_self_contained.cpp
    runtime_recovery_self_contained.cpp
)

add_executable(rr_judgement_runtime main.cpp ${CUEXIS_JUDGEMENT_RUNTIME_COMPILE_PROBES})
target_compile_features(rr_judgement_runtime PRIVATE cxx_std_20)
# The runtime consumer sees Core and Judgement only: no Playback, Chart, CXC, gameplay packed,
# compile-side judgement target or candidate target is linked here. The include surface is the
# real usage requirement of cuexis::judgement, not a test-side copied header set.
target_link_libraries(rr_judgement_runtime PRIVATE Cuexis::Core cuexis::judgement)

# Two negative translation units, each built in its own configure run. They must fail because the
# header is not visible from this consumer's include roots:
#
#   - `author`:   the old author timebase header, which belongs to the compile side
#   - `timing`:   the shared timing header, which the judgement runtime does not provide
set(CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE "" CACHE STRING
    "Negative translation unit to build: author or timing")
if(CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE STREQUAL "author")
    add_executable(rr_judgement_runtime_negative_author negative_author_timebase.cpp)
    target_compile_features(rr_judgement_runtime_negative_author PRIVATE cxx_std_20)
    target_link_libraries(rr_judgement_runtime_negative_author PRIVATE Cuexis::Core cuexis::judgement)
elseif(CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE STREQUAL "timing")
    add_executable(rr_judgement_runtime_negative_timing negative_timing_map.cpp)
    target_compile_features(rr_judgement_runtime_negative_timing PRIVATE cxx_std_20)
    target_link_libraries(rr_judgement_runtime_negative_timing PRIVATE Cuexis::Core cuexis::judgement)
elseif(NOT CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE STREQUAL "")
    message(FATAL_ERROR "Unknown CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE value: ${CUEXIS_JUDGEMENT_CONSUMER_NEGATIVE}")
endif()

if(NOT CMAKE_GENERATOR MATCHES "^Ninja")
    message(FATAL_ERROR "The judgement-runtime consumer requires Ninja so its include trace is auditable")
endif()

if(MSVC)
    set(CUEXIS_CONSUMER_OBJECT_SUFFIX ".obj")
else()
    set(CUEXIS_CONSUMER_OBJECT_SUFFIX ".o")
endif()

enable_testing()
add_test(NAME rr_judgement_runtime COMMAND rr_judgement_runtime)
add_test(NAME rr_judgement_runtime_include_trace
    COMMAND "${CMAKE_COMMAND}"
        "-DCUEXIS_CONSUMER_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        "-DCUEXIS_CONSUMER_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
        "-DCUEXIS_CONSUMER_OBJECT_SUFFIX=${CUEXIS_CONSUMER_OBJECT_SUFFIX}"
        "-DCUEXIS_CONSUMER_RUNTIME_INCLUDE_ROOT=${CUEXIS_SOURCE_DIR}/engine/judgement/runtime_include"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/verify_include_trace.cmake"
)
