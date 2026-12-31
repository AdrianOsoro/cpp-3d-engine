#!/usr/bin/env bash
# Builds the cars that are our own, from the measures in scripts/cars/, and makes them ready to drive: scripts/build-cars.sh [FOLDER [COLOUR]]
# Then: scripts/lab.sh --cars build/cars. It needs Blender. COLOUR is red,green,blue of linear light, for instance 0.35,0.02,0.02. All are made anew,
# or with ONLY=sedan_8 that one. SIGNS=FOLDER puts the names and emblems on them that you keep there for yourself, see scripts/cars/signs.py.
set -euo pipefail
cd "$(dirname "$0")/.."
to=${1:-build/cars}
drawn=build/cars-drawn
mkdir -p "$to" "$drawn"
awk -v only="${ONLY:-}" 'NF && !/^#/ && (only == "" || $2 == only)' scripts/cars/list.txt > "$drawn/list.txt"
[[ -s $drawn/list.txt ]] || { echo "no car is called ${ONLY:-}, see scripts/cars/list.txt"; exit 1; }
while read -r file name _; do
    echo "$name: drawing it"
    rm -f "$drawn/$file.glb"  # or that of last time would pass for this one, if it cannot be drawn
    blender -b --factory-startup -P "scripts/cars/$file.py" -- "$drawn" ${2:+colour=$2} ${SIGNS:+signs=$SIGNS} < /dev/null > "$drawn/$name.log" 2>&1 || true
    [[ -s $drawn/$file.glb ]] || { echo "$name: not drawn, see $drawn/$name.log"; exit 1; }
    rm -rf "${to:?}/$name"
done < "$drawn/list.txt"
LIST=$drawn/list.txt scripts/prepare-cars.sh "$drawn" "$to"
