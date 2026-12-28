# shellcheck shell=bash
# The four regions of the real Melbourne that meet at Flinders Street Station, in a world as high as the replica's: they
# must arrive whole, a player must land by the station and again after a restart, and nothing may change while they look
# round. With LIFE=1 there is traffic for a while too. Part of scripts/e2e.sh: VICTORIA=1 scripts/e2e.sh

export WORLD=victoria
regions="0,-1 0,0 -1,-1 -1,0"
rules_hold() { # read back from the server itself
    say_to_server "gamerule random_tick_speed"
    say_to_server "gamerule spawn_mobs"
    wait_for "random_tick_speed.*set to:? 0" 10
    wait_for "spawn_mobs.*set to:? false" 10
    grep -oE "Game ?rule .*" "$log" | tail -n 2
}
rules_hold
echo "== Flinders Street and round it"
for region in $regions; do
    build/city explore --around="$region" --reach=0
    REGION=$region build/city verify
done
echo "== once more: nothing is built twice"
again=$(build/city explore --around=0,-1 --reach=0)
[[ -z $again ]] || { echo "built again: $again" >&2; false; }

echo "== a region without a map"
build/city explore --around=3000,3000 --reach=0 2>&1 | tee "build/victoria-$run.txt"
grep -q "stays empty until there is the map tile" "build/victoria-$run.txt"

if [[ -n ${LIFE:-} ]]; then
    echo "== traffic on the streets round the station"
    for area in "-160 -160 -1 -1" "0 -160 95 -1" "-160 0 -1 95" "0 0 95 95"; do say_to_server "forceload add $area"; done
    sleep 5
    build/city live --at "${LIFE_AT:--20,16,-60}" --seconds "${LIFE_SECONDS:-90}" | tee "build/victoria-$run-live.txt"
    driving=$(grep -oE "[0-9]+ vehicles driving" "build/victoria-$run-live.txt" | tail -n 1 | grep -oE "^[0-9]+")
    ((driving >= 10)) || { echo "only $driving vehicles" >&2; false; }
    nothing_moves CHECK_LEFT_VICTORIA
fi

echo "== a player arrives, stays for a minute, and comes back after a restart"
visit() { # label
    scripts/log_in.py $((25565 + run)) Visitor 60 > "build/victoria-$run-player.txt" 2>&1 &
    local visitor=$!
    sleep 40
    say_to_server "tick query"
    wait_for "Average time per tick" 10
    say_to_server "data get entity Visitor Pos"
    wait_for "Visitor has the following entity data" 10
    place=$(grep -oE "Visitor has the following entity data: .*" "$log" | tail -n 1 | sed -E 's/\x1b?\[[0-9;]*m//g' | grep -oE "\[.*\]")
    echo "$1: at $place; $(grep -oE "Average time per tick: [0-9.]+ms" "$log" | tail -n 1); $(grep -oE "P50.*" "$log" | tail -n 1)"
    wait "$visitor"
    tail -n 1 "build/victoria-$run-player.txt"
}
say_to_server "forceload remove all"
say_to_server "whitelist add Visitor"  # on this throwaway server only
wait_for "Added Visitor to the whitelist" 10
visit "first"
first=$place
stop_server
echo "the world takes $(du -sm "$dir/city" | cut -f1) MB"
start_server
rules_hold
visit "after a restart"
[[ -n $first && $first == "$place" ]]
for region in $regions; do
    REGION=$region build/city verify || changed=1
done
[[ -z ${changed:-} ]]
echo PASSED
