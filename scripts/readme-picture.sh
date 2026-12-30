#!/usr/bin/env bash
# Takes the README's picture again, docs/melbourne.png, always from the same place, so that it shows what the engine can do now. For whenever the
# graphics have changed. Look at it before committing it. It needs a graphics card, and the regions that scripts/fly.sh makes from the map.
set -euo pipefail
cd "$(dirname "$0")/.."
regions=build/city-regions
picture=docs/melbourne.png
if ! compgen -G "$regions/*.vox" > /dev/null; then
    echo "There is no map in $regions. Run scripts/fly.sh once: it makes it." >&2
    exit 1
fi
scripts/get-engine-packages.sh
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
cmake --build --preset release --target engine_card_look
new=$(mktemp build/readme-picture-XXXXXX.png)
trap 'rm -f "$new"' EXIT
# 1280 x 720 with 4 samples, seen 3 km far: over the river, along the bridge into the city.
build/engine/engine_card_look "$regions" 1280,720,4,3000 170,58,215,20,24,-60 "$new"
[[ -s $new ]] || { echo "No picture was made." >&2; exit 1; }
chmod 644 "$new"
mv "$new" "$picture"
echo "$picture is new. Look at it, then commit it."
