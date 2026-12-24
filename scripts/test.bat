@echo off
setlocal
set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=dev"
where cmake >nul 2>nul
if errorlevel 1 (
    echo error: CMake and CTest are required 1>&2
    exit /b 1
)
cmake --build --preset %PRESET% || exit /b 1
ctest --test-dir build/%PRESET% --output-on-failure || exit /b 1
