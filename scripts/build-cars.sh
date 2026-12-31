#!/usr/bin/env bash
# Builds the cars that are our own, from the measures in scripts/cars/, and makes them ready to drive: scripts/build-cars.sh [FOLDER [COLOUR]]
# Then: scripts/lab.sh --cars build/cars. It needs Blender. COLOUR is red,green,blue of linear light, for instance 0.35,0.02,0.02. All are made anew,
# or with ONLY=sedan_8 that one. SIGNS=FOLDER puts the names and emblems on them that you keep there for yourself, see scripts/cars/signs.py.
# FLAKES=0..1 puts that much flakes of metal into the paint.
set -euo pipefail
cd "$(dirname "$0")/.."
to=${1:-build/cars}
drawn=build/cars-drawn
mkdir -p "$to" "$drawn"
mapfile -t cars < <(awk -v only="${ONLY:-}" 'NF && !/^#/ && (only == "" || $2 == only)' scripts/cars/list.txt)
: > "$drawn/list.txt"
[[ ${#cars[@]} -gt 0 ]] || { echo "no car is called ${ONLY:-}, see scripts/cars/list.txt"; exit 1; }
for car in "${cars[@]}"; do
    read -r file name rest <<< "$car"
    echo "$name: drawing it"
    rm -f "$drawn/$file.glb"  # or that of last time would pass for this one, if it cannot be drawn
    blender -b --factory-startup -P "scripts/cars/$file.py" -- "$drawn" ${2:+colour=$2} ${FLAKES:+flakes=$FLAKES} ${SIGNS:+signs=$SIGNS} < /dev/null > "$drawn/$name.log" 2>&1 || true
    [[ -s $drawn/$file.glb ]] || { echo "$name: not drawn, see $drawn/$name.log"; exit 1; }
    long=$(awk '/^metres long:/ {print $3}' "$drawn/$name.log")  # it is drawn in true metres, so it is to keep its size
    echo "$file $name $long $rest" >> "$drawn/list.txt"
    rm -rf "${to:?}/$name"
done
LIST=$drawn/list.txt scripts/prepare-cars.sh "$drawn" "$to"
