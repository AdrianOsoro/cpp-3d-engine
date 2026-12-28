#!/usr/bin/env bash
# Stage 1 check against the real server: C++ places a block, the server's own console confirms it,
# bad requests are refused, and everything still works after both programs restart.
set -euo pipefail
cd "$(dirname "$0")/.."

grep -qx 'eula=true' server/eula.txt 2>/dev/null || {
    echo "Read https://aka.ms/MinecraftEULA and, if you accept it, put eula=true in server/eula.txt" >&2
    exit 1
}
client=build/set_block
log=$(mktemp)
pid=

start_server() {
    : > "$log"
    coproc SERVER { exec scripts/run-server.sh >> "$log" 2>&1; }
    pid=$SERVER_PID
    exec {console}>&"${SERVER[1]}"
    wait_for 'Done \(' 240
    # Nobody is online, so ask the server to keep the test chunk loaded.
    say_to_server 'forceload add 0 0'
    sleep 2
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
        tail -n 60 "$log" >&2
    fi
    rm -f "$log"
}
trap finish EXIT

say_to_server() { echo "$1" >&"$console"; }

wait_for() { # pattern, seconds
    for ((i = 0; i < $2 * 5; i++)); do
        grep -qE "$1" "$log" && return 0
        kill -0 "$pid" 2>/dev/null || return 1
        sleep 0.2
    done
    return 1
}

expect_block() { # block, unique label
    say_to_server "execute if block 0 -50 0 $1 run say $2"
    wait_for "\\[Server\\] $2" 10  # the server's own words, not an echo of our command
    echo "server confirms: $1 at 0 -50 0"
}

refused() { # expected code, then set_block arguments
    local code=$1 output
    shift
    output=$("$client" "$@" 2>&1) && { echo "not refused: $*" >&2; return 1; }
    echo "$output"
    [[ $output == *"(error $code)"* ]]
}

start_server
say_to_server 'setblock 0 -50 0 minecraft:air'
expect_block minecraft:air CHECK_EMPTY
"$client" 0 -50 0 minecraft:gold_block
expect_block minecraft:gold_block CHECK_GOLD
refused 4 0 -50 0 minecraft:not_a_block
refused 6 100000 -50 100000 minecraft:stone
refused 8 0 5000 0 minecraft:stone

echo "restarting the server"
stop_server
start_server
expect_block minecraft:gold_block CHECK_SAVED
"$client" 0 -50 0 minecraft:diamond_block
expect_block minecraft:diamond_block CHECK_DIAMOND
echo "PASSED"
