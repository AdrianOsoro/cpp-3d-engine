#!/bin/sh
# Starts the game. Whatever stands behind the name goes to the program, for instance: ./play.sh --view 1000
case $0 in */*) here=${0%/*} ;; *) here=. ;; esac
here=$(cd "$here" && pwd) || exit 1
program=$here/program/engine_play

# Asks the system, without starting the game, which libraries it would use and what it misses.
missing() { LC_ALL=C LD_TRACE_LOADED_OBJECTS=1 "$program" 2>&1; }

found=$(missing)
case $found in
    *GLIBCXX_*"not found"* | *CXXABI_*"not found"* | *GCC_*"not found"* | *"libstdc++.so.6 => not found"* | *"libgcc_s.so.1 => not found"*)
        # Only then: beside a newer system's graphics driver, our older copy would be the wrong one.
        LD_LIBRARY_PATH=$here/program/spare${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
        export LD_LIBRARY_PATH
        found=$(missing)
        ;;
esac
case $found in
    *GLIBC_*"not found"*)
        echo "Sorry, this Linux is too old for this game: it needs glibc @GLIBC@ or newer. A newer version of your system will have it." >&2
        exit 3
        ;;
    *"not found"*)
        echo "Sorry, something this game needs is missing on this computer:" >&2
        echo "$found" >&2
        exit 3
        ;;
esac
exec "$program" "$here/regions" "$@"
