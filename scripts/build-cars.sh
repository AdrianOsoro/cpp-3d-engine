#!/usr/bin/env bash
# Builds the cars that are our own, from the measures in scripts/cars/, and makes them ready to drive: scripts/build-cars.sh [FOLDER [COLOUR]]
# Then: scripts/lab.sh --cars build/cars. It needs Blender. COLOUR is red,green,blue of linear light, for instance 0.35,0.02,0.02. All are made anew.
set -euo pipefail
cd "$(dirname "$0")/.."
to=${1:-build/cars}
drawn=build/cars-drawn
mkdir -p "$to" "$drawn"
while read -r file name _; do
    [[ -z $file || $file == \#* ]] && continue
    echo "$name: drawing it"
    blender -b --factory-startup -P "scripts/cars/$file.py" -- "$drawn" ${2:+colour=$2} ${WORD:+name=$WORD} < /dev/null > "$drawn/$name.log" 2>&1 || true
    [[ -s $drawn/$file.glb ]] || { echo "$name: not drawn, see $drawn/$name.log"; exit 1; }
    rm -rf "${to:?}/$name"
done < scripts/cars/list.txt
LIST=scripts/cars/list.txt scripts/prepare-cars.sh "$drawn" "$to"
