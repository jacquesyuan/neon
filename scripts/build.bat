@echo off
setlocal
set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=dev"
where cmake >nul 2>nul
if errorlevel 1 (
    echo error: CMake 3.20 or newer is required 1>&2
    exit /b 1
)
cmake --preset %PRESET% || exit /b 1
cmake --build --preset %PRESET% || exit /b 1
