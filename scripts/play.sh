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
# Held until this script and its server have both ended, so that a second copy cannot replace files under a server that
# is still starting or saving.
mkdir -p build
exec 9> build/play.lock
if ! flock --nonblock 9; then
    echo "Another copy of this script, or the server it started, is running already. Wait until it has stopped." >&2
    exit 1
fi

cmake --preset release > /dev/null
cmake --build --preset release --target city
scripts/setup-server.sh 9>&-
grep -qx 'eula=true' server/eula.txt 2>/dev/null || {
    echo "Read https://aka.ms/MinecraftEULA and, if you accept it, put eula=true in server/eula.txt" >&2
    exit 1
}

# Each of the three stops by itself if this script is killed, whichever way. The programs wait until the server is up.
child() { exec setpriv --pdeathsig TERM "$@"; }
child build/city explore "$player" "$@" > build/explore.txt 2>&1 9>&- &
builder=$!
# Life has a connection of its own, so it goes on smoothly while something is built.
child build/city live > build/live.txt 2>&1 9>&- &
life=$!
trap 'kill "$builder" "$life" 2>/dev/null || true' EXIT

setpriv --pdeathsig TERM scripts/run-server.sh
