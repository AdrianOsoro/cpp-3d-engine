#!/usr/bin/env bash
# Tries scripts/play.sh with stand-ins for Java, CMake and the C++ program, so it needs no Minecraft and takes seconds.
# Whatever ends the game, no process may be left behind, and a second copy must not touch the first one's server.
set -euo pipefail
project=$(cd "$(dirname "$0")/.." && pwd)
root=$(mktemp -d)
export MC_BRIDGE_PORT=${PLAY_TEST_PORT:-4797}
trap 'kill $(jobs -p) 2>/dev/null || true; pkill -KILL -f "$root" 2>/dev/null || true; rm -rf "$root"' EXIT

mkdir -p "$root/tree/scripts" "$root/tree/build" "$root/tree/server" "$root/bin"
cp "$project"/scripts/{play,run-server}.sh "$root/tree/scripts/"
echo 'eula=true' > "$root/tree/server/eula.txt"
cat > "$root/bin/cmake" <<'STUB'
#!/usr/bin/env bash
exit 0
STUB
cat > "$root/tree/scripts/setup-server.sh" <<STUB
#!/usr/bin/env bash
echo "setup \$*" >> "$root/setups"
STUB
# A server that needs a second to start, then answers on the bridge's port until "stop".
cat > "$root/bin/java" <<STUB
#!/usr/bin/env bash
echo started >> "$root/servers"
exec python3 -u -c '
import select, socket, sys, time
root, port = sys.argv[1], int(sys.argv[2])
time.sleep(1)
listener = socket.socket()
listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
listener.bind(("127.0.0.1", port))
listener.listen(8)
while True:
    ready, _, _ = select.select([listener, sys.stdin], [], [])
    if listener in ready:
        listener.accept()[0].close()
    if sys.stdin in ready and sys.stdin.readline().strip() in ("stop", ""):
        sys.exit(0)
' "$root" "\$MC_BRIDGE_PORT"
STUB
cat > "$root/tree/build/city" <<STUB
#!/usr/bin/env bash
echo "\$WORLD \$*" >> "$root/programs"
exec python3 -c 'import time; time.sleep(600)' "$root" "\$1"
STUB
chmod +x "$root/bin/"* "$root/tree/build/city" "$root/tree/scripts/"*.sh
export PATH="$root/bin:$PATH"

fail() { echo "FAILED: $*" >&2; exit 1; }
left() { pgrep -f "$root" | grep -vx -e "$$" -e "$BASHPID" || true; }
until_true() { # seconds, command...
    local tries=$(($1 * 10)); shift
    for ((i = 0; i < tries; i++)); do "$@" && return 0; sleep 0.1; done
    return 1
}
nothing_left() { [[ -z $(left) ]]; }
both_run() { [[ $(sort "$root/programs" 2>/dev/null | tr '\n' ',') == "invented explore Somebody --folder=server/city,invented live," ]]; }

start() { # options; in a session of its own, like a terminal, with a pipe to type into and Ctrl+C at work again
    rm -f "$root/programs" "$root/servers" "$root/setups" "$root/typed"
    mkfifo "$root/typed"
    setsid env --default-signal=INT "$root/tree/scripts/play.sh" Somebody "$@" < "$root/typed" > "$root/output" 2>&1 &
    game=$!
    exec 7> "$root/typed"
}
finish() { exec 7>&-; wait "$game" 2>/dev/null || true; }

echo "== typing stop"
start --invented
until_true 10 both_run || fail "the programs were not started: $(cat "$root/output")"
echo stop >&7
until_true 5 nothing_left || fail "left after stop: $(ps -o pid,args -p "$(left | paste -sd,)")"
finish

echo "== the real Victoria is what opens without an option, in a world of its own"
start --keep
both_in_victoria() { [[ $(sort "$root/programs" 2>/dev/null | tr '\n' ',') == "victoria explore Somebody --keep --outwards --folder=server/victoria,victoria live," ]]; }
until_true 10 both_in_victoria || fail "the wrong programs were started: $(cat "$root/programs")"
[[ $(cat "$root/setups") == "setup victoria" ]] || fail "the wrong world was set up: $(cat "$root/setups")"
echo stop >&7
until_true 5 nothing_left || fail "left behind"
finish
start --invented
until_true 10 both_run || fail "the wrong programs were started: $(cat "$root/programs")"
[[ $(cat "$root/setups") == "setup city" ]] || fail "the wrong world was set up: $(cat "$root/setups")"
echo stop >&7
until_true 5 nothing_left || fail "left behind"
finish

for signal in INT HUP TERM KILL; do
    echo "== the terminal is closed or the script is stopped: $signal"
    start --invented
    until_true 10 both_run || fail "the programs were not started"
    # A terminal sends INT and HUP to everything in front; TERM and KILL hit the script alone.
    case $signal in INT | HUP) kill -"$signal" -- "-$game" ;; *) kill -"$signal" "$game" ;; esac
    until_true 8 nothing_left || fail "left after $signal: $(ps -o pid,args -p "$(left | paste -sd,)")"
    finish
done

echo "== a second copy while the first is still starting"
start --invented
until_true 5 test -e "$root/servers" || fail "no server"
if second=$("$root/tree/scripts/play.sh" Another < /dev/null 2>&1); then fail "a second copy was allowed"; fi
[[ $second == *"already"* ]] || fail "no clear message: $second"
[[ $(wc -l < "$root/setups") == 1 && $(wc -l < "$root/servers") == 1 ]] || fail "the second copy touched the first one's server"
echo stop >&7
until_true 5 nothing_left || fail "left behind"
finish

echo "== the agreement is not accepted"
rm "$root/tree/server/eula.txt"
start --invented
until_true 5 nothing_left || fail "went on without the agreement"
finish
grep -q 'eula=true' "$root/output" || fail "no clear message: $(cat "$root/output")"
[[ ! -e $root/servers ]] || fail "started a server that cannot run"
echo "PASSED"
