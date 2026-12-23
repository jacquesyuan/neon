#!/usr/bin/env bash
set -euo pipefail

if ! command -v clang-format >/dev/null 2>&1; then
    echo "error: clang-format is required for formatting" >&2
    exit 1
fi
find engine tools tests samples -type f \( -name '*.cpp' -o -name '*.h' \) -print0 \
    | xargs -0 -r clang-format -i
