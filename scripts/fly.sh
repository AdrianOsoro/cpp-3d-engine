#!/usr/bin/env bash
# Walk and fly through the middle of Melbourne in our own engine: builds it, makes the regions from the map once, and starts it.
# Everything after the name goes to engine_play, for instance: scripts/fly.sh --view 1000
set -euo pipefail
cd "$(dirname "$0")/.."
regions=build/city-regions
if [[ -f build/city/0_-1.vox && ! -L build/city && ! -e $regions && ! -L $regions ]]; then
    # They lay where the program `city` is built. The link stays for whoever still looks there, until that program takes its place.
    mv -T build/city "$regions" && ln -s city-regions build/city
fi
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
for z in 0 -1 -2 -3 -4 1; do  # 3 km by 3 km: the whole centre of the city, up to the universities in the north
    for x in 0 -1 -2 -3 1 2; do
        [[ -f $regions/${x}_$z.vox ]] || missing+=("$x,$z")
    done
done
((${#missing[@]} == 0)) || targets+=(engine_export)
cmake --build --preset release --parallel 8 --target "${targets[@]}"  # more at once could fill the memory
if ((${#missing[@]} > 0)); then
    echo "Making ${#missing[@]} regions of 512 m from the map. This happens only once and takes a few minutes."
    build/engine/engine_export data/tiles "$regions" "${missing[@]}"
fi
echo "Mouse: look round. W A S D: walk. Space: jump. Left Ctrl: crouch. Shift: run. F: fly and back (then Space: up, Ctrl: down). Left button: take away. Right button: put down, open a door. Wheel or 1 to 9: choose. F3: numbers. F4: fewer pixels. F11: full screen. Esc: menu."
exec build/engine/engine_play "$regions" "$@"
