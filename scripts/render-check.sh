#!/usr/bin/env bash
# Pictures from the fixed cameras of docs/RENDERING.md, and how long the graphics card takes for each pass of each. For before and after a change:
#   scripts/render-check.sh before            into build/render-check/before
#   scripts/render-check.sh after before      the same, and beside each number what it was
#   ONLY=noon scripts/render-check.sh after   one camera: noon sunset alley skyline glass balls
#   CARS=FOLDER scripts/render-check.sh ...   the street of cars as well
# It needs a graphics card, and for the city the regions that scripts/fly.sh makes.
set -euo pipefail
export VK_LOADER_LAYERS_DISABLE='*validation*'  # where Vulkan's checks are installed they would make every picture about a tenth slower
cd "$(dirname "$0")/.."
name=${1:?a name for this set of pictures}
earlier=${2:-}
to=build/render-check/$name
size=1920,1200
mkdir -p "$to"
scripts/get-engine-packages.sh > "$to/build.log" 2>&1
{ cmake --preset release && cmake --build --preset release --parallel "${JOBS:-6}" --target engine_card_look engine_card_clock engine_lab; } >> "$to/build.log" 2>&1 || { tail -n 30 "$to/build.log"; exit 1; }
clock=$PWD/build/engine/libengine_card_clock.so

wanted() { [[ -z ${ONLY:-} || " $ONLY " == *" $1 "* ]]; }
city() {  # name, where the sun stands, eye and what it looks at. It walks, or a resting picture would not be drawn at all
    wanted "$1" || return 0
    NEAR=1 SMOOTH=1 EYE=1 SUN=$2 SDL_VULKAN_LIBRARY=$clock build/engine/engine_card_look build/city-regions "$size,1,3000" "$3" "$to/$1.png" > "$to/$1.log" 2>&1
    WALK=400 NEAR=1 SMOOTH=1 EYE=1 SUN=$2 SDL_VULKAN_LIBRARY=$clock build/engine/engine_card_look build/city-regions "$size,1,3000" "$3" "$to/walked.png" > "$to/$1.times" 2>&1
}
lab() {  # name, scene, and more for the lab
    wanted "$1" || return 0
    SDL_VULKAN_LIBRARY=$clock build/engine/engine_lab --scene "$2" --larger 3 --steps 400 --picture "$to/$1.ppm" "${@:3}" < /dev/null > "$to/$1.times" 2>&1
}

if compgen -G "build/city-regions/*.vox" > /dev/null; then
    city noon -0.25,0.9,-0.36 24,13.7,-36,-40,13,10
    city sunset -0.93,0.16,-0.3 24,13.7,-36,-140,16,20
    city alley -0.25,0.9,-0.36 -48,13.7,-168,-49,14,-230
    city skyline -0.5,0.6,-0.6 170,58,215,20,24,-60
    city glass -0.5,0.6,-0.6 41,13.7,-35.5,52,14,-48
else
    echo "no city in build/city-regions: only the scenes without blocks" >&2
fi
lab balls "Material balls"
[[ -z ${CARS:-} ]] || lab cars "Real cars" --cars "$CARS"
python3 scripts/render_times.py "$to" ${earlier:+"build/render-check/$earlier"}
