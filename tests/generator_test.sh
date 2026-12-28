#!/usr/bin/env bash
# scripts/set-generator.sh adds one world's generator to a bukkit.yml and touches nothing else.
set -euo pipefail
cd "$(dirname "$0")/.."
folder=$(mktemp -d)
trap 'rm -r "$folder"' EXIT
file=$folder/bukkit.yml
want() { diff <(printf '%b' "$1") "$file" || { echo "failed: $2" >&2; exit 1; }; }
twice() { scripts/set-generator.sh "$folder" victoria && scripts/set-generator.sh "$folder" victoria; }
ours='  victoria:\n    generator: McWorldBridge\n'

twice
want "worlds:\n$ours" "a server that never ran"
printf 'settings:\n  allow-end: true  # mine\naliases: now-in-commands.yml\n' > "$file"
twice
want "settings:\n  allow-end: true  # mine\naliases: now-in-commands.yml\nworlds:\n$ours" "every other line is kept"
printf 'worlds:\n  other:\n    generator: Theirs\n\nticks-per:\n  autosave: 6000\n' > "$file"
twice
want "worlds:\n$ours  other:\n    generator: Theirs\n\nticks-per:\n  autosave: 6000\n" "other worlds are kept"
printf 'worlds: {}\nx: 1\n' > "$file"
twice
want "worlds:\n${ours}x: 1\n" "an empty list of worlds"
printf 'worlds:\n  victoria:\n    generator: Theirs\n' > "$file"
twice
want 'worlds:\n  victoria:\n    generator: Theirs\n' "a generator the owner chose is left alone"
echo "generator_test: all passed"
