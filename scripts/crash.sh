# shellcheck shell=bash
# Kills the throwaway server without warning, as a power cut or a crash would, and checks that a region which then looks
# finished really is. Part of scripts/e2e.sh: CRASH=1 scripts/e2e.sh

region=${CRASH_REGION:-1,1}
middle_x=$((${region%,*} * 512 + 256)) middle_z=$((${region#*,} * 512 + 256))

kill_server() {
    kill -KILL "$pid"
    wait "$pid" 2>/dev/null || true
    pid=
}

# Grass spreads and crops grow even in these few seconds. That is for tests/still_world_test.cpp to judge; here only what
# the crash itself did may show.
stop_growing() {
    say_to_server "gamerule random_tick_speed 0"
    wait_for "random_tick_speed is now set to 0" 10
}

# How many chunks the region file of a killed server holds.
chunks_saved() {
    python3 -I - "$dir"/city "$1" <<'PY'
import pathlib, sys
files = list(pathlib.Path(sys.argv[1]).rglob("r.%s.%s.mca" % tuple(sys.argv[2].split(","))))
files = [f for f in files if f.parent.name == "region"]
head = files[0].read_bytes()[:4096] if files else b""
print(sum(any(head[i:i + 4]) for i in range(0, len(head), 4)))
PY
}

# Exploring once more must leave the region whole, whether it takes it for finished or builds it again.
expect_whole() {
    build/city explore --around="$region" --reach=0
    REGION=$region build/city verify
}

if [[ ${WORLD:-} == victoria ]]; then
    # Land that never existed is created together with its blocks, so every time it must be another piece of it. There
    # the server is killed at several moments, before, while and after most of its chunks are saved.
    turn=0
    for place in ${CRASH_NEW:-20,-1 20,0 20,1 20,2 20,3 20,4}; do
        region=$place
        moments=(${CRASH_MOMENTS:-1.5 2 2.5 3 3.5 6})  # building one takes about four seconds
        seconds=${moments[turn++ % ${#moments[@]}]}
        echo "== the server is killed $seconds seconds after the building of new land began"
        build/city explore --around="$region" --reach=0 &
        explorer=$!
        sleep "$seconds"
        kill_server
        if wait "$explorer"; then echo "it was finished by then"; else echo "it was not finished"; fi
        echo "chunks in the file after the kill: $(chunks_saved "$region")"
        start_server
        expect_whole
    done
    return
fi

stop_growing
say_to_server "whitelist add Witness"  # on this throwaway server only
wait_for "Added Witness to the whitelist" 10
for wait_seconds in ${CRASH_WAITS:-1 15 25}; do
    echo "== the server is killed $wait_seconds seconds after a region is finished, with a player in the middle of it"
    scripts/log_in.py $((25565 + run)) Witness 300 > /dev/null 2>&1 &
    witness=$!
    wait_for "Witness\[.*logged in with entity id" 30
    say_to_server "tp Witness $middle_x 200 $middle_z"
    wait_for "Teleported Witness" 10
    # Another version of the region each time, so that it is really built: SEED changes everything.
    SEED=$((wait_seconds + 1)) build/city explore --around="$region" --reach=0
    build/city explore --around="$region" --reach=0
    sleep "$wait_seconds"
    kill_server
    wait "$witness" 2>/dev/null || true
    start_server
    stop_growing
    expect_whole
done

echo "== the server is killed while a region is being built"
SEED=77 build/city explore --around="$region" --reach=0 &
explorer=$!
sleep 4
kill_server
if wait "$explorer"; then echo "exploring did not notice" >&2; false; fi
start_server
stop_growing
expect_whole
