add_executable(cuexis_chart_migrator main.cpp)

target_compile_features(cuexis_chart_migrator PRIVATE cxx_std_20)
target_link_libraries(cuexis_chart_migrator PRIVATE cuexis::chart cuexis::chart_tools)

# The P5-06 process gate injects publish/restore failures through an env switch that is only
# compiled into test builds; production builds keep the real commit path unchanged.
if(CUEXIS_BUILD_TESTS)
    target_compile_definitions(cuexis_chart_migrator PRIVATE CUEXIS_CHART_MIGRATOR_TEST_ACCESS)
endif()
