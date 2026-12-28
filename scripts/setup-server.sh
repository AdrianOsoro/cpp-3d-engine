#!/usr/bin/env bash
# Downloads the pinned Paper server, checks it, and installs the plugin and settings. Safe to run again, but stop
# the server first. The city goes into its own empty world, server/city; other worlds are left alone.
set -euo pipefail
cd "$(dirname "$0")/.."

jar=paper-26.3-278.jar
sha256=4f241ca112ac83c862ef6ccb06fa9b6f89a2e65a3ca20d0d3e0ab90815683a80

mkdir -p server/plugins
if ! echo "$sha256  server/$jar" | sha256sum --check --status 2>/dev/null; then
    curl -fL --progress-bar -o "server/$jar.part" \
        "https://fill-data.papermc.io/v1/objects/$sha256/$jar"
    echo "$sha256  server/$jar.part" | sha256sum --check --quiet
    mv "server/$jar.part" "server/$jar"
fi

(cd plugin && ./gradlew --quiet build)
# Renamed into place, so a server that is still running keeps the file it opened.
cp plugin/build/libs/mc-world-bridge-0.2.0.jar server/plugins/mc-world-bridge.jar.new
mv server/plugins/mc-world-bridge.jar.new server/plugins/mc-world-bridge.jar

scripts/get-plugins.sh server/plugins
scripts/set-properties.sh server/server.properties
echo "Server ready in server/ ($jar)"
