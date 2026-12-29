#!/usr/bin/env bash
# Longer trials of scripts/play.sh, as an owner would use it, in a copy of this project that may be spoiled:
#   scripts/trial.sh exchange COPY OLD_TILES NEW_TILES   a world built from the old map, then opened with the new one:
#                      what changed must be built again, everything must then read back whole, and a third start must
#                      find nothing to do. WINDOW="-3 -3 5 2" are the first and last region taken from both maps,
#                      or REGIONS="0,-1 36,-24" names them one by one.
#                      BLOCKS="-292,7,-131 -292,8,-131" are looked at after each start and after building.
#   scripts/trial.sh ticks COPY                          tick times after a restart with a player at the station, first
#                      while it builds outwards, then with traffic alone. For a computer with nothing else running.
#                      LOOKS and LEAVE are asked and done there, see look_at_blocks.
#                      KILLS="2.5 1s": before that the server is killed so many seconds after the first region began, each
#                      time in the same old world, and the next start must make it whole; with an s it saves after 2.5
#                      seconds and is killed so long after that. The version tried must print "  sent chunk N" and wait
#                      after each chunk, or the kill comes too early or late, and then this fails.
#                      PLAY_NEW="--changes-only" are options for play.sh from the exchange on.
# COPY is a clone with a server folder of its own, on other ports than the usual ones and with online-mode=false. It
# must hold an empty file named "throwaway". REV is the version to try, normally the one checked out here, and REV_NEW the
# one that opens the new map, if it is another. The world that is in COPY is put aside and comes back.
set -euo pipefail

here=$(cd "$(dirname "$0")/.." && pwd)
what=${1:?exchange or ticks}
copy=$(cd "${2:?the folder of the copy}" && pwd)
[[ -e $copy/throwaway && $copy != "$here" ]] || { echo "$copy is not marked as a copy that may be spoiled." >&2; exit 1; }
export MC_BRIDGE_PORT=${MC_BRIDGE_PORT:-4741} MC_LIFE_PORT=${MC_LIFE_PORT:-5741}
case $MC_BRIDGE_PORT$MC_LIFE_PORT in *4711* | *5711*) echo "These are the ports of the real server." >&2; exit 1 ;; esac
port=$(sed -n 's/^server-port=//p' "$copy/server/server.properties")
[[ -n $port && $port != 25565 ]] || { echo "The copy uses the port of the real server." >&2; exit 1; }
work=$copy/build/trial
mkdir -p "$work"

cd "$copy"
take_version() {
    local changed
    git fetch --quiet "$here" "$(git -C "$here" rev-parse "$1")"
    changed=$(git status --porcelain --untracked-files=no)
    [[ -z $changed ]] || git stash --quiet
    git checkout --quiet FETCH_HEAD
    [[ -z $changed ]] || git stash pop --quiet
    # Versions before the generator have nothing the server could find under that name.
    if [[ ! -e scripts/set-generator.sh ]]; then
        perl -0pi -e 's/  victoria:\n    generator: McWorldBridge\n//' server/bukkit.yml
    fi
    echo "version $(git log --oneline -1)"
}

