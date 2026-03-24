cmake_minimum_required(VERSION 3.16)
project(telemetry_ingester)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (MSVC)
  add_compile_options("$<$<CONFIG:Release>:/O2>")
else()
  add_compile_options("$<$<CONFIG:Release>:-O2>")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(TELEMETRY_FETCH_SQLITE "Fetch SQLite when not found on the system." ON)

include(sqlite)

# ==== Telemetry Core Library ====
add_library(telemetry_core telemetry.cpp)
target_link_libraries(telemetry_core PUBLIC SQLite::SQLite3)
target_include_directories(telemetry_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# ==== Telemetry Core V2 Library ====
add_library(telemetry_core_v2 telemetrycore.cpp)
target_link_libraries(telemetry_core_v2 PUBLIC SQLite::SQLite3)
target_include_directories(telemetry_core_v2 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

#==== Telemetry Ingester Executable ====
add_executable(telemetry_ingester main.cpp)
target_link_libraries(telemetry_ingester PRIVATE telemetry_core telemetry_core_v2)
target_compile_definitions(telemetry_ingester PRIVATE
  RESULTS_DIR="${CMAKE_SOURCE_DIR}/results"
)

#==== Testing ====
include(CTest)
if (BUILD_TESTING)
  add_subdirectory(tests)
endif()
