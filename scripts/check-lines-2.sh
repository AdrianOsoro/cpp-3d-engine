#!/usr/bin/env bash
# Builds the picture test of the debug lines and runs it. The first time takes a minute or two, after that some seconds.
set -euo pipefail
cd "$(dirname "$0")/.."
scripts/get-engine-packages.sh > /dev/null
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
cmake --build --preset release --parallel 8 --target engine_debug_picture_test > build/lines.log 2>&1 || {
    grep -E -A6 'error' build/lines.log | grep -v '^cd ' | head -30
    exit 1
}
build/engine/engine_debug_picture_test build/first-line.png
echo "The picture: build/first-line.png"
