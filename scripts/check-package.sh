#!/usr/bin/env bash
# Tries out what scripts/package.sh has made, as if on somebody else's computer: scripts/check-package.sh [ARCHIVE]
# Unpacks it elsewhere, in a path with spaces and letters beyond ASCII, looks for traces of this computer, for libraries and
# instructions that others lack, and plays for a few seconds without a desktop. It needs a graphics card. Ends with 1 if anything is wrong.
set -euo pipefail
cd "$(dirname "$0")/.."
archive=$(realpath "${1:-build/give/melbourne-linux-x86_64.tar.gz}")
place=$PWD/build/check-package
failed=0
wrong() { echo "WRONG: $*"; failed=1; }
right() { echo "ok: $*"; }

rm -rf "$place"
mkdir -p "$place/jemand änders/東京 1" "$place/home" "$place/old" "$place/ancient"
tar -xzf "$archive" -C "$place/jemand änders/東京 1"
game=$(echo "$place/jemand änders/東京 1"/*)
program=$game/program/engine_play

# --- traces of this computer and whoever uses it ---
traces=("$HOME" "$PWD" "$(id -un)" "$(uname -n)" "$(git config user.name || true)" "$(git config user.email || true)")
clean=1
# Fedora calls every new computer "fedora", so there the word says nothing.
for trace in "${traces[@]}"; do
    if ((${#trace} >= 4)) && [[ $trace != fedora && $trace != localhost ]] && grep -rlaiF -e "$trace" "$game"; then
        wrong "the files above name something of this computer or its owner"; clean=0
    fi
done
if tar -tvzf "$archive" | awk '$2 != "0/0"' | grep .; then
    wrong "the archive names who packed it"; clean=0
fi
((clean == 0)) || right "nothing in the files or the archive names this computer or its owner"

# --- instructions ---
# AVX-512 shows as the wide registers, as registers 16 to 31, or as mask registers.
wide=$(objdump -d --no-show-raw-insn "$program" | grep -E '%zmm|%[xy]mm(1[6-9]|2[0-9]|3[01])|%k[0-7]' || true)
if [[ -n $wide ]]; then
    head -5 <<< "$wide"
    wrong "the program has AVX-512 instructions"
else
    right "no AVX-512 instruction in the program"
fi

# --- libraries, with the small surroundings of a new user ---
alone=(env -i "HOME=$place/home" PATH=/usr/bin:/bin LC_ALL=C)
libraries=$("${alone[@]}" ldd "$program")
echo "$libraries"
unexpected=$(echo "$libraries" | awk '{ print $1 }' | grep -vE '^(linux-vdso|libSDL3|libz|libstdc\+\+|libm|libgcc_s|libc)\.so|^/lib64/ld-linux' || true)
[[ -z $unexpected ]] && right "no unexpected library" || wrong "unexpected: $unexpected"
for one in libSDL3.so.0 libz.so.1; do
    [[ $libraries == *"$one => $game/program/"* ]] && right "$one comes from the package" || wrong "$one does not come from the package"
done
for file in "$program" "$game"/program/*.so* "$game"/program/spare/*; do
    echo "   $(basename "$file") needs $(objdump -T "$file" | grep -F '*UND*' | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1)"
done

# --- playing ---
if (cd / && "${alone[@]}" "$game/play.sh" --test 5,1280,720 "$place/picture.png"); then
    right "it plays; look at $place/picture.png"
else
    wrong "it does not play"
fi
left=$(find "$place/home" -type f -not -path '*/.cache/mesa_shader_cache*' -not -path '*/.cache/radv_builtin_shaders*')
echo "   left in the home folder, beside what the graphics driver keeps there: ${left:-nothing}"

# --- older systems, imitated by libraries without the newer functions ---
old_library() {  # NAME VERSION FOLDER
    echo "$2 { global: nothing_here; };" > "$3/versions"
    echo 'int nothing_here;' | gcc -shared -x c - "-Wl,-soname,$1,--version-script,$3/versions" -o "$3/$1"
}
old_library libstdc++.so.6 GLIBCXX_3.4 "$place/old"
old_library libm.so.6 GLIBC_2.2.5 "$place/ancient"
if (cd / && "${alone[@]}" LD_LIBRARY_PATH="$place/old" "$game/play.sh" --test 1,640,360 "$place/old.png" > "$place/old.txt" 2>&1); then
    right "it plays with the spare libstdc++ where the system's is too old"
else
    wrong "an old libstdc++: $(cat "$place/old.txt")"
fi
code=0
(cd / && "${alone[@]}" LD_LIBRARY_PATH="$place/ancient" "$game/play.sh" --test 1,640,360 "$place/ancient.png" > "$place/ancient.txt" 2>&1) || code=$?
if ((code == 3)) && grep -q "too old" "$place/ancient.txt"; then
    right "an old glibc: $(cat "$place/ancient.txt")"
else
    wrong "an old glibc ended with $code: $(cat "$place/ancient.txt")"
fi

# --- a processor without AVX2, imitated by changing what the processor said of itself ---
unstripped=build/package/engine/engine_play
check=$(objdump -d --no-show-raw-insn -C "$unstripped" | awk '/^[0-9a-f]+ <.*(check_processor|__cpu_indicator_init)/ { on = 1 } /^$/ { on = 0 } on')
if [[ $(echo "$check" | grep -c '^[0-9a-f]* <') -lt 2 ]] || echo "$check" | grep -E '[[:space:]](v[a-z]|andn|bextr|bls|bzhi|mulx|pdep|pext|rorx|sarx|shlx|shrx|lzcnt|tzcnt|movbe)|%ymm'; then
    wrong "the check of the processor was not found, or needs a new processor itself"
else
    right "the check of the processor has no instruction that needs a new processor"
fi
code=0
gdb -q -batch -return-child-result -ex 'break __cpu_indicator_init' -ex run -ex finish -ex delete \
    -ex 'set {int}((char*)&__cpu_features2 + 8) = 0' -ex continue "$unstripped" > "$place/processor.txt" 2>&1 || code=$?
if ((code == 3)) && grep -q "too old for this game" "$place/processor.txt"; then
    right "a processor without AVX2: $(grep -A1 'too old for this game' "$place/processor.txt")"
else
    wrong "a processor without AVX2 ended with $code: $(tail -12 "$place/processor.txt")"
fi

((failed == 0)) && echo "All right." || echo "Something is wrong, see above."
exit $failed
