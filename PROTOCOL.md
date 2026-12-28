# Wire protocol v2

TCP on `127.0.0.1:4711`. One client is served at a time; a second connection waits until the first closes.
There is no authentication: any program on this machine can connect.

## Frame

    u32 length | u8 type | u32 request_id | payload

- `length` counts everything after itself: 5 to 65536.
- Integers and floats are big-endian. `string` is `u16 byte_length` + UTF-8.
- `xyz` is three `i32`, in the server's main world. `section` is the same, counted in 16-block sections.
- Requests may be pipelined. Every request gets exactly one `OK` or `ERROR` with the same `request_id`.

## Requests

| Type | Name | Payload | OK payload |
|------|------|---------|------------|
| 0x01 | HELLO | `u16 version` | `u16 version, u16 max_waiting` |
| 0x03 | GET_SECTION | `section` | `runs` |
| 0x04 | GET_PLAYER_POS | `string player` | `f64 x, y, z, f32 yaw, pitch, u8 on_ground` |
| 0x10 | DEFINE_PALETTE | `u16 first_index, u16 count, count strings` | `count u16`: for each, the first index that is the same block |
| 0x11 | SET_BLOCKS | `section, runs` | empty |
| 0x12 | FILL_REGION | `xyz lowest, xyz highest, u16 block` (both corners included) | empty |
| 0x13 | DONE | empty | `u64 blocks_placed, u32 elapsed_ms, u32 slowest_tick_us` |
| 0x14 | SET_ARRIVAL | `xyz feet, i32 yaw` (degrees, 0 looks south) | empty |

- HELLO must come first. The client should keep at most `max_waiting` requests unanswered; past that the plugin
  stops reading.
- Requests are applied in order. OK means the blocks are in the world.
- `runs` covers the 4096 cells of a section as `u16 count, u16 block` pairs. Cells go x first, then z, then y.
- `block` is an index into the palette. 0xffff leaves a cell alone when writing, and means "not in the palette" when
  reading. Reading always gives the first index of a block that was named in several ways. A palette part with `first_index` 0 starts a new palette; other parts must follow on.
- Blocks are placed exactly as asked, without block updates. Chunks are loaded as needed and released at DONE.
- After SET_ARRIVAL everyone who logs in appears there, wherever they were before. It is saved with the world.
- FILL_REGION covers at most 4096 chunks.

## Replies and events

| Type | Name | Payload |
|------|------|---------|
| 0x80 | OK | see above |
| 0x81 | ERROR | `u16 code, string message` |
| 0xC1 | PROGRESS (request_id 0), every 20 ticks while building | `u64 blocks_placed, u32 batches_waiting` |

## Error codes

| Code | Meaning | Connection |
|------|---------|------------|
| 1 | bad frame: illegal length (request_id 0) | closed |
| 1 | bad frame: payload does not match the type | stays open |
| 2 | bad version, or first message was not HELLO | closed |
| 3 | unknown type | stays open |
| 4 | unknown block state | stays open |
| 5 | player offline | stays open |
| 7 | internal error | stays open |
| 8 | outside the world's height | stays open |
| 9 | block or palette part does not match the palette | stays open |
| 10 | no such model, id in use, or a mob, variant, item or skin that does not exist | stays open |
| 11 | more models or things than allowed | stays open |

# Moving things

Vehicles, people and animals use a port of their own, 5711 (`life-port` in the plugin's settings, `MC_LIFE_PORT` for the
C++ programs), so that building can go on while they move. Frames, HELLO, replies and error codes are the same, but only
the messages below are known there. It also serves one client at a time.

- The client decides everything. The plugin creates, moves and removes what it is told to.
- Nothing is saved in the world. All of it is removed when the client disconnects or the plugin stops, and anything that
  still carries the plugin's tag when a chunk is loaded is removed as well.
- `id` is a `u32` chosen by the client; it may be used again once its thing is gone. At most 2048 things, made of at most
  16384 entities, exist at a time.
