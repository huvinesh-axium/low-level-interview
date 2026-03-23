cmake_minimum_required(VERSION 3.16)
project(telemetry_ingester)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Put build outputs in a predictable bin/lib layout.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(TELEMETRY_FETCH_SQLITE "Fetch SQLite when not found on the system." ON)

include(sqlite)

add_library(telemetry_core telemetry.cpp)
target_link_libraries(telemetry_core PUBLIC SQLite::SQLite3)
target_include_directories(telemetry_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(telemetry_ingester main.cpp)
target_link_libraries(telemetry_ingester PRIVATE telemetry_core)

include(CTest)
if (BUILD_TESTING)
  add_subdirectory(tests)
endif()
