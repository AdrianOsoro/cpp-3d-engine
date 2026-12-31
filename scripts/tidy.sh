#!/usr/bin/env bash
# Lets clang-tidy look through the engine for mistakes; `.clang-tidy` says for which. Needs a built release preset, for the
# shaders and the list of commands; without a graphics card in the build only what works without one. CLANG_TIDY names another one.
#   scripts/tidy.sh          what this branch changed since main, in a few minutes. It is what GitHub does
#   scripts/tidy.sh --all    everything, in about twenty minutes
# The tests are left out: they do on purpose what elsewhere is a mistake.
set -euo pipefail
cd "$(dirname "$0")/.."

build=build
[[ -f $build/compile_commands.json ]] || { echo "first: cmake --preset release && cmake --build --preset release" >&2; exit 2; }

mapfile -t files < <(python3 - "$build" "$(git rev-parse --show-toplevel)" "${1:-}" <<'PYTHON'
import json, pathlib, subprocess, sys
build, root, how = sys.argv[1], pathlib.Path(sys.argv[2]), sys.argv[3]
known = {str(pathlib.Path(c["file"]).relative_to(root)) for c in json.load(open(f"{build}/compile_commands.json")) if pathlib.Path(c["file"]).is_relative_to(root)}
known = {f for f in known if f.startswith("engine/") and "/tests/" not in f and "/imgui/" not in f}
known.discard("engine/card/clouds.cpp")  # std::float16_t, which clang does not have
if how != "--all":
    since = subprocess.run(["git", "merge-base", "HEAD", "origin/main"], check=True, capture_output=True, text=True).stdout.strip()
    changed = subprocess.run(["git", "diff", "--name-only", since], check=True, capture_output=True, text=True).stdout.split()
    if ".clang-tidy" not in changed:  # other rules are for everything
        known &= {str(pathlib.Path(f).with_suffix(".cpp")) for f in changed}  # of a header, the file of the same name
print("\n".join(sorted(known)))
PYTHON
)
[[ -n ${files[0]:-} ]] || { echo "nothing to look at"; exit 0; }
echo "${#files[@]} files"
printf '%s\0' "${files[@]}" | xargs -0 -n 1 -P "${JOBS:-$(($(nproc) / 2 + 1))}" nice "${CLANG_TIDY:-clang-tidy}" -p "$build" --quiet