- `place` is `f64 x, y, z`. x and z may be up to 29999000 from the middle; y must be within the world's height.
- Yaw is in degrees: 0 faces south, 90 west. Pitch is positive when facing down.
- Lists are `u16 count` and that many items, at most 1024.
- `done` is one `u8` for each item: 1 if it was done, 0 if the thing is gone or the chunk is not loaded. Chunks are never
  loaded for these messages.

| Type | Name | Payload | OK payload |
|------|------|---------|------------|
| 0x05 | LIST_PLAYERS | empty | `u16 count`, each `string name, place, f32 yaw, f32 pitch` |
| 0x06 | GET_STATUS | empty | `u32 ticks, u32 average_tick_us, u32 slowest_tick_us` since the last GET_STATUS, `u32 things, u32 entities` |
| 0x07 | GET_GROUND | `u8 reach`, list of `xyz` | for each: `u8 kind, f32 height, u8 depth, u8 open_sky, string block` |
| 0x20 | DEFINE_MODEL | `u16 model, u8 part_count`, each `string block, 3 f32 offset, 3 f32 size, 4 f32 rotation` | empty |
| 0x21 | SPAWN_MODELS | list of `id, u16 model, place, f32 yaw, f32 pitch` | `done` |
| 0x22 | MOVE | `u8 ticks`, list of `id, place, f32 yaw, f32 pitch` | `done` |
| 0x23 | SPAWN_MOBS | list of `id, string type, u8 mind, string options, place, f32 yaw` | `done` |
| 0x24 | WALK_MOBS | list of `id, place, f32 speed` | `done`; 0 also if no way was found |
| 0x25 | REMOVE | list of `id` | empty |
| 0x26 | GET_PLACES | list of `id` | for each: `u8 state, place`; state 0 gone, 1 there, 2 walking |

- A model has 1 to 64 parts and a number below 1024. A part is a block, turned by a unit quaternion (x, y, z, w) about its
  lowest corner, scaled, and moved by `offset` from the model's place. A model at yaw 0 faces +z, with its left at +x.
  Offsets and sizes are at most 32 blocks. Defining a model again changes only later spawns.
- MOVE works for models and for mobs. The client's screen glides to the new place over `ticks` (0 to 59) server ticks;
  mobs always use the game's own three. Riders and a model's parts turn with it.
- `mind`: 0 a puppet that only MOVE moves; 1 it looks about and swims, but walks only where WALK_MOBS sends it; 2 it
  behaves as in the ordinary game. A MOVE does not stop a mob from thinking, so use it on puppets.
- `options` is empty or `key=value;key=value`: `variant` (coat, colour or biome type; for `mannequin` one of the game's
  skins, such as `wide/kai` or `slim/zuri`), `profession`, `scale` (0.1 to 4), `baby=true`, `name`, `hand`, `offhand`,
  `head`, `chest`, `legs`, `feet` (item names; leather clothes may have a colour, `leather_boots#aa3322`), and `ride` (the id of the thing to sit on, which must exist already).
- WALK_MOBS uses the server's path finder. `speed` multiplies the mob's own speed; above 0 and at most 4.
- GET_GROUND finds the place to stand, or the water surface, nearest to y, up to `reach` (at most 64) blocks up or down;
  reach 0 means the highest one, not counting leaves. `kind`: 0 nothing found, 1 ground, 2 water, 3 chunk not loaded.
  `height` is where feet or a hull would be, `depth` counts water blocks up to 32, `block` is without `minecraft:`.
- Mobs cannot be hurt, and do not change blocks, lay eggs or breed. They may open doors.

# Sound, sight, weather and light

Also on port 5711. Everything here is for the players' eyes and ears: no block of the world changes, and ordinary clients
need no resource pack. All of it ends when the client disconnects: the clock runs as before, players see the world's own
weather and blocks. The client decides what is played, when and to whom; the plugin adds and leaves out nothing.

