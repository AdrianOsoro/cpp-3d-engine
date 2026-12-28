#!/usr/bin/env bash
# Downloads the pinned Paper server, checks it, and installs the plugin and settings. Safe to run again, but stop
# the server first: setup-server.sh [city|victoria]
# Every world has a folder of its own and only the one that is asked for is opened next: the invented world lives in
# server/city, the replica of the real Victoria in server/victoria. The others are left alone.
set -euo pipefail
cd "$(dirname "$0")/.."

world=${1:-city}
case $world in
    city) ;;
    victoria) heights="-64 2032" ;;  # like real::kWorldBottom and kWorldTop in src/real/span.hpp: Mount Bogong is 1,986 m high
    *) echo "There is no world called $world: take city or victoria." >&2; exit 1 ;;
esac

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
# shellcheck disable=SC2086  # two numbers
[[ -z ${heights:-} ]] || scripts/set-height.sh "server/$world" $heights
scripts/set-properties.sh server/server.properties "$world"
# The invented world keeps the generator it was made with.
if [[ $world == victoria ]]; then scripts/set-generator.sh server "$world"; fi
echo "Server ready in server/ ($jar)"
