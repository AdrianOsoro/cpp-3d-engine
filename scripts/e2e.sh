#!/usr/bin/env bash
# Checks the bridge against a real, throwaway Paper server in build/, on its own ports, so a server you
# are playing on is not disturbed. Run scripts/setup-server.sh and build both CMake presets first.
#   BLOCKS_PER_TICK=20000 scripts/e2e.sh    tries another placing speed
#   CITY=1 scripts/e2e.sh                   also builds the whole city and reads it back
#   LIFE=1 scripts/e2e.sh                   also fills the server with moving things and a living city
#   EXPLORE=2,0 scripts/e2e.sh               also builds that region the way exploring does, and reads it back
#   CRASH=1 scripts/e2e.sh                  also kills the server at bad moments and checks what is left (scripts/crash.sh)
#   SOAK=20 scripts/e2e.sh                  also lets a player travel for that many minutes (scripts/soak.sh)
#   HEIGHTS=-64,448,0 scripts/e2e.sh        also measures what a world of these heights costs (scripts/heights.sh)
#   VICTORIA=1 scripts/e2e.sh               only builds real Melbourne round Flinders Street Station and walks in;
#                                           with LIFE=1 also lets cars drive there
#   COSTS="0,-1 28,-2" scripts/e2e.sh       only measures what regions of the real Victoria cost (scripts/costs.sh)
#   PLUGIN=old.jar scripts/e2e.sh           tries another version of the plugin
#   CROWD=1 scripts/e2e.sh                  measures how many people a city street and the capital's market can hold
#   RUN=2 scripts/e2e.sh                    uses other ports and files, so two runs can go side by side
set -euo pipefail
cd "$(dirname "$0")/.."

grep -qx 'eula=true' server/eula.txt 2>/dev/null || {
    echo "Read https://aka.ms/MinecraftEULA and, if you accept it, put eula=true in server/eula.txt" >&2
    exit 1
}
run=${RUN:-1}
export MC_BRIDGE_PORT=$((4711 + run)) MC_LIFE_PORT=$((5711 + run))
set_block=${SET_BLOCK:-build-debug/set_block}   # with sanitizers
test_shape=build/test_shape
dir=build/e2e-server-$run
log=$dir/console.txt
pid=

rm -rf "$dir"
mkdir -p "$dir/plugins/McWorldBridge"
for shared in paper-26.3-278.jar libraries versions cache; do
    ln -s "$PWD/server/$shared" "$dir/$shared"
done
cp server/eula.txt "$dir/"
cp "${PLUGIN:-plugin/build/libs/mc-world-bridge-0.2.0.jar}" "$dir/plugins/mc-world-bridge.jar"
sed -e "s/^port: .*/port: $MC_BRIDGE_PORT/" -e "s/^life-port: .*/life-port: $MC_LIFE_PORT/" \
    -e "s/^blocks-per-tick: .*/blocks-per-tick: ${BLOCKS_PER_TICK:-$(sed -n 's/^blocks-per-tick: //p' plugin/src/main/resources/config.yml)}/" \
    plugin/src/main/resources/config.yml > "$dir/plugins/McWorldBridge/config.yml"
BLUEMAP_PORT=$((8100 + run)) scripts/get-plugins.sh "$dir/plugins"
echo server-port=$((25565 + run)) > "$dir/server.properties"
scripts/set-properties.sh "$dir/server.properties"
echo online-mode=false >> "$dir/server.properties"  # for the pretend player

if [[ -n ${VICTORIA:-}${COSTS:-} || ${WORLD:-} == victoria ]]; then HEIGHTS="-64,2032,0"; fi  # as scripts/setup-server.sh makes that world
if [[ -n ${HEIGHTS:-} ]]; then
    IFS=, read -r height_bottom height_top height_higher <<< "$HEIGHTS"
    scripts/set-height.sh "$dir/city" "$height_bottom" "$height_top"
fi

if [[ -n ${LIFE:-} ]]; then
    # Without players nothing would think: Paper only lets mobs near a player find their way.
    printf 'world-settings:\n  default:\n    entity-activation-range:\n      animals: 0\n      monsters: 0\n      raiders: 0\n      misc: 0\n      water: 0\n      villagers: 0\n      flying-monsters: 0\n' > "$dir/spigot.yml"
fi

start_server() {
    : > "$log"
    coproc SERVER { cd "$dir" && exec java -Xms1G -Xmx3G -jar paper-26.3-278.jar --nogui >> console.txt 2>&1; }
    pid=$SERVER_PID
    exec {console}>&"${SERVER[1]}"
    wait_for 'Done \(' 120
}

stop_server() {
    [[ -n $pid ]] || return 0
    kill -0 "$pid" 2>/dev/null && say_to_server stop
    wait "$pid" 2>/dev/null || true
    pid=
}

