#!/usr/bin/env bash
# Starts the server in this terminal. Type "stop" to shut it down.
set -euo pipefail
cd "$(dirname "$0")/../server"
exec java -Xms2G -Xmx4G -jar paper-26.3-278.jar --nogui
