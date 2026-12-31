#!/usr/bin/env bash
# Fetches what the engine's window needs, SDL3 and the shader compiler glslc, from Fedora's own packages. Nothing is installed and no
# password is asked for: they are unpacked in build/packages, and deleting that folder removes them again. Everybody gets exactly the
# versions in scripts/engine-packages.txt, also years later: Fedora's archive of builds keeps what its update servers have dropped.
#   --checks   also Vulkan's own checks (the validation layer) and the two libraries it needs. Only debug builds use them.
set -euo pipefail
cd "$(dirname "$0")/.."
packages=build/packages
root=$packages/root
unpacked=$packages/unpacked.txt  # one line for each package that is in root, as in the list
archive=https://kojipkgs.fedoraproject.org/packages

[[ $(uname -m) == x86_64 ]] || { echo "scripts/engine-packages.txt has only packages for x86_64, and this is $(uname -m)" >&2; exit 1; }
wanted=()
while read -r line; do
    [[ -z $line || $line == \#* ]] && continue
    [[ $line == *" checks" && ${1:-} != --checks ]] && continue
    grep -qxF -- "$line" "$unpacked" 2>/dev/null || wanted+=("$line")
done < scripts/engine-packages.txt
if ((${#wanted[@]} == 0)); then
    echo "Everything is already in $packages"
    exit 0
fi

mkdir -p "$root"
fetched=$(mktemp -d "$packages/fetched.XXXX")
trap 'rm -rf "$fetched"' EXIT
for line in "${wanted[@]}"; do
    read -r name source version release header _ <<< "$line"
    package=$name-$version-$release.x86_64.rpm
    # First from the mirror nearby. Only Fedora's own two sources: others that are set up on the computer are no business of ours.
    dnf download --quiet --repo fedora,updates --arch x86_64 --destdir "$fetched" "$name-$version-$release" > /dev/null 2>&1 || true
    [[ -s $fetched/$package ]] || curl -sfL --retry 3 -o "$fetched/$package" "$archive/$source/$version/$release/x86_64/$package" ||
        { echo "$package is neither on Fedora's mirrors nor in its archive" >&2; exit 1; }
    # The archive's copies bear no signature. The number in our list says more than one would: it is this very package.
    [[ $(rpm -qp --nosignature --qf '%{SHA256HEADER}' "$fetched/$package") == "$header" ]] || { echo "$package is not the one in the list" >&2; exit 1; }
    rpm -K --nosignature "$fetched/$package" > /dev/null || { echo "$package is damaged" >&2; exit 1; }
done
for line in "${wanted[@]}"; do
    read -r name _ version release _ <<< "$line"
    rpm2cpio "$fetched/$name-$version-$release.x86_64.rpm" | cpio -idmu --quiet -D "$root"
    [[ ! -f $unpacked ]] || sed -i "/^$name /d" "$unpacked"
    echo "$line" >> "$unpacked"
    echo "In $packages now: $name $version-$release"
done