game='' visitor=''
log() { sed 's/\x1b\[[0-9;]*m//g' "$work/play.txt"; }
seen() { # pattern, seconds
    for ((i = 0; i < $2 * 5; i++)); do log | grep -E "$1" > /dev/null && return 0; sleep 0.2; done
    echo "never saw: $1" >&2
    return 1
}
start() { # name of this start; TILES names the map
    echo "== $1"
    rm -f "$work/typed"
    mkfifo "$work/typed"
    # shellcheck disable=SC2086 # several options
    scripts/play.sh Tester ${options:-} < "$work/typed" > "$work/play.txt" 2>&1 &
    game=$!
    exec 7> "$work/typed"
    seen 'Done \(' 900
}
stop() {
    echo stop >&7
    exec 7>&-
    wait "$game" && echo "  stopped, exit 0" || { echo "  stopped, exit $?"; bad=1; }
    game=
    cp "$work/play.txt" "$work/console-$1.txt"
    cp build/explore.txt "$work/explore-$1.txt"
    cp build/live.txt "$work/live-$1.txt"
    echo "  waiting for memory and for the disk in all: $(awk '/^full/ {print $NF}' /proc/pressure/memory /proc/pressure/io | paste -sd' ') us; the server stood still for ten seconds $(log | grep -c 'has not responded for') times"
    if log | grep -E " ERROR|Exception|Request failed" > "$work/errors-$1.txt"; then
        bad=1
        echo "  $(wc -l < "$work/errors-$1.txt") lines with errors, in $work/errors-$1.txt; the first:"
        head -n 3 "$work/errors-$1.txt"
    fi
}
log_in() { # seconds
    python3 "$here/scripts/log_in.py" "$port" Tester "$1" > "$work/visit.txt" 2>&1 &
    visitor=$!
    seen 'Tester\[.*logged in with entity id' 60
}
# Where the player is, and what is under and round their feet.
look_round() { # when
    local at under before
    before=$(log | grep -c 'Tester has the following entity data' || true)
    echo "data get entity Tester Pos" >&7
    for ((i = 0; i < 100; i++)); do
        if (($(log | grep -c 'Tester has the following entity data' || true) > before)); then break; fi
        sleep 0.3
    done
    at=$(log | grep -oE 'Tester has the following entity data: \[-?[0-9].*\]' | tail -n 1 | grep -oE '\[.*\]' || true)
    looks=$((${looks:-0} + 1))
    {
        echo "execute at Tester unless block ~ ~-0.1 ~ #minecraft:replaceable run say TRIAL_${looks}_GROUND"
        echo "execute at Tester unless block ~ ~ ~ #minecraft:replaceable run say TRIAL_${looks}_INSIDE_FEET"
        echo "execute at Tester unless block ~ ~1 ~ #minecraft:replaceable run say TRIAL_${looks}_INSIDE_HEAD"
        echo "execute at Tester run say TRIAL_${looks}_LOOKED"
    } >&7
    seen "TRIAL_${looks}_LOOKED" 10
    under=$(log | grep -oE "TRIAL_${looks}_(GROUND|INSIDE_FEET|INSIDE_HEAD)" | cut -d_ -f3- | sort -u | paste -sd' ' || true)
    echo "  $1 the player is at $at: ${under:-nothing under them}"
    [[ $under == GROUND ]] || bad=1
}
# Names the blocks at the places in BLOCKS, by what a stone put there would replace: air or something.
look_at_blocks() { # when
    local at x y z free=
    [[ -n ${BLOCKS:-} ]] || return 0
    looks=$((${looks:-0} + 1))
    for at in $BLOCKS; do echo "forceload add ${at%%,*} ${at##*,}" >&7; done
    sleep 5
    for at in $BLOCKS; do
        IFS=, read -r x y z <<< "$at"
        echo "execute if block $x $y $z air run say BLOCK_${looks}_FREE $at" >&7
        echo "execute if loaded $x $y $z unless block $x $y $z air run say BLOCK_${looks}_TAKEN $at" >&7
    done
    # What else is asked at these places: a line for each, "name: conditions of the execute command".
    while IFS= read -r at; do
        [[ -z $at ]] || echo "execute ${at#*: } run say ALSO_${looks}_TRUE ${at%%: *}" >&7
    done <<< "${LOOKS:-}"
    echo "say BLOCK_${looks}_LOOKED" >&7
    seen "BLOCK_${looks}_LOOKED" 10
    free=$(log | grep -oE "BLOCK_${looks}_(FREE|TAKEN) [-0-9,]+" | cut -d_ -f3 | paste -sd';' || true)
    echo "  $1 the blocks are: $free"
    [[ -z ${LOOKS:-} ]] || echo "  $1 it is true that: $(log | grep -oE "ALSO_${looks}_TRUE .*" | cut -d' ' -f2- | paste -sd';')"
    [[ -z ${LEAVE:-} || $looks != 2 ]] || { echo "$LEAVE" >&7; sleep 1; }  # commands after the first look, such as summon
    for at in $BLOCKS; do echo "forceload remove ${at%%,*} ${at##*,}" >&7; done
}
ticks() { # how often, twelve seconds apart
    for ((n = 0; n < $1; n++)); do
        echo "tick query" >&7
        sleep 2
        echo "  load $(cut -d' ' -f1 /proc/loadavg): $(log | grep -oE 'Average time per tick: [0-9.]+ms' | tail -1), $(log | grep -oE 'P50.*' | tail -1)"
        sleep 10
    done
}

