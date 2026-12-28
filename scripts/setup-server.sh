#!/usr/bin/env bash
# Downloads the pinned Paper server, checks it, and installs the plugin. Safe to run again.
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

if [[ ! -f server/server.properties ]]; then
    cat > server/server.properties <<'PROPERTIES'
server-ip=127.0.0.1
server-port=25565
online-mode=true
level-type=minecraft\:flat
generate-structures=false
gamemode=creative
difficulty=peaceful
spawn-protection=0
motd=mc-world
PROPERTIES
fi

(cd plugin && ./gradlew --quiet build)
cp plugin/build/libs/mc-world-bridge-0.1.0.jar server/plugins/mc-world-bridge.jar
echo "Server ready in server/ ($jar)"
