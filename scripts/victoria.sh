# shellcheck shell=bash
# The four regions of the real Melbourne that meet at Flinders Street Station, in a world as high as the replica's: they
# must arrive whole, a player must land by the station and again after a restart, and nothing may change while they look
# round. With LIFE=1 there are traffic and people for a while too. Part of scripts/e2e.sh: VICTORIA=1 scripts/e2e.sh

export WORLD=victoria
regions=${VICTORIA_REGIONS:-0,-1 0,0 -1,-1 -1,0}
rules_hold() { # read back from the server itself
    say_to_server "gamerule random_tick_speed"
    say_to_server "gamerule spawn_mobs"
    wait_for "random_tick_speed.*set to:? 0" 10
    wait_for "spawn_mobs.*set to:? false" 10
    grep -oE "Game ?rule .*" "$log" | tail -n 2
}
rules_hold

echo "== a player who comes before there is any ground"
say_to_server "whitelist add Early"  # on this throwaway server only
wait_for "Added Early to the whitelist" 10
scripts/log_in.py $((25565 + run)) Early 150 > "build/victoria-$run-early.txt" 2>&1 &
early=$!
wait_for "Early\[.*logged in with entity id" 30
sleep 2
say_to_server "data get entity Early abilities.flying"
wait_for "Early has the following entity data: 1b" 10
echo "they float"

echo "== Flinders Street and round it"
for region in $regions; do
    build/city explore --around="$region" --reach=0
    REGION=$region build/city verify | tee "build/victoria-$run-signs.txt"
    grep -q " 0 signs are blank" "build/victoria-$run-signs.txt"
    if [[ -n $early ]]; then
        say_to_server "data get entity Early Pos"
        wait_for "Early has the following entity data: \\[.*11\\.5" 10
        echo "and are taken to the station when it is there"
        wait "$early"
        early=
    fi
done
echo "== once more: nothing is built twice"
again=$(build/city explore --around=0,-1 --reach=0)
[[ -z $again ]] || { echo "built again: $again" >&2; false; }

echo "== a region without a map"
build/city explore --around=3000,3000 --reach=0 2>&1 | tee "build/victoria-$run.txt"
grep -q "stays empty until there is the map tile" "build/victoria-$run.txt"

if [[ -n ${LIFE:-} ]]; then
    echo "== traffic and people on the streets round the station"
    for area in "-160 -160 -1 -1" "0 -160 95 -1" "-160 0 -1 95" "0 0 95 95"; do say_to_server "forceload add $area"; done
    sleep 5
    build/city live --at "${LIFE_AT:--20,16,-60}" --seconds "${LIFE_SECONDS:-90}" | tee "build/victoria-$run-live.txt"
    driving=$(grep -oE "[0-9]+ vehicles driving" "build/victoria-$run-live.txt" | tail -n 1 | grep -oE "^[0-9]+")
    ((driving >= 10)) || { echo "only $driving vehicles" >&2; false; }
    walking=$(grep -oE "[0-9]+ people walking by" "build/victoria-$run-live.txt" | tail -n 1 | grep -oE "^[0-9]+")
    ((walking >= 60)) || { echo "only $walking people" >&2; false; }
    nothing_moves CHECK_LEFT_VICTORIA
fi

echo "== a player arrives, stays for a minute, and comes back after a restart"
visit() { # label
    scripts/log_in.py $((25565 + run)) Visitor 60 > "build/victoria-$run-player.txt" 2>&1 &
    local visitor=$! traffic=
    if [[ -n ${LIFE:-} ]]; then
        sleep 3
        build/city live --seconds 50 > "build/victoria-$run-visit.txt" 2>&1 &  # round the player
        traffic=$!
        sleep 27
    else
        sleep 40
    fi
    say_to_server "tick query"
    wait_for "Average time per tick" 10
    say_to_server "data get entity Visitor Pos"
    wait_for "Visitor has the following entity data" 10
    place=$(grep -oE "Visitor has the following entity data: .*" "$log" | tail -n 1 | sed -E 's/\x1b?\[[0-9;]*m//g' | grep -oE "\[.*\]")
    echo "$1: at $place; $(grep -oE "Average time per tick: [0-9.]+ms" "$log" | tail -n 1); $(grep -oE "P50.*" "$log" | tail -n 1)"
    wait "$visitor"
    tail -n 2 "build/victoria-$run-player.txt"
    if [[ -n $traffic ]]; then
        wait "$traffic"
        grep -E "vehicles driving|ticks a second" "build/victoria-$run-visit.txt" | tail -n 2
        nothing_moves "CHECK_LEFT_VISIT_${1// /_}"
    fi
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

echo "== flying through the tram wires"
wire=${VICTORIA_WIRE:-}
if [[ -n $wire ]]; then
    scripts/log_in.py $((25565 + run)) Visitor 30 > /dev/null 2>&1 &
    visitor=$!
    sleep 10
    for step in 1 2 3; do
        for at in $wire; do
            say_to_server "tp Visitor ${at//,/ }"
            # Something falls through the wire as well, which the server certainly sees touching it.
            say_to_server "summon minecraft:armor_stand ${at//,/ } {Tags:[wire_check]}"
            sleep 1
        done
    done
    say_to_server "execute if entity @e[tag=wire_check] run say CHECK_FELL"
    wait_for "\\[Server\\] CHECK_FELL" 10
    say_to_server "kill @e[tag=wire_check]"
    wait "$visitor"
    REGION=0,-1 build/city verify
fi

echo "== our own people and animals still come, and they change nothing"
say_to_server "forceload add -80 -140 90 20"  # they go round in circles up to 67 blocks wide
sleep 5
build/test_life 11,8,-60 20
say_to_server "forceload remove all"
REGION=0,-1 build/city verify
echo PASSED
