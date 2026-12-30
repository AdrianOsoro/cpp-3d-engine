#!/usr/bin/env bash
# The engine's lab: small worlds that each show one thing. Builds it, without any map or city, and starts it.
# Everything after the name goes to engine_lab, for instance: scripts/lab.sh --scene "Falling boxes"
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
scripts/get-engine-packages.sh
cmake --preset release > build/configure.log || { cat build/configure.log; exit 1; }
if grep "engine: no window" build/configure.log; then
    exit 1
fi
cmake --build --preset release --parallel 8 --target engine_lab engine_convert  # more at once could fill the memory
# A model as Blender exports it (.glb or .gltf) is converted first: scripts/lab.sh --model chair.glb
words=("$@")
for ((i = 1; i < ${#words[@]}; ++i)); do
    if [[ ${words[i - 1]} == --model && ${words[i],,} == *.gl[bt]* ]]; then
        mkdir -p build/models
        name=$(basename "${words[i]}")
        build/engine/engine_convert "${words[i]}" "build/models/${name%.*}.shape"
        words[i]="build/models/${name%.*}.shape"
    fi
done
exec build/engine/engine_lab "${words[@]}"
