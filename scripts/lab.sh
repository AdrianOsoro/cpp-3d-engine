#!/usr/bin/env bash
# The engine's lab: small worlds that each show one thing. Builds it, without any map or city, and starts it.
# Everything after the name goes to engine_lab, for instance: scripts/lab.sh --scene "Falling boxes"
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
scripts/get-engine-packages.sh
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
if grep "engine: no window" build/configure.log; then
    exit 1
fi
cmake --build --preset release --parallel 8 --target engine_lab  # more at once could fill the memory
exec build/engine/engine_lab "$@"
