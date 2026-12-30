#!/usr/bin/env bash
# Draws the five views that step E of engine/ROADMAP.md is judged by, always from the same places, at 1920 x 1080, into the folder build/five-views.
# Then it walks through each and says how long a picture took: the card has 16.67 ms. It needs a graphics card, and the regions that scripts/fly.sh makes.
set -euo pipefail
cd "$(dirname "$0")/.."
regions=build/city-regions
to=build/five-views
if ! compgen -G "$regions/*.vox" > /dev/null; then
    echo "There is no map in $regions. Run scripts/fly.sh once: it makes it." >&2
    exit 1
fi
scripts/get-engine-packages.sh
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
cmake --build --preset release --target engine_card_look
mkdir -p "$to"

export NEAR=1 SMOOTH=1 EYE=1  # all that the light can do
walking=$(mktemp build/five-views-walking-XXXXXX.png)
trap 'rm -f "$walking"' EXIT

# Name, where the sun shines from (nothing: in the afternoon), then the eye and what it looks at.
view() {
    local name=$1 sun=$2 place=$3
    env ${sun:+SUN="$sun"} build/engine/engine_card_look "$regions" 1920,1080,1,3000 "$place" "$to/$name.png" > /dev/null
    echo "$name, walking: $(env ${sun:+SUN="$sun"} WALK=300 build/engine/engine_card_look "$regions" 1920,1080,1,3000 "$place" "$walking" | sed -n 's/^.*\.png *//p')"
}
view 1-river-by-day "" 170,58,215,20,24,-60
view 2-under-the-bridge "" 60,5,150,170,9,120
view 3-inside-a-hall "" 41,10,64,56,9,76
view 4-street-by-day "" 24,11,-20,22,16,-120
view 5-river-at-dusk -0.8,0.03,0.4 110,20,190,40,14,60
echo "The pictures are in $to."
