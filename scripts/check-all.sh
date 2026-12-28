#!/usr/bin/env bash
# Builds everything and runs the tests, then says in one table what passed. The exit code is 0 only if all of it did.
#   scripts/check-all.sh             the quick part: fast build, C++ tests, plugin and its tests (under two minutes once built)
#   scripts/check-all.sh --full      also the sanitizers, data races, and whether every build makes the same world
#   scripts/check-all.sh --server    also scripts/e2e.sh on a throwaway Minecraft server, with crashes and a soak test
# JOBS=8 changes how many compilers and tests run at once. What each step said is kept in build/checks/.
set -uo pipefail
cd "$(dirname "$0")/.."
full= server=
for option in "$@"; do
    case $option in
        --full) full=1 ;;
        --server) server=1 ;;
        *) sed -n '2,6s/^# //p' "$0" >&2; exit 2 ;;
    esac
done
jobs=${JOBS:-4}
logs=build/checks
mkdir -p "$logs"
results=() failed=0

step() { # name, command... ; a step that fails does not stop the others
    local name=$1 log started=$SECONDS verdict=passed
    log=$logs/${name//[^a-zA-Z0-9]/-}.txt
    shift
    printf '%s ...\n' "$name"
    if ! "$@" > "$log" 2>&1; then
        verdict=FAILED
        failed=1
        tail -n 15 "$log" | sed 's/^/    /'
    fi
    results+=("$(printf '%-7s %4d s  %-34s %s' "$verdict" $((SECONDS - started)) "$name" "$log")")
}

build() { # preset; a warning counts as a failure
    local said
    said=$(cmake --preset "$1" && cmake --build --preset "$1" --parallel "$jobs" 2>&1) || { echo "$said"; return 1; }
    echo "$said"
    ! grep -q 'warning:' <<< "$said"
}
test_preset() { ctest --preset "$1" --parallel "$jobs" --output-on-failure; }
plugin() { cd plugin && ./gradlew --quiet build; }

step "fast build" build release
step "C++ tests" test_preset release
step "plugin and its tests" plugin

if [[ -n $full ]]; then
    regions="0,0 2,0 1,0 1,1 -1,0 -7,4 50000,50000 -50000,49999 57999,-58000"
    same_world() { # the fast build with one thread, with four, and the slow build must agree on every block
        # shellcheck disable=SC2086 # a list of regions
        build/fingerprints 1 $regions > "$logs/world-1.txt" && build/fingerprints 4 $regions > "$logs/world-4.txt" &&
            build-debug/fingerprints 4 $regions > "$logs/world-debug.txt" &&
            diff "$logs/world-1.txt" "$logs/world-4.txt" && diff "$logs/world-1.txt" "$logs/world-debug.txt"
    }
    race_build() {
        cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
            -DCMAKE_CXX_FLAGS="-fsanitize=thread -ffp-contract=off" &&
            cmake --build build-tsan --parallel "$jobs" --target city fingerprints bridge_test
    }
    races() {
        export TSAN_OPTIONS=halt_on_error=1
        build-tsan/bridge_test && build-tsan/fingerprints 3 1,1 2,0 1,0 &&
            REGION=1,1 build-tsan/city render "$logs/races" map
    }
    step "build with sanitizers" build debug
    step "C++ tests with sanitizers" test_preset debug
    step "every build makes the same world" same_world
    step "build that finds data races" race_build
    step "data races" races
fi
if [[ -n $server ]]; then
    [[ -x build-debug/set_block ]] || step "build with sanitizers" build debug
    step "throwaway server" env LIFE=1 EXPLORE=1,1 CRASH=1 SOAK="${SOAK:-3}" scripts/e2e.sh
fi

echo
printf '%s\n' "${results[@]}"
exit "$failed"