finish() {
    local status=$?
    stop_server
    if ((status != 0)); then
        echo "FAILED. Server log:" >&2
        tail -n 40 "$log" >&2
    fi
}
trap finish EXIT

say_to_server() { echo "$1" >&"$console"; }

wait_for() { # pattern, seconds
    for ((i = 0; i < $2 * 5; i++)); do
        # The server colours numbers in some answers. Not grep -q: it would stop sed halfway, and pipefail calls that a failure.
        sed 's/\x1b\[[0-9;]*m//g' "$log" | grep -E "$1" > /dev/null && return 0
        kill -0 "$pid" 2>/dev/null || return 1
        sleep 0.2
    done
    echo "never saw: $1" >&2
    return 1
}

expect_block() { # x y z, block, unique label
    say_to_server "execute if block $1 $2 run say $3"
    wait_for "\\[Server\\] $3" 10  # the server's own words, not an echo of our command
    echo "server confirms: $2 at $1"
}

refused() { # expected code, then set_block arguments
    local code=$1 output
    shift
    output=$("$set_block" "$@" 2>&1) && { echo "not refused: $*" >&2; return 1; }
    echo "$output"
    [[ $output == *"(error $code)"* ]]
}

echo "== one block, and refusals"
start_server
say_to_server 'forceload add 0 0'  # the console can only look at loaded chunks
"$set_block" 0 70 0 minecraft:gold_block
expect_block "0 70 0" minecraft:gold_block CHECK_GOLD
refused 4 0 70 0 minecraft:not_a_block
refused 8 0 5000 0 minecraft:stone
"$set_block" 100000 70 -100000 minecraft:stone  # far from anything loaded

echo "== after both programs restart"
stop_server
start_server
expect_block "0 70 0" minecraft:gold_block CHECK_SAVED
"$set_block" 0 70 0 minecraft:diamond_block
expect_block "0 70 0" minecraft:diamond_block CHECK_DIAMOND

echo "== a client that dies halfway, then a complete build"
timeout --signal=KILL 0.6 "$test_shape" > /dev/null || true
"$test_shape" --verify
echo "== the same again, on a warmed-up server"
"$test_shape" --verify

if [[ -n ${CITY:-} ]]; then
    echo "== the whole city"
    build/city build --verify
fi

nothing_moves() { # unique label; asks both the plugin and the server
    build/test_life --left
    sleep 1
    say_to_server "execute unless entity @e[tag=mc_world_life] run say $1"
    wait_for "\\[Server\\] $1" 10
    echo "server confirms: nothing that moves is left"
}

if [[ -n ${LIFE:-} && -z ${VICTORIA:-} ]]; then
    echo "== hundreds of moving things"
    say_to_server 'forceload add -80 -80 80 80'
    sleep 3
    build/test_life 0,90,0 20
    nothing_moves CHECK_LEFT_1
    echo "== a client that dies with everything on the road"
    timeout --signal=KILL 5 build/test_life 0,90,0 20 || true
    sleep 1
    nothing_moves CHECK_LEFT_2

    echo "== a living city"
    REGION=${LIFE_REGION:-2,0} build/city build
    # shellcheck disable=SC2086 # two corners, four numbers
    for area in ${LIFE_AREAS:-"1160,104,1399,343"}; do say_to_server "forceload add ${area//,/ }"; done
    sleep 5
    build/city live --at "${LIFE_AT:-1270,120,215}" --seconds "${LIFE_SECONDS:-60}"
    nothing_moves CHECK_LEFT_3

    echo "== life round a real player, while new regions are built on the other connection"
    say_to_server 'forceload remove all'
    say_to_server "whitelist add Resident"  # on this throwaway server only
    wait_for "Added Resident to the whitelist" 10
    scripts/log_in.py $((25565 + run)) Resident 80 &
    resident=$!
    wait_for "Resident\[.*logged in with entity id" 30
    say_to_server "tp Resident ${LIFE_STREET:-1290 109 262}"
    wait_for "Teleported Resident" 10
    build/city explore Resident --most=2 &
    explorer=$!
    build/city live --seconds 60
    nothing_moves CHECK_LEFT_4
    wait "$resident"
    wait "$explorer"
fi

