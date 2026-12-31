#!/usr/bin/env bash
# Makes models of cars ready to drive in the lab: scripts/prepare-cars.sh [FOLDER_WITH_GLB [FOLDER_FOR_READY_ONES]]
# Then: scripts/lab.sh --cars ~/Models/ready --scene "Real cars". It needs Blender. What is ready already is left alone; delete its folder to make it anew.
set -euo pipefail
cd "$(dirname "$0")/.."
from=${1:-$HOME/Models/cars}
to=${2:-$HOME/Models/ready}
convert=$PWD/build/engine/engine_convert
[[ -x $convert ]] || { echo "build it first: scripts/lab.sh"; exit 1; }

prepare() {  # FILE NAME LENGTH MASS FRONT [TRIANGLES_NEAR]
    local out=$to/$2 log=$to/$2.log
    rm -rf "$out.new"
    blender -b --factory-startup -P scripts/prepare_car.py -- "$from/$1.glb" "$out.new" "$3" "front=$5" ${6:+"near=$6"} < /dev/null > "$log" 2>&1
    if [[ ! -s $out.new/wheel_3_far.glb ]]; then
        echo "$2: not ready, see $log"
        return 1
    fi
    for part in "$out.new"/*.glb; do
        "$convert" "$part" "${part%.glb}.shape" >> "$log" 2>&1
        rm "$part"
    done
    echo "mass $4" >> "$out.new/car.txt"
    mv "$out.new" "$out"
    echo "$2: ready"
}

mkdir -p "$to"
failed=0
while read -r file name length mass front near; do
    if [[ -z $file || $file == \#* || ! -f $from/$file.glb || -d $to/$name ]]; then
        continue
    fi
    while (($(jobs -rp | wc -l) >= 3)); do  # each may take two gigabytes
        wait -n || failed=1
    done
    prepare "$file" "$name" "$length" "$mass" "$front" "$near" &
done < "${LIST:-scripts/cars.txt}"
while (($(jobs -rp | wc -l) > 0)); do
    wait -n || failed=1
done
exit $failed
