#!/usr/bin/env bash
# Walk and fly through the middle of Melbourne in our own engine: builds it, makes the regions from the map once, and starts it.
# Everything after the name goes to engine_play, for instance: scripts/fly.sh --view 1000
set -euo pipefail
cd "$(dirname "$0")/.."
regions=build/regions
if [[ ! -x build/engine/engine_play ]]; then
    echo "The first time this builds everything, which takes about five minutes. After that it starts within seconds."
fi
mkdir -p build
scripts/get-engine-packages.sh
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
if grep -q "engine: no window" build/configure.log; then
    grep "engine: no window" build/configure.log
    exit 1
fi
targets=(engine_play)
missing=()
for region in 0,0 0,-1 -1,0 -1,-1; do
    [[ -f $regions/${region/,/_}.vox ]] || missing+=("$region")
done
((${#missing[@]} == 0)) || targets+=(engine_export)
cmake --build --preset release --parallel 8 --target "${targets[@]}"  # more at once could fill the memory
if ((${#missing[@]} > 0)); then
    echo "Making ${#missing[@]} regions of 512 m from the map. This happens only once."
    build/engine/engine_export data/tiles "$regions" "${missing[@]}"
fi
echo "Mouse: look round. W A S D: walk. Space: jump. Left Ctrl: crouch. Shift: run. F: fly and back (then Space: up, Ctrl: down). F3: numbers. F11: full screen. Esc: free the mouse, once more: quit."
exec build/engine/engine_play "$regions" "$@"
