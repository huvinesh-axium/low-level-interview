include_guard(GLOBAL)

include(FetchContent)

FetchContent_Declare(
  nanobench
  URL https://github.com/martinus/nanobench/archive/refs/tags/v4.3.11.zip
)
FetchContent_MakeAvailable(nanobench)

set(NANOBENCH_INCLUDE_DIR "${nanobench_SOURCE_DIR}/src/include")