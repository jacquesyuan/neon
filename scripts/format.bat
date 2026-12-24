@echo off
setlocal
where clang-format >nul 2>nul
if errorlevel 1 (
    echo error: clang-format is required for formatting 1>&2
    exit /b 1
)
for /r %%F in (*.cpp *.h) do clang-format -i "%%F"