# The bridge serves one program at a time, so the one that builds must go before anything is read back.
stop_building() {
    local p
    for p in $(pgrep -f 'build/city explore Tester'); do
        if [[ $(readlink "/proc/$p/cwd") == "$copy" ]]; then kill "$p"; fi
    done
    sleep 2
}

# Nothing is moved before the server has let go of it: it holds the lock of play.sh until it has saved.
finish() {
    [[ -z $game ]] || kill -TERM "$game" 2>/dev/null || true
    [[ -z $visitor ]] || kill "$visitor" 2>/dev/null || true
    flock --timeout 120 build/play.lock true || { echo "The server does not end; the worlds stay as they are: see $aside" >&2; exit 1; }
    rm -rf "$work/world"
    mv server/victoria "$work/world"
    if [[ -d $aside ]]; then mv "$aside" server/victoria; fi
    cp "$work/bukkit.yml" server/bukkit.yml
}
flock --nonblock build/play.lock true || { echo "A server still runs in $copy." >&2; exit 1; }
aside=$copy/server/victoria-aside
[[ ! -e $aside ]] || { echo "$aside is still there from a trial that was cut off. Put it back first." >&2; exit 1; }
cp server/bukkit.yml "$work/bukkit.yml"
take_version "${REV:-HEAD}"
sed -i 's/^white-list=.*/white-list=false/' server/server.properties
bad=0

if [[ $what == ticks ]]; then
    [[ -d $work/world ]] || { echo "There is no world of an earlier exchange trial in $work/world." >&2; exit 1; }
    mv server/victoria "$aside"
    mv "$work/world" server/victoria
    trap finish EXIT
    start "a restart, with a player at the station"
    log_in 240
    sleep 45
    echo "-- traffic, and building outwards"
    ticks 5
    stop_building
    sleep 20
    echo "-- traffic alone"
    ticks 5
    grep "vehicles driving" build/live.txt | tail -n 1
    stop ticks
    exit "$bad"
fi

[[ $what == exchange ]] || { echo "exchange or ticks, not $what" >&2; exit 1; }
old=$(cd "${3:?the old tiles}" && pwd) new=$(cd "${4:?the new tiles}" && pwd)
read -r x0 z0 x1 z1 <<< "${WINDOW:--3 -3 5 2}"
if [[ -z ${REGIONS:-} ]]; then
    REGIONS=
    for ((x = x0; x <= x1; x++)); do for ((z = z0; z <= z1; z++)); do REGIONS+=" $x,$z"; done; done
