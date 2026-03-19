cmake_minimum_required(VERSION 3.16)
project(telemetry_ingester)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Put build outputs in a predictable bin/lib layout.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/lib")

option(TELEMETRY_FETCH_SQLITE "Fetch SQLite when not found on the system." ON)

find_package(SQLite3 QUIET)

if (NOT SQLite3_FOUND AND TELEMETRY_FETCH_SQLITE)
  include(FetchContent)

  message(STATUS "System SQLite3 not found. Fetching SQLite amalgamation...")
  FetchContent_Declare(
    sqlite_amalgamation
    URL https://www.sqlite.org/2024/sqlite-amalgamation-3460000.zip
  )
  FetchContent_GetProperties(sqlite_amalgamation)
  if (NOT sqlite_amalgamation_POPULATED)
    FetchContent_Populate(sqlite_amalgamation)
  endif()

  file(
    GLOB_RECURSE SQLITE3_C_FILE
    "${sqlite_amalgamation_SOURCE_DIR}/sqlite3.c"
  )
  file(
    GLOB_RECURSE SQLITE3_H_FILE
    "${sqlite_amalgamation_SOURCE_DIR}/sqlite3.h"
  )

  list(LENGTH SQLITE3_C_FILE SQLITE3_C_FILE_COUNT)
  list(LENGTH SQLITE3_H_FILE SQLITE3_H_FILE_COUNT)
  if (SQLITE3_C_FILE_COUNT EQUAL 0 OR SQLITE3_H_FILE_COUNT EQUAL 0)
    message(
      FATAL_ERROR
      "Fetched SQLite amalgamation is missing sqlite3.c/sqlite3.h."
    )
  endif()

  list(GET SQLITE3_C_FILE 0 SQLITE3_C_PATH)
  list(GET SQLITE3_H_FILE 0 SQLITE3_H_PATH)
  get_filename_component(SQLITE3_INCLUDE_DIR "${SQLITE3_H_PATH}" DIRECTORY)

  add_library(sqlite3_amalgamation STATIC "${SQLITE3_C_PATH}")
  target_include_directories(sqlite3_amalgamation PUBLIC "${SQLITE3_INCLUDE_DIR}")
  target_compile_definitions(sqlite3_amalgamation PRIVATE SQLITE_THREADSAFE=1)

  add_library(SQLite::SQLite3 ALIAS sqlite3_amalgamation)
  set(SQLite3_FOUND TRUE)
endif()

if (NOT SQLite3_FOUND)
  message(
    FATAL_ERROR
    "SQLite3 not found. Install system SQLite dev package or configure with "
    "-DTELEMETRY_FETCH_SQLITE=ON and internet access."
  )
endif()

add_executable(telemetry_ingester main.cpp)

target_link_libraries(telemetry_ingester PRIVATE SQLite::SQLite3)
