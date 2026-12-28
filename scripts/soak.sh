# shellcheck shell=bash
# A long run: a pretend player flies round and round over several regions while they are built and filled with life, and
# everything that could grow is measured. They walk for three minutes, drive for four and rest for three, over and over; with
# SOAK_KILL=MINUTE the server is killed at that minute, and in the end what it had just built must be whole. Part of scripts/e2e.sh: SOAK=3 scripts/e2e.sh takes three minutes, SOAK=20
# shows slow leaks. With WORLD=victoria it is the replica, which goes on building outwards by itself. The measurements stay in build/soak-RUN.csv, what the programs said in build/soak-RUN-*.txt.

minutes=$SOAK
side=${SOAK_SIDE:-1536}       # blocks; one round is four times this
walk=4 drive=${SOAK_SPEED:-28}  # blocks a second
from_x=600 from_z=200 height=140
kill_at=$((${SOAK_KILL:-0} * 60))
table=build/soak-$run.csv

live_objects() { jcmd "$pid" GC.class_histogram | awk -v name="$1" '$4 == name { n = $2 } END { print n + 0 }'; }
megabytes() { awk '/VmRSS/ { printf "%.0f", $2 / 1024 }' "/proc/$1/status" 2>/dev/null || echo 0; }

measure() { # seconds since the start
    local heap life
    heap=$(jstat -gc "$pid" | awk 'NR == 2 { printf "%.0f", ($4 + $6 + $8) / 1024 }')
    life=$(grep 'server:' "build/soak-$run-live.txt" | tail -n 1 |
        sed -E 's/.*server: ([0-9]+) things of ([0-9]+) entities, [0-9.]+ ticks a second of ([0-9.]+) ms on average, ([0-9.]+) at worst.*/\1,\2,\3,\4/')
    echo "$1,$(megabytes "$pid"),$heap,$(megabytes "$explorer"),$(megabytes "$life_program"),$(du -sm "$dir/city" | cut -f1),$(ls "/proc/$pid/task" | wc -l),$(grep -c million "build/soak-$run-explore.txt"),${life:-0,0,0,0}" >> "$table"
}

echo "== $minutes minutes of travelling"
say_to_server 'forceload remove all'
say_to_server "whitelist add Traveller"  # on this throwaway server only
wait_for "Added Traveller to the whitelist" 10
travel() { # seconds
    scripts/log_in.py $((25565 + run)) Traveller "$1" > "build/soak-$run-player.txt" 2>&1 &
    traveller=$!
    wait_for "Traveller\[.*logged in with entity id" 30
    say_to_server "gamemode spectator Traveller"
}
travel $((minutes * 60 + 20))
options=("--folder=$dir/city")
if [[ ${WORLD:-} == victoria ]]; then options+=(--outwards); fi
build/city explore Traveller "${options[@]}" > "build/soak-$run-explore.txt" 2>&1 &
explorer=$!
build/city live > "build/soak-$run-live.txt" 2>&1 &
life_program=$!
echo "seconds,server_mb,heap_mb,explore_mb,live_mb,world_mb,server_threads,regions,things,entities,tick_ms,worst_tick_ms" > "$table"
start=$SECONDS
next=0
at=0 before=0
while ((SECONDS - start < minutes * 60)); do
    now=$((SECONDS - start))
    case $((now / 60 % 10)) in
        [0-2]) speed=$walk ;;
        [3-6]) speed=$drive ;;
        *) speed=0 ;;
    esac
    at=$(((at + (now - before) * speed) % (4 * side)))
    before=$now
    if ((kill_at > 0 && now >= kill_at)); then
        echo "== the server is killed after $now seconds"
        kill_at=0 killed=$(date +%s)
        kill -KILL "$pid"
        wait "$pid" 2>/dev/null || true
        wait "$traveller" 2>/dev/null || true
        cp "$log" "build/soak-$run-console-1.txt"
        start_server
        travel $((minutes * 60 + 20 - (SECONDS - start)))
    fi
    along=$((at % side))
    case $((at / side)) in
        0) x=$along z=0 ;;
        1) x=$side z=$along ;;
        2) x=$((side - along)) z=$side ;;
        *) x=0 z=$((side - along)) ;;
    esac
    say_to_server "tp Traveller $((from_x + x)) $height $((from_z + z))"
    if ((SECONDS - start >= next)); then
        measure $((SECONDS - start))
        next=$((next + 15))
    fi
    for process in "$pid" "$explorer" "$life_program" "$traveller"; do
        kill -0 "$process" || { echo "process $process ended early" >&2; tail -n 5 build/soak-"$run"-*.txt >&2; false; }
    done
    sleep 1
done
measure $((SECONDS - start))

echo "== everyone leaves"
kill "$explorer" "$life_program"
wait "$explorer" "$life_program" 2>/dev/null || true
wait "$traveller"
nothing_moves "CHECK_SOAK_LEFT"
sleep 45  # the server lets chunks go little by little
measure $((SECONDS - start))
chunks=$(live_objects net.minecraft.world.level.chunk.LevelChunk)
column -s, -t "$table"
echo "chunks still in the server's memory: $chunks"
grep -c '^region' "build/soak-$run-explore.txt" | sed 's/$/ regions built/'
[[ -n ${killed:-} ]] || ! grep 'no connection\|refused' build/soak-"$run"-{explore,live}.txt || { echo "a connection was lost" >&2; false; }
((chunks < 700)) || { echo "chunks were left loaded" >&2; false; }
if [[ -n ${killed:-} ]]; then
    echo "== what was built in the five minutes before the server was killed, and ten others"
    built=$dir/city/mc-world-built.txt
    {
        awk -v killed="$killed" '$8 <= killed && $8 > killed - 300 { print $1 "," $2 }' "$built"
        awk 'NF { print $1 "," $2 }' "$built" | sort -u | shuf -n 10 --random-source=<(yes)
    } | sort -u > "build/soak-$run-regions.txt"
    while read -r region; do
        REGION=$region build/city verify < /dev/null > "build/soak-$run-verify.txt" 2>&1 || { echo "region $region is not whole"; tail -n 4 "build/soak-$run-verify.txt"; damaged=1; }
    done < "build/soak-$run-regions.txt"
    echo "$(wc -l < "build/soak-$run-regions.txt") regions read back"
    [[ -z ${damaged:-} ]]
fi