fi
take() { # from, to: only the tiles that are tried, with what lies beside them
    rm -rf "$2"
    mkdir -p "$2"
    for region in $REGIONS; do
        for file in "$1/${region/,/_}".*; do if [[ -e $file ]]; then cp -p "$file" "$2/"; fi; done
    done
    for file in "$1"/*.txt; do if [[ -e $file ]]; then cp -p "$file" "$2/"; fi; done
    echo "$1: $(find "$2" -name '*.bin' | wc -l) tiles, $(find "$2" -name '*.lines' | wc -l) with lines, $(find "$2" -name '*.txt' | wc -l) lists beside them"
}
# The old map is kept once taken, so that this can be repeated after the exchange: KEEP_OLD=1.
if [[ -z ${KEEP_OLD:-} || ! -d $work/old ]]; then take "$old" "$work/old"; fi
take "$new" "$work/new"

journal=server/victoria/mc-world-built.txt
built() { grep -c "million blocks" build/explore.txt || true; }
all_built() { # waits until every tile of the window is in the journal and nothing more is being built
    local tiles still=0 before=-1 now
    tiles=$(find "$TILES" -name '*.bin' | wc -l)
    for ((i = 0; i < 360; i++)); do
        now=$(built)
        # Under load the first region takes longer than any pause between two.
        if [[ $now == "$before" ]] && grep -q "^everything near" build/explore.txt; then still=$((still + 1)); else still=0; fi
        before=$now
        if ((still >= 6)); then break; fi
        sleep 5
    done
    echo "  $tiles tiles in the window, $(awk 'NF > 1 {seen[$1 " " $2]} END {print length(seen)}' "$journal") regions in the journal, $now built in this start"
    echo "  built: $(awk '/^region .*: Victoria/ {sub(":", "", $2); region = $2} /million blocks/ {print region}' build/explore.txt | sort | uniq -c | awk '{printf "%s%s ", $2, ($1 > 1 ? "(" $1 " times)" : "")}')"
    echo "  slowest: $(grep -oE 'in [0-9.]+ s' build/explore.txt | sort -k2 -rn | head -n 1), slowest tick $(grep -oE 'slowest tick [0-9]+' build/explore.txt | sort -k3 -rn | head -n 1 | cut -d' ' -f3) ms"
    grep -E "chunks$|million blocks" build/explore.txt || true
}
read_back() {
    local whole=0 all=0 region
    stop_building
    for tile in "$TILES"/*.bin; do
        region=$(basename "$tile" .bin)
        region=${region/_/,}
        all=$((all + 1))
        REGION=$region WORLD=victoria build/city verify > "$work/verify.txt" 2>&1 || true
        if grep -q " 0 blocks differ" "$work/verify.txt" && grep -q " 0 differ, 0 signs are blank" "$work/verify.txt"; then
            whole=$((whole + 1))
        else
            echo "  region $region: $(grep -v '^generated' "$work/verify.txt" | tail -n 3 | paste -sd';')"
        fi
    done
    echo "  read back: $whole of $all regions whole, blocks and texts"
    [[ $whole == "$all" ]] || bad=1
}

mv server/victoria "$aside"
trap finish EXIT

export TILES=$work/old
start "a new world from the old map"
log_in 3600
all_built
look_round "after building"
look_at_blocks "after building"
read_back
stop old

changed=0
for tile in "$work"/new/*.bin; do
    name=$(basename "$tile" .bin)
    for file in "$work/new/$name".*; do
        if ! cmp -s "$file" "$work/old/$(basename "$file")"; then changed=$((changed + 1)); break; fi
    done
done
[[ -z ${REV_NEW:-} ]] || take_version "$REV_NEW"
options=${PLAY_NEW:-}
export TILES=$work/new
# The server is killed in the middle of the exchange, each time in the same old world. The next start must make it whole.
[[ -z ${KILLS:-} ]] || cp -a server/victoria "$work/before"
for seconds in ${KILLS:-}; do
    rm -rf server/victoria
    cp -a "$work/before" server/victoria
    rm -f build/explore.txt
    start "killed $seconds seconds after the first region of the new map began"
    log_in 3600
    for ((i = 0; i < 6000; i++)); do if grep -q '^region .*: Victoria' build/explore.txt 2>/dev/null; then break; fi; sleep 0.05; done
    if [[ $seconds == *s ]]; then (sleep 2.5; echo "save-all flush") >&7; fi
    sleep "${seconds%s}"
    for p in $(pgrep -x java); do
        if [[ $(readlink "/proc/$p/cwd") == "$copy/server" ]]; then kill -KILL "$p"; fi
    done
    wait "$game" || true
    game=
    exec 7>&-
    echo "  at the kill:"; grep -E "^region .*: V|sent |million blocks" build/explore.txt || true
    # A kill before the first chunk or after the last proves nothing about the middle.
    if ! grep -q "^  sent chunk" build/explore.txt || grep -q "million blocks" build/explore.txt; then
        echo "  this kill did not come between two chunks"
        bad=1
    fi
    start "  and started again"
    log_in 3600
    sleep 10
    all_built
    read_back
    look_at_blocks "after building"
    stop "kill-$seconds"
done
rm -rf "$work/before"
start "the same world with the new map; $changed tiles changed or have more beside them"
look_at_blocks "at the start"
log_in 3600
sleep 15
look_round "on arrival"
all_built
look_round "after building"
look_at_blocks "after building"
ticks 3
read_back
stop new

start "once more: nothing may be built"
look_at_blocks "at the start"
log_in 3600
sleep 15
look_round "on arrival"
all_built
[[ $(built) == 0 ]] || bad=1
stop again
echo "$([[ $bad == 0 ]] && echo PASSED || echo FAILED)"
exit "$bad"
