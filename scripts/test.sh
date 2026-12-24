#!/usr/bin/env bash
set -euo pipefail

preset="${1:-dev}"
if ! command -v cmake >/dev/null 2>&1 || ! command -v ctest >/dev/null 2>&1; then
    echo "error: CMake and CTest are required" >&2
    exit 1
fi
cmake --build --preset "$preset"
ctest --test-dir "build/$preset" --output-on-failure
