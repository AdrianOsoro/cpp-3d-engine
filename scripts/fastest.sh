#!/usr/bin/env bash
# The fastest programs this source can give: builds them once so that they write down what they do, plays a fixed set of scenes with them, and builds
# them anew with what was learnt and with everything linked as one. Results are the same to the last bit; at the end that is looked at.
#   scripts/fastest.sh                    build/fastest, for this computer
#   scripts/fastest.sh ship               build/ship, for any PC since about 2013, to be given to others
#   scripts/fastest.sh fastest --again    with what was learnt the last time. It stays good enough while the code changes a little
# Needs a graphics card and the regions that scripts/fly.sh makes. JOBS: so many files are compiled at once (3). What was learnt lies in
# build/profile and not in the repository: it belongs to one version of the code and of GCC.
set -euo pipefail
cd "$(dirname "$0")/.."
which=${1:-fastest}
[[ $which == fastest || $which == ship ]] || { echo "fastest or ship, not $which" >&2; exit 2; }
regions=$PWD/build/city-regions
[[ -f $regions/0_-1.vox ]] || { echo "first: scripts/fly.sh, which makes the regions" >&2; exit 2; }
export SDL_HIDAPI_LIBUSB=0 SDL_JOYSTICK_HIDAPI=0
programs=(engine_play engine_lab engine_convert engine_renderer_bench engine_things_bench engine_fingerprint engine_rigid_scenes_test)
build() {  # preset, more words for configuring
    cmake --preset "$1" "${@:2}" > "build/$1.log" || { cat "build/$1.log"; exit 1; }
    nice cmake --build --preset "$1" --parallel "${JOBS:-3}" --target "${programs[@]}"
}
mkdir -p build/played
ends() { "build/$1/engine/engine_fingerprint" "$regions"/{0_-1,1_0}.vox && "build/$1/engine/engine_rigid_scenes_test"; }

if [[ ${2:-} != --again ]]; then
    build watched
    rm -rf build/profile
    bin=$PWD/build/watched/engine
    out=$PWD/build/played
    quietly() { "$@" > "$out/last.txt" 2>&1 < /dev/null || { cat "$out/last.txt"; echo "failed: $*" >&2; exit 1; }; }
    echo "playing: the city"
    quietly "$bin/engine_play" "$regions" --creatures 200 --test 20,1280,720 "$out/city.png"
    quietly "$bin/engine_play" "$regions" --creatures 2000 --smooth time --test 10,1280,720 "$out/crowd.png"
    echo "playing: the lab"
    while read -r scene steps; do
        quietly "$bin/engine_lab" --scene "${scene//_/ }" --steps "$steps" --picture "$out/lab.ppm"
    done <<'SCENES'
Cars 300
Cloth_and_jelly 420
Crossing 600
Explosions 300
Falling_boxes 600
Falling_people 420
Guards 600
Joints 300
Lake_without_cells 200
Many_lamps 120
Material_balls 2
People_with_bones 300
Square_from_a_text 325
Street_after_rain 60
Timber_tower 565
Zones 300
SCENES
    # engine_convert is not played: the models in the repository are small, and what was learnt from those made a big car take 15 % longer.
    echo "playing: many things"
    quietly "$bin/engine_renderer_bench" 10000
    quietly "$bin/engine_things_bench"
    ends watched > "$out/watched.txt"
    date +%s%N > build/profile/when
fi
[[ -f build/profile/when ]] || { echo "nothing was learnt yet: leave out --again" >&2; exit 2; }

if [[ -f build/$which/build.ninja ]] && ! cmp -s build/profile/when "build/$which/learnt"; then
    cmake --build "build/$which" --target clean  # Ninja does not see that the compiler now knows more
fi
build "$which" -DPROFILE=use
cp build/profile/when "build/$which/learnt"
ends "$which" > "build/played/$which.txt"
[[ ! -f build/played/watched.txt ]] || diff build/played/watched.txt "build/played/$which.txt" || { echo "the results are not the same" >&2; exit 1; }
cat "build/played/$which.txt"
echo "done: build/$which/engine/engine_play build/city-regions"
