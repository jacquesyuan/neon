#!/usr/bin/env bash
set -euo pipefail

preset="${1:-dev}"
if ! command -v cmake >/dev/null 2>&1; then
    echo "error: CMake 3.20 or newer is required" >&2
    exit 1
fi
cmake --preset "$preset"
cmake --build --preset "$preset"
