#!/usr/bin/env bash
# Gives a world its height, with a small datapack, and stops all growth and wild animals there: set-height.sh WORLD_FOLDER BOTTOM TOP. The world holds the blocks from y
# BOTTOM up to, but not including, TOP; both are multiples of 16, and Minecraft allows -2032 to 2032. Run it before the
# server first makes the world, and never with other heights afterwards: chunks that exist would lose blocks.
set -euo pipefail
folder=${1:?Usage: set-height.sh WORLD_FOLDER BOTTOM TOP} bottom=${2:?} top=${3:?}
if ((bottom % 16 || top % 16 || bottom >= top || bottom < -2032 || top > 2032)); then
    echo "The heights $bottom and $top must be multiples of 16 from -2032 to 2032, the lower one first." >&2
    exit 1
fi
pack=$folder/datapacks/heights
type=$pack/data/minecraft/dimension_type/overworld.json
wanted="\"height\": $((top - bottom)), \"logical_height\": $((top - bottom)), \"min_y\": $bottom,"
if [[ -e $folder/level.dat ]] && ! grep -qF -- "$wanted" "$type" 2>/dev/null; then
    echo "The world $folder exists already with other heights, so it is left as it is." >&2
    exit 1
fi
mkdir -p "$(dirname "$type")"
# The numbers are the data pack version of Minecraft 26.3.
echo '{"pack": {"description": "Heights of the world", "min_format": [121, 0], "max_format": [121, 0]}}' > "$pack/pack.mcmeta"
# A replica stays as it was built: no grass spreads, no crop or tree grows, no water freezes, and no sheep appear by
# themselves on the lawns. Our own animals eat nothing either. Runs at every start, so a world that exists already gets it too.
mkdir -p "$pack/data/minecraft/tags/function" "$pack/data/replica/function"
echo '{"values": ["replica:still"]}' > "$pack/data/minecraft/tags/function/load.json"
printf 'gamerule random_tick_speed 0\ngamerule spawn_mobs false\ngamerule mob_griefing false\n' > "$pack/data/replica/function/still.mcfunction"
# Everything else is as Minecraft 26.3 has it, except that the clouds float above the towers.
cat > "$type" <<JSON
{
  $wanted
  "ambient_light": 0.0,
  "attributes": {
    "minecraft:audio/ambient_sounds": {
      "mood": {"block_search_extent": 8, "offset": 2.0, "sound": "minecraft:ambient.cave", "tick_delay": 6000}
    },
    "minecraft:audio/background_music": {
      "creative": {"max_delay": 24000, "min_delay": 12000, "sound": "minecraft:music.creative"},
      "default": {"max_delay": 24000, "min_delay": 12000, "sound": "minecraft:music.game"}
    },
    "minecraft:gameplay/bed_rule": {
      "can_set_spawn": "always", "can_sleep": "when_dark", "error_message": {"translate": "block.minecraft.bed.no_sleep"}
    },
    "minecraft:gameplay/nether_portal_spawns_piglin": true,
    "minecraft:gameplay/respawn_anchor_works": false,
    "minecraft:gameplay/straw_bed_rule": {
      "can_set_spawn": "never", "can_sleep": "when_dark", "destroy_on_leave": true,
      "error_message": {"translate": "block.minecraft.bed.no_sleep"}
    },
    "minecraft:visual/ambient_light_color": "#0a0a0a",
    "minecraft:visual/cloud_color": "#ccffffff",
    "minecraft:visual/cloud_height": 600.33,
    "minecraft:visual/fog_color": "#c0d8ff",
    "minecraft:visual/sky_color": "#78a7ff"
  },
  "coordinate_scale": 1.0,
  "default_clock": "minecraft:overworld",
  "has_ceiling": false,
  "has_ender_dragon_fight": false,
  "has_skylight": true,
  "infiniburn": "#minecraft:infiniburn_overworld",
  "monster_spawn_block_light_limit": 0,
  "monster_spawn_light_level": {"type": "minecraft:uniform", "max_inclusive": 7, "min_inclusive": 0},
  "timelines": "#minecraft:in_overworld"
}
JSON
