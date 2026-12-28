#!/usr/bin/env bash
# Downloads the plugins pinned in config/plugins.txt, checks them, and installs them: scripts/get-plugins.sh FOLDER
# Downloads are kept in build/plugins. Settings that already exist are left alone.
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:?usage: scripts/get-plugins.sh PLUGIN_FOLDER}

mkdir -p build/plugins "$target/BlueMap"
while read -r name sha512 url; do
    [[ $name == \#* || -z $name ]] && continue
    if ! echo "$sha512  build/plugins/$name" | sha512sum --check --status 2>/dev/null; then
        curl -fL --silent --show-error -A "mc-world-setup" -o "build/plugins/$name.part" "$url"
        echo "$sha512  build/plugins/$name.part" | sha512sum --check --quiet
        mv "build/plugins/$name.part" "build/plugins/$name"
    fi
    cp "build/plugins/$name" "$target/$name.new"
    mv "$target/$name.new" "$target/$name"
done < config/plugins.txt

# BlueMap's web page would listen on every network address; keep it on this computer only.
if [[ ! -e $target/BlueMap/webserver.conf ]]; then
    printf 'enabled: true\nwebroot: "bluemap/web"\nip: "127.0.0.1"\nport: %s\n' "${BLUEMAP_PORT:-8100}" > "$target/BlueMap/webserver.conf"
fi