if [[ -n ${CROWD:-} ]]; then
    REGION=2,0 build/city build
    REGION=0,0 build/city build
    say_to_server "whitelist add Resident"  # on this throwaway server only
    wait_for "Added Resident to the whitelist" 10
    scripts/log_in.py $((25565 + run)) Resident 900 &
    resident=$!
    wait_for "Resident\\[.*logged in with entity id" 30
    crowd() { # what, place, people near, seconds
        echo "== $1, up to $3 people; load of the machine: $(cut -d" " -f1-3 /proc/loadavg)"
        say_to_server "tp Resident $2"
        sleep 5
        sed -E "s/^people_near .*/people_near $3/; s/^people_all .*/people_all 1500/" config/life.txt > "$dir/life.txt"
        sed -i "s/^crowding .*/crowding ${5:-100}/; s/^people_in_squares .*/people_in_squares 60/" "$dir/life.txt"
        build/city live --seconds 20 --limits "$dir/life.txt" > /dev/null  # to warm up
        # Processor time of the server's own thread: unlike the length of a tick it does not depend on what else the machine does.
        local thread before
        thread=$(grep -lx "Server thread" /proc/"$pid"/task/*/comm | head -n 1)
        build/city live --seconds "$4" --limits "$dir/life.txt" > "$dir/live.txt" &
        local live=$!
        sleep 20  # until everyone has come
        before=$(thread_time "$thread")
        sleep 30
        awk -v used=$(($(thread_time "$thread") - before)) 'BEGIN { printf "server thread: %.1f ms of processor time for each of 600 ticks\n", used * 10 / 600 }'
        wait "$live"
        tail -n 3 "$dir/live.txt"
    }
    thread_time() { sed 's/.*) //' "${1%comm}stat" | awk '{print $12 + $13}'; }  # hundredths of a second
    crowd "a city street" "1290 109 262" 260 60
    crowd "the capital's market" "240 ${MARKET_Y:-90} 322" 260 60
    crowd "a city street" "1290 109 262" 0 60
    crowd "a city street" "1290 109 262" 500 60 200
    crowd "a city street" "1290 109 262" 1000 60 400
    nothing_moves CHECK_LEFT_5
    kill "$resident" 2>/dev/null || true
fi

if [[ -n ${EXPLORE:-} ]]; then
    echo "== the read-back notices that nothing is there yet"
    REGION=$EXPLORE build/city verify && { echo "an empty region passed" >&2; exit 1; }

    echo "== new regions, then nothing left to do the second time"
    build/city explore --around="$EXPLORE" --reach=0
    [[ $(build/city explore --around="$EXPLORE" --reach=0) == "" ]]
    REGION=$EXPLORE build/city build --verify
    [[ $(build/city explore --around="$EXPLORE" --reach=0) == "" ]]

    echo "== signs, banners and books say the same after a restart"
    say_to_server "save-all"
    stop_server
    start_server
    REGION=$EXPLORE build/city verify

    echo "== logging in leads to the newest build, also after a restart"
    arrive() { # name
        scripts/log_in.py $((25565 + run)) "$1" &
        local player=$!
        wait_for "$1\[.*logged in with entity id" 30 || return 1
        # Leave from somewhere far away, so that only the bridge can bring the player back.
        say_to_server "tp $1 5000 200 5000"
        wait_for "Teleported $1 to 5000" 10 || return 1
        wait "$player"
        grep -oE "$1\[.*logged in with entity id.*" "$log" | tail -n 1 | sed -E 's/.* at \(//; s/\)$//'
    }
    say_to_server "whitelist add Newcomer"  # on this throwaway server only
    wait_for "Added Newcomer to the whitelist" 10
    first=$(arrive Newcomer)
    say_to_server "save-all"
    stop_server
    start_server
    again=$(arrive Newcomer)
    echo "arrived at $first, after a restart at $again"
    [[ -n $first && $first == "$again" ]]
fi

# shellcheck source=scripts/crash.sh
if [[ -n ${CRASH:-} ]]; then source scripts/crash.sh; fi
# shellcheck source=scripts/soak.sh
if [[ -n ${SOAK:-} ]]; then
    source scripts/soak.sh
    if [[ ${WORLD:-} == victoria ]]; then echo PASSED; exit; fi
fi
# shellcheck source=scripts/victoria.sh
if [[ -n ${VICTORIA:-} ]]; then source scripts/victoria.sh; exit; fi
# shellcheck source=scripts/costs.sh
if [[ -n ${COSTS:-} ]]; then source scripts/costs.sh; exit; fi
# shellcheck source=scripts/heights.sh
if [[ -n ${HEIGHTS:-} ]]; then source scripts/heights.sh; exit; fi

echo "== the other plugins"
curl -fsS -m 10 -o /dev/null "http://127.0.0.1:$((8100 + run))/" && echo "BlueMap page answers" || echo "BlueMap page does not answer"
say_to_server plugins
sleep 1
grep -iE "bukkit plugins|FastAsync|CoreProtect|BlueMap" "$log" | tail -n 25

! grep -E "Can't keep up|Request failed|Bridge error|SEVERE|Exception" "$log"
echo "PASSED"
