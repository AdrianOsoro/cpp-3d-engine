#!/usr/bin/env bash
# Lets our plugin create the chunks of a world, so that what the C++ program sends for them is in them from the start:
# set-generator.sh SERVER_FOLDER WORLD. A world that exists keeps every chunk it has. Everything else in bukkit.yml stays.
set -euo pipefail
file=$1/bukkit.yml world=$2
touch "$file"
python3 - "$file" "$world" <<'PY'
import re, sys
file, world = sys.argv[1:]
text = open(file).read()
ours = f"  {world}:\n    generator: McWorldBridge\n"
worlds = re.search(r"^worlds:[ \t]*(\{\})?[ \t]*\n((?:[ \t].*\n|\n)*)", text, re.M)
if worlds is None:
    text = (text.rstrip("\n") + "\n").lstrip("\n") + "worlds:\n" + ours
elif not re.search(rf"^  {re.escape(world)}:", worlds[2], re.M):  # what is set for this world already is left alone
    text = text[:worlds.start()] + "worlds:\n" + ours + worlds[2] + text[worlds.end():]
open(file, "w").write(text)
PY
