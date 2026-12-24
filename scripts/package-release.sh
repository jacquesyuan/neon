#!/usr/bin/env bash
set -euo pipefail

# Package the headless CLI and validation sample without including build trees.
# Usage: scripts/package-release.sh [build-dir] [output-dir] [target]
build_dir="${1:-build/release}"
output_dir="${2:-dist}"
target="${3:-linux-x64}"

if [[ ! -d "$build_dir" ]]; then
    echo "error: build directory does not exist: $build_dir" >&2
    exit 1
fi
if [[ "$target" != linux-* && "$target" != windows-* ]]; then
    echo "error: target must start with linux- or windows-: $target" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$(cd "$build_dir" && pwd)"
output_dir="$(mkdir -p "$output_dir" && cd "$output_dir" && pwd)"
package_dir="$output_dir/package-$target"
rm -rf "$package_dir"
mkdir -p "$package_dir"

find_binary() {
    local name="$1"
    local candidate
    for candidate in \
        "$build_dir/$name" \
        "$build_dir/$name.exe" \
        "$build_dir/Release/$name" \
        "$build_dir/Release/$name.exe" \
        "$build_dir/Debug/$name" \
        "$build_dir/Debug/$name.exe" \
        "$build_dir/RelWithDebInfo/$name" \
        "$build_dir/RelWithDebInfo/$name.exe"; do
        if [[ -f "$candidate" ]]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    echo "error: could not find $name in $build_dir" >&2
    return 1
}

neon_binary="$(find_binary neon)"
validation_binary="$(find_binary EngineValidation)"
cp "$neon_binary" "$package_dir/$(basename "$neon_binary")"
cp "$validation_binary" "$package_dir/$(basename "$validation_binary")"
cp "$root_dir/LICENSE" "$root_dir/README.md" "$package_dir/"
cp -R "$root_dir/docs" "$package_dir/docs"
mkdir -p "$package_dir/neon-editor"
cp "$root_dir/tools/neon-editor/main.py" \
   "$root_dir/tools/neon-editor/editor.py" \
   "$root_dir/tools/neon-editor/test_editor.py" \
   "$root_dir/tools/neon-editor/requirements.txt" \
   "$root_dir/tools/neon-editor/README.md" \
   "$package_dir/neon-editor/"

if [[ "$target" == windows-* ]]; then
    archive="$output_dir/neon-$target.zip"
    rm -f "$archive"
    (cd "$package_dir" && cmake -E tar cf "$archive" --format=zip -- .)
else
    archive="$output_dir/neon-$target.tar.gz"
    rm -f "$archive"
    tar -czf "$archive" -C "$package_dir" .
fi

printf 'Created %s\n' "$archive"
