#!/usr/bin/env bash
# Makes the people of the lab anew: scripts/build-people.sh WALKS [FOLDER]
#
# WALKS: the folder "Neutral" of the recordings 100STYLE (https://www.ianxmason.com/100style/). FOLDER: where the .glb go; otherwise into the lab itself.
# Needs Blender with the add-on MPFB and MakeHuman's asset packs (https://static.makehumancommunity.org/mpfb.html). Who they are: scripts/people/folk.py.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ $# -lt 1 ] || [ ! -f "$1/Neutral_FW.bvh" ]; then
    sed -n '2,5s/^# \{0,1\}//p' "$0" >&2
    exit 2
fi
WALKS=$(realpath "$1")
export WALKS PYTHONDONTWRITEBYTECODE=1
folder=${2:-engine/tools/lab/people}
mkdir -p "$folder"
log=$(mktemp)
if ! blender --background --python-exit-code 1 --python scripts/people/people.py -- "$folder" > "$log" 2>&1; then
    tail -n 20 "$log" >&2
    exit 1
fi
grep -a '^MADE' "$log"
