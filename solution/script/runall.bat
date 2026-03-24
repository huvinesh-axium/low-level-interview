@echo off
setlocal

set "SCRIPT_DIR=%~dp0"
for %%I in ("%SCRIPT_DIR%..") do set "ROOT=%%~fI"
set "BUILD_DIR=%ROOT%\build"
set "CONFIG=Release"
set "TEST_INPUT=%ROOT%\..\test.bin"
set "TEST_DB=%ROOT%\bin\telemetry.db"

if not exist "%BUILD_DIR%\CMakeCache.txt" (
  mkdir "%BUILD_DIR%"
  cmake -S "%ROOT%" -B "%BUILD_DIR%" -DCMAKE_BUILD_TYPE=%CONFIG%
  if errorlevel 1 goto :fail
)

echo [1/4] Building telemetry_ingester...
cmake --build "%BUILD_DIR%" --config %CONFIG% --target telemetry_ingester
if errorlevel 1 goto :fail

echo [2/4] Building unit tests...
cmake --build "%BUILD_DIR%" --config %CONFIG% --target packet_unit_test
if errorlevel 1 goto :fail

cmake --build "%BUILD_DIR%" --config %CONFIG% --target lockfreequeue_unit_test
if errorlevel 1 goto :fail

cmake --build "%BUILD_DIR%" --config %CONFIG% --target telemetrycore_v2_unit_test
if errorlevel 1 goto :fail

cmake --build "%BUILD_DIR%" --config %CONFIG% --target telemetrycore_writer_unit_test
if errorlevel 1 goto :fail

echo [3/4] Building performance tests...
cmake --build "%BUILD_DIR%" --config %CONFIG% --target packet_perf_test
if errorlevel 1 goto :fail

cmake --build "%BUILD_DIR%" --config %CONFIG% --target telemetrycore_v2_perf_test
if errorlevel 1 goto :fail

cmake --build "%BUILD_DIR%" --config %CONFIG% --target telemetrycore_writer_perf_test
if errorlevel 1 goto :fail

echo [4/4] Running telemetry_ingester, unit tests, and performance tests...

echo Running telemetry_ingester...
"%ROOT%\bin\%CONFIG%\telemetry_ingester.exe" --input "%TEST_INPUT%" --db "%TEST_DB%"
if errorlevel 1 goto :fail

echo Running packet_unit_test...
"%ROOT%\bin\%CONFIG%\packet_unit_test.exe"
if errorlevel 1 goto :fail

echo Running lockfreequeue_unit_test...
"%ROOT%\bin\%CONFIG%\lockfreequeue_unit_test.exe"
if errorlevel 1 goto :fail

echo Running telemetrycore_v2_unit_test...
"%ROOT%\bin\%CONFIG%\telemetrycore_v2_unit_test.exe"
if errorlevel 1 goto :fail

echo Running telemetrycore_writer_unit_test...
"%ROOT%\bin\%CONFIG%\telemetrycore_writer_unit_test.exe"
if errorlevel 1 goto :fail

echo Running packet_perf_test...
"%ROOT%\bin\%CONFIG%\packet_perf_test.exe"
if errorlevel 1 goto :fail

echo Running telemetrycore_v2_perf_test...
"%ROOT%\bin\%CONFIG%\telemetrycore_v2_perf_test.exe"
if errorlevel 1 goto :fail

echo Running telemetrycore_writer_perf_test...
"%ROOT%\bin\%CONFIG%\telemetrycore_writer_perf_test.exe"
if errorlevel 1 goto :fail

echo.
echo All tasks completed successfully.
exit /b 0

:fail
echo.
echo Run failed with exit code %errorlevel%.
exit /b %errorlevel%
