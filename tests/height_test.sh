#!/usr/bin/env bash
# scripts/set-height.sh must never give an existing world other heights: the server would drop blocks.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
fail() { echo "FAILED: $*" >&2; exit 1; }
state() { find "$root" -type f -exec sha256sum {} + | sort; }

scripts/set-height.sh "$root/new" -64 2032
python3 -I - "$root/new/datapacks/heights" <<'CHECK'
import json, sys
kind = json.load(open(sys.argv[1] + "/data/minecraft/dimension_type/overworld.json"))
assert (kind["min_y"], kind["height"], kind["logical_height"]) == (-64, 2096, 2096), kind
json.load(open(sys.argv[1] + "/pack.mcmeta"))
CHECK
touch "$root/new/level.dat"
# The rules that keep it still reach a world that was made before there were any.
rm -r "$root/new/datapacks/heights/data/replica"
scripts/set-height.sh "$root/new" -64 2032
grep -qx "gamerule random_tick_speed 0" "$root/new/datapacks/heights/data/replica/function/still.mcfunction" || fail "no rules for an existing world"
before=$(state)
scripts/set-height.sh "$root/new" -64 2032
if scripts/set-height.sh "$root/new" -64 448 2> /dev/null; then fail "changed the heights of a world that exists"; fi
[[ $(state) == "$before" ]] || fail "wrote to a world it refused"

# One that was made without this script, like the owner's.
mkdir "$root/old"
touch "$root/old/level.dat"
if scripts/set-height.sh "$root/old" -64 2032 2> /dev/null; then fail "changed a world made with the usual heights"; fi
[[ $(ls "$root/old") == level.dat ]] || fail "wrote to a world it refused"

for wrong in "-60 2032" "-64 2048" "64 64"; do
    # shellcheck disable=SC2086  # two numbers
    if scripts/set-height.sh "$root/wrong" $wrong 2> /dev/null; then fail "accepted $wrong"; fi
done
grep -qE 'heights="-64 2032"' scripts/setup-server.sh && grep -q 'kWorldBottom = -64;' src/real/span.hpp && grep -q 'kWorldTop = 2032;' src/real/span.hpp ||
    fail "the script and the program disagree about the heights of Victoria"
echo PASSED
