#!/usr/bin/env bash
# Sets the project's values in a server.properties file and keeps every other line: set-properties.sh FILE
set -euo pipefail
file=$1
touch "$file"
while IFS= read -r line; do
    key=${line%%=*}
    { grep -v "^$key=" "$file" || true; } > "$file.new"
    echo "$line" >> "$file.new"
    mv "$file.new" "$file"
done <<'PROPERTIES'
server-ip=127.0.0.1
online-mode=true
level-name=city
level-type=minecraft\:flat
generator-settings={"layers"\:[{"block"\:"minecraft\:air","height"\:1}],"biome"\:"minecraft\:plains"}
generate-structures=false
gamemode=creative
difficulty=peaceful
spawn-protection=0
motd=mc-world
PROPERTIES
