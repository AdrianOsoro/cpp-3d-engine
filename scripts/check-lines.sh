#!/usr/bin/env bash
# Builds and runs the test of the debug lines alone, which takes a few seconds.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
g++ -std=c++23 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -fsanitize=address,undefined -g -I. engine/tests/debug_lines_test.cpp -o build/debug_lines_test
build/debug_lines_test
