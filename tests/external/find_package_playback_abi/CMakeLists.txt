cmake_minimum_required(VERSION 3.25)

project(CuexisInstalledPlaybackAbiConsumer LANGUAGES CXX)

find_package(Cuexis 0.10.0 CONFIG REQUIRED COMPONENTS Playback)

if(NOT TARGET Cuexis::Playback)
    message(FATAL_ERROR "Cuexis::Playback is required")
endif()
if(NOT Cuexis_BUILD_FLAVOR MATCHES "^(production|experimental)$")
    message(FATAL_ERROR "Unexpected Cuexis build flavor: ${Cuexis_BUILD_FLAVOR}")
endif()

get_filename_component(cuexis_prefix "${Cuexis_DIR}/../../.." ABSOLUTE)
set(cuexis_execution_control
    "${cuexis_prefix}/include/cuexis/playback/execution_control.hpp")
if(Cuexis_BUILD_FLAVOR STREQUAL "experimental")
    if(NOT EXISTS "${cuexis_execution_control}")
        message(FATAL_ERROR "The experimental prefix does not install execution_control.hpp")
    endif()
elseif(EXISTS "${cuexis_execution_control}")
    message(FATAL_ERROR "The production prefix unexpectedly installs execution_control.hpp")
endif()

add_executable(cuexis_playback_abi_consumer ../playback_abi_consumer.cpp)
target_link_libraries(cuexis_playback_abi_consumer PRIVATE Cuexis::Playback)
target_compile_features(cuexis_playback_abi_consumer PRIVATE cxx_std_20)
if(Cuexis_BUILD_FLAVOR STREQUAL "experimental")
    target_compile_definitions(cuexis_playback_abi_consumer
        PRIVATE CUEXIS_ABI_EXPECT_CANDIDATE=1)
endif()

if(MSVC)
    target_compile_options(cuexis_playback_abi_consumer PRIVATE /W4 /utf-8)
else()
    target_compile_options(cuexis_playback_abi_consumer PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
add_test(NAME cuexis_playback_abi_run COMMAND cuexis_playback_abi_consumer)
