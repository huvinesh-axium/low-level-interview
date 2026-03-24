# ===unit tests===
include(gtest)
include(GoogleTest)

# ===telemetry core v2 unit test===
add_executable(telemetry_parser_unit_test telemetry_parser_unit_test.cpp)
target_link_libraries(telemetry_parser_unit_test PRIVATE GTest::gtest_main telemetry_core)
target_include_directories(telemetry_parser_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(telemetry_parser_unit_test)

# ===telemetry core writer unit test===
add_executable(telemetry_writer_unit_test telemetry_writer_unit_test.cpp)
target_link_libraries(telemetry_writer_unit_test PRIVATE GTest::gtest_main telemetry_core)
target_include_directories(telemetry_writer_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(telemetry_writer_unit_test)

# ===lock-free queue unit test===
add_executable(lockfreequeue_unit_test lockfreequeue_unit_test.cpp)
target_link_libraries(lockfreequeue_unit_test PRIVATE GTest::gtest_main)
target_include_directories(lockfreequeue_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(lockfreequeue_unit_test)

# ===performance tests===
include(nanobench)

add_executable(telemetry_parser_perf_test telemetry_parser_perf_test.cpp)
target_link_libraries(telemetry_parser_perf_test PRIVATE telemetry_core)
target_include_directories(telemetry_parser_perf_test PRIVATE
  ${CMAKE_SOURCE_DIR}
  ${NANOBENCH_INCLUDE_DIR}
)
