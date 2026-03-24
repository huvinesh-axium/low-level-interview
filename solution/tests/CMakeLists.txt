# ===unit tests===
include(gtest)
include(GoogleTest)

# ===packet unit test===
add_executable(packet_unit_test packet_unit_test.cpp)
target_link_libraries(packet_unit_test PRIVATE GTest::gtest_main telemetry_core)
target_include_directories(packet_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(packet_unit_test)

# ===telemetry core v2 unit test===
add_executable(telemetrycore_v2_unit_test telemetrycore_v2_unit_test.cpp)
target_link_libraries(telemetrycore_v2_unit_test PRIVATE GTest::gtest_main telemetry_core_v2)
target_include_directories(telemetrycore_v2_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(telemetrycore_v2_unit_test)

# ===telemetry core writer unit test===
add_executable(telemetrycore_writer_unit_test telemetrycore_writer_unit_test.cpp)
target_link_libraries(telemetrycore_writer_unit_test PRIVATE GTest::gtest_main telemetry_core_v2)
target_include_directories(telemetrycore_writer_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(telemetrycore_writer_unit_test)

# ===lock-free queue unit test===
add_executable(lockfreequeue_unit_test lockfreequeue_unit_test.cpp)
target_link_libraries(lockfreequeue_unit_test PRIVATE GTest::gtest_main)
target_include_directories(lockfreequeue_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(lockfreequeue_unit_test)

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

add_executable(telemetrycore_v2_perf_test telemetrycore_v2_perf_test.cpp)
target_link_libraries(telemetrycore_v2_perf_test PRIVATE telemetry_core_v2)
target_include_directories(telemetrycore_v2_perf_test PRIVATE
  ${CMAKE_SOURCE_DIR}
  ${NANOBENCH_INCLUDE_DIR}
)

add_executable(telemetrycore_writer_perf_test telemetrycore_writer_perf_test.cpp)
target_link_libraries(telemetrycore_writer_perf_test PRIVATE telemetry_core_v2)
target_include_directories(telemetrycore_writer_perf_test PRIVATE
  ${CMAKE_SOURCE_DIR}
  ${NANOBENCH_INCLUDE_DIR}
)
