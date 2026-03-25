# ===unit tests===
include(gtest)
include(GoogleTest)

# ===packet unit test===
add_executable(packet_unit_test packet_unit_test.cpp)
target_link_libraries(packet_unit_test PRIVATE GTest::gtest_main telemetry_core)
target_include_directories(packet_unit_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(packet_unit_test)
