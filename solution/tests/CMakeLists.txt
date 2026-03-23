# ===unit tests===
include(gtest)

add_executable(packet_unit_test packet_unit_test.cpp)
target_link_libraries(packet_unit_test PRIVATE GTest::gtest_main telemetry_core)
target_include_directories(packet_unit_test PRIVATE ${CMAKE_SOURCE_DIR})

include(GoogleTest)
gtest_discover_tests(packet_unit_test)

# ===performance tests===
include(nanobench)

add_executable(packet_perf_test packet_perf_test.cpp)
target_link_libraries(packet_perf_test PRIVATE telemetry_core)
target_include_directories(packet_perf_test PRIVATE
  ${CMAKE_SOURCE_DIR}
  ${NANOBENCH_INCLUDE_DIR}
)
target_compile_definitions(packet_perf_test PRIVATE
  RESULTS_DIR="${CMAKE_SOURCE_DIR}/results"
)
