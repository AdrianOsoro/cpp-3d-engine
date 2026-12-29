#!/usr/bin/env bash
# Makes one folder and one archive to give to others who have Linux: scripts/package.sh [FOLDER_WITH_REGIONS]
# They come to lie in build/give/. Nothing is sent anywhere. scripts/check-package.sh tries the archive out.
# The regions are those of scripts/fly.sh, 3 km by 3 km; without a folder they are taken from build/city, and made if missing.
set -euo pipefail
cd "$(dirname "$0")/.."
regions=${1:-build/city}
name=melbourne-linux-x86_64
give=build/give
folder=$give/$name
rpm_licences=/usr/share/licenses

mkdir -p build
scripts/get-engine-packages.sh
cmake --preset package > build/configure-package.log || { cat build/configure-package.log; exit 1; }
if grep "engine: no window" build/configure-package.log; then
    exit 1
fi
targets=(engine_play)
missing=() wanted=()
for z in 0 -1 -2 -3 -4 1; do
    for x in 0 -1 -2 -3 1 2; do
        wanted+=("$regions/${x}_$z.vox")
        [[ -f $regions/${x}_$z.vox ]] || missing+=("$x,$z")
    done
done
((${#missing[@]} == 0)) || targets+=(engine_export)
cmake --build --preset package --parallel 8 --target "${targets[@]}"
if ((${#missing[@]} > 0)); then
    echo "Making ${#missing[@]} regions of 512 m from the map. This takes a few minutes."
    build/package/engine/engine_export data/tiles "$regions" "${missing[@]}"
fi

rm -rf "$folder" "$folder.tar.gz"
mkdir -p "$folder"/{program/config,program/spare,regions,licences}
cmake --install build/package --component play --strip --prefix "$PWD/$folder/program" > /dev/null
cp config/block_colours.txt "$folder/program/config/"
cp "${wanted[@]}" "$folder/regions/"

# Libraries as this system has them. libstdc++ and libgcc go apart, because play.sh uses them only where the system's are too old.
library() { LC_ALL=C ldd build/package/engine/engine_play | awk -v name="$1" '$1 == name { print $3 }'; }
for one in libSDL3.so.0 libz.so.1; do
    cp -L "$(library $one)" "$folder/program/$one"
done
for one in libstdc++.so.6 libgcc_s.so.1; do
    cp -L "$(library $one)" "$folder/program/spare/$one"
done

cp engine/package/licences/CDLA-Permissive-2.0.txt "$folder/licences/"
cp engine/card/fsr1/license.txt "$folder/licences/FSR1.txt"
cp $rpm_licences/SDL3/LICENSE.txt "$folder/licences/SDL3.txt"
cp $rpm_licences/zlib-ng/LICENSE.md "$folder/licences/zlib-ng.txt"
cp $rpm_licences/libgcc/COPYING3 "$folder/licences/GPL-3.txt"
cp $rpm_licences/libgcc/COPYING.RUNTIME "$folder/licences/GCC-exception.txt"

# The newest glibc that any of the files asks for, by the names of the functions they use.
glibc=$(find "$folder/program" -type f \( -name 'engine_play' -o -name '*.so*' \) -exec objdump -T {} + | grep -F '*UND*' | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1)
version="$(git log -1 --format=%h), $(git log -1 --format=%cd --date=short)$([[ -z $(git status --porcelain) ]] || echo ", with changes not yet saved in git")"
fill() { sed -e "s/@GLIBC@/${glibc#GLIBC_}/g" -e "s/@VERSION@/$version/g" -e "s/@GCC@/$(rpm -q --qf '%{NAME}-%{VERSION}-%{RELEASE}' libstdc++)/g" "engine/package/$1" > "$folder/$1"; }
fill README.txt
fill CREDITS.txt
fill play.sh
chmod 755 "$folder/play.sh"
chmod -R u=rwX,go=rX "$folder"

# Without the name of whoever packs it, and the same files always give the same archive.
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$(git log -1 --format=%ct)" -C "$give" -cf - "$name" | gzip -9n > "$folder.tar.gz"
echo "$PWD/$folder.tar.gz: $(du -h "$folder.tar.gz" | cut -f1), unpacked $(du -sh "$folder" | cut -f1). It needs glibc ${glibc#GLIBC_} or newer."
