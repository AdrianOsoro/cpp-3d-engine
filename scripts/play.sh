#!/usr/bin/env bash
# Opens the newest version of the world: updates the plugin and the C++ program, starts the server in this terminal, and
# keeps building around the player and filling the world with traffic, people and animals. Logging in to localhost then leads straight to the newest build.
#   scripts/play.sh PLAYER            type "stop" to shut everything down
#   scripts/play.sh PLAYER --keep     leaves finished regions as they are, even if they are out of date
# What it builds is written to build/explore.txt, and who is about to build/live.txt.
set -euo pipefail
cd "$(dirname "$0")/.."

player=${1:?Usage: scripts/play.sh PLAYER [--keep]}
shift
if (exec 3<> "/dev/tcp/127.0.0.1/${MC_BRIDGE_PORT:-4711}") 2>/dev/null; then
    echo "The server is running already. Type \"stop\" in its terminal first, so that it can be updated." >&2
    exit 1
fi

cmake --preset release > /dev/null
cmake --build --preset release --target city
scripts/setup-server.sh

keep_building() {
    # The server needs a while to start; stop trying once this script has ended.
    until (exec 3<> "/dev/tcp/127.0.0.1/${MC_BRIDGE_PORT:-4711}") 2>/dev/null; do
        sleep 1
    done
    exec build/city explore "$player" "$@"
}
keep_building "$@" > build/explore.txt 2>&1 &
builder=$!
# Life has a connection of its own, so it goes on smoothly while something is built. It keeps trying until the server is up.
build/city live > build/live.txt 2>&1 &
life=$!
trap 'kill "$builder" "$life" 2>/dev/null || true' EXIT

scripts/run-server.sh