`player` is a player's name. A message for a player who has just left does nothing and is answered with 0, not refused.

| Type | Name | Payload | OK payload |
|------|------|---------|------------|
| 0x40 | PLAY_SOUNDS | `string player`, list of `string sound, u8 category, f32 volume, f32 pitch, place, u32 follows` | `u8 done` |
| 0x41 | SHOW_PARTICLES | `string player`, list of `string particle, u16 count, place, 3 f32 spread, f32 speed, u32 colour, f32 size` | `u8 done` |
| 0x42 | SET_SKY | `i64 time, f32 rate` | `i64 time` as it is now |
| 0x43 | SET_WEATHER | list of `string player, u8 weather` | `done` |
| 0x44 | BURST_FIREWORKS | list of `place, u8 shape, u32 colour, u32 fade, u8 flags` | `done`; 0 if the chunk is not loaded |
| 0x45 | STRIKE_LIGHTNING | list of `place` | `done`; 0 if the chunk is not loaded |
| 0x46 | FIND_BLOCKS | `i32 chunk_x, i32 chunk_z, u8 count`, each `string names, u8 where, u16 most` | `u8 loaded`, and if that is 1, for each: `u32 total, u16 given`, each `u8 x + 16 z, i16 y` |
| 0x47 | SHOW_BLOCKS | `string player, string block`, list of `xyz` | `u8 done` |
| 0x48 | SHINE | `u8 on`, list of `id` | `done` |

- PLAY_SOUNDS: `sound` is one of the game's own. `category`, the slider in the sound settings: 0 master, 1 music, 2 records,
  3 weather, 4 blocks, 5 hostile, 6 neutral, 7 players, 8 ambient, 9 voice. Volume is above 0 and at most 16; above 1 it
  carries further, 16 blocks for each 1. Pitch is from 0.5 to 2. `follows` is 0, or the id of a moving thing that the sound
  goes along with; if that thing is gone, the sound is played at `place`.
- SHOW_PARTICLES: at most 500 at one place, spread at most 32 blocks, speed 0 to 10, size 0.01 to 4. `colour` (alpha, red,
  green, blue) and `size` only count for particles that have them. Particles that need a block or an item are refused.
- SET_SKY: a day has 24000 ticks, and time 0 is six in the morning of the first day. A time below 0 changes only the
  rate, which is above 0 and at most 100; 1 is a day of 20 minutes. From the first SET_SKY on, the world has no weather of
  its own, because real storms freeze water, lay snow and start fires.
- `weather`: 0 as in the world, 1 clear, 2 rain. The game's rain falls only where a biome has rain.
- `shape`: 0 ball, 1 large ball, 2 star, 3 burst, 4 creeper; `flags`: 1 flickers, 2 leaves trails. They burst at once at the
  place given, and hurt nobody.
- Lightning strikes two blocks above the highest block of the column, so it touches neither copper nor lightning rods. It
  burns and hurts nothing. The game adds the thunder.
- FIND_BLOCKS: `names` are block names without `minecraft:`, separated by `|`; `*_leaves` means every name that ends so.
  `where`: 0 anywhere, 1 air above, 2 the same block above and below and air on a side (the outside of falling water), 3 air
  below, 4 in a room: a block other than leaves somewhere above, and something within 16 blocks on each of the four sides.
  `total` is complete; at most `most` places are given, spread evenly over all of them. 1 to 32 kinds, 8192 places in all.
  The chunk is copied on the main thread and read on another, so answers to later messages may arrive before this one.
- SHOW_BLOCKS: to this one player the blocks look like `block`, and their game works out the light from it. An empty name
  shows what is really there. At most 16384 blocks can look different to one player. A client that lets a chunk go and
  loads it again sees the real blocks, so put them back before the player is out of sight.
- SHINE: the parts of a model that are made of a block that gives light are as bright at night as by day.
