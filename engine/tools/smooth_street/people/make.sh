#!/usr/bin/env bash
# Makes the people of the street ready: engine/tools/smooth_street/people/make.sh [WALKS]
#
# The six of the lab are converted as they are. With WALKS, the folder "Neutral" of 100STYLE, eighteen more are made first, see townsfolk.py; that needs Blender with
# MPFB and MakeHuman's packs, as scripts/build-people.sh says. All go below build/smooth-street/people, and whoever is there already is left alone.
set -euo pipefail
cd "$(dirname "$0")/../../../.."
to=$PWD/build/smooth-street/people
convert=build/engine/engine_convert
[[ -x $convert ]] || { echo "build engine_convert first"; exit 1; }
mkdir -p "$to"
if (($# > 0)); then
    WALKS=$(realpath "$1")
    export WALKS PYTHONDONTWRITEBYTECODE=1
    for name in lena ruth amara yuki priya grace zoe lin noor jack omar wei pete sam henry arjun bill hao; do
        [[ -e $to/$name.glb ]] && continue
        blender --background --python-exit-code 1 --python engine/tools/smooth_street/people/townsfolk.py -- "$to" "$name" > "$to/$name.log" 2>&1 || { echo "$name: not made, see $to/$name.log"; continue; }
        grep -a '^MADE' "$to/$name.log"
    done
fi
for from in engine/tools/lab/people/*.glb "$to"/*.glb; do
    [[ -e $from ]] || continue
    shape=$to/$(basename "${from%.glb}").shape
    [[ -e $shape ]] || "$convert" "$from" "$shape" | head -n 1
done
