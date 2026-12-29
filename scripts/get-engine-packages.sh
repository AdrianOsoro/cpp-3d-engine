#!/usr/bin/env bash
# Fetches what the engine's window needs, SDL3's headers and the shader compiler glslc, from Fedora's own packages. Nothing is
# installed and no password is asked for: they are unpacked in build/packages, and deleting that folder removes them again.
#   --checks   also Vulkan's own checks (the validation layer) and the two libraries it needs. Only debug builds use them.
set -euo pipefail
cd "$(dirname "$0")/.."
packages=build/packages
root=$packages/root

lib=$root/usr/lib64
wanted=()
if [[ ! -x $root/usr/bin/glslc || ! -f $root/usr/include/SDL3/SDL.h || ! -e $lib/libSDL3.so ]]; then
    wanted+=(SDL3-devel glslc)
    # The library itself comes with most desktops. If not, it is fetched too.
    [[ -e /usr/lib64/libSDL3.so.0 ]] || wanted+=(SDL3)
fi
if [[ ${1:-} == --checks ]]; then
    [[ -e $lib/libVkLayer_khronos_validation.so ]] || wanted+=(vulkan-validation-layers)
    # libVulkanLayerSettings and libVulkanSafeStruct; Fedora has them only in this package.
    [[ -e $lib/libVulkanSafeStruct.so && -e $lib/libVulkanLayerSettings.so ]] || wanted+=(vulkan-utility-libraries-devel)
fi
if ((${#wanted[@]} == 0)); then
    echo "Everything is already in $packages"
    exit 0
fi

mkdir -p "$root"
fetched=$(mktemp -d "$packages/fetched.XXXX")
trap 'rm -rf "$fetched"' EXIT
# Only Fedora's own two sources: others that are set up on the computer are no business of ours, and might ask questions.
dnf download --quiet --repo fedora,updates --arch "$(uname -m)" --destdir "$fetched" "${wanted[@]}"
for package in "$fetched"/*.rpm; do
    # -K alone accepts a package without any signature, so the word itself has to be there.
    checked=$(rpm -K "$package") || { echo "damaged or not from Fedora: $checked" >&2; exit 1; }
    [[ $checked == *"signatures OK"* ]] || { echo "not signed: $checked" >&2; exit 1; }
    rpm2cpio "$package" | cpio -idmu --quiet -D "$root"
done
# The headers' package links to the library by a name beside it, so point that name to the system's own.
if [[ ! -e $lib/libSDL3.so.0 ]]; then
    for library in /usr/lib64/libSDL3.so.0*; do
        ln -sf "$library" "$lib/$(basename "$library")"
    done
fi
echo "In $packages now: ${wanted[*]}"
