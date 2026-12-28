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
| 0x08 | GET_EXTRAS | `u16 count, count xyz` | `u16 count, count extras` for the same places in the same order |
| 0x10 | DEFINE_PALETTE | `u16 first_index, u16 count, count strings` | `count u16`: for each, the first index that is the same block |
| 0x11 | SET_BLOCKS | `section, runs` | empty |
| 0x12 | FILL_REGION | `xyz lowest, xyz highest, u16 block` (both corners included) | empty |
| 0x13 | DONE | empty | `u64 blocks_placed, u32 elapsed_ms, u32 slowest_tick_us` |
| 0x14 | SET_ARRIVAL | `xyz feet, i32 yaw` (degrees, 0 looks south) | empty |
| 0x15 | SET_EXTRAS | `u16 count, count extras` | empty |
| 0x16 | SET_CHUNK | `i32 chunk_x, i32 chunk_z, u8 more, u16 count, count times (i32 section_y, runs)` | empty |

- HELLO must come first. The client should keep at most `max_waiting` requests unanswered; past that the plugin
  stops reading. No more than that can be done in one tick, so the plugin allows 1024 for building (64 on the port for
  vehicles and people), unless its config.yml says otherwise.
- How much is done in one tick depends on how busy the server is; the client only waits for its answers.
- Requests are applied in order. OK means the blocks are in the world.
- `runs` covers the 4096 cells of a section as `u16 count, u16 block` pairs. Cells go x first, then z, then y.
- `block` is an index into the palette. 0xffff leaves a cell alone when writing, and means "not in the palette" when
  reading. Reading always gives the first index of a block that was named in several ways. A palette part with `first_index` 0 starts a new palette; other parts must follow on.
- Blocks are placed exactly as asked, without block updates. Chunks are loaded as needed and released at DONE.
- After SET_ARRIVAL everyone who logs in appears there, wherever they were before. It is saved with the world. The first
  SET_ARRIVAL of a world also takes everyone there who is in it already: until then they float, if there is no ground.
- The world's height is whatever its dimension has: -64 to 319 in the invented world, -64 to 2031 in the replica of
  Victoria. Outside it, error 8 says so.
- GET_PLAYER_POS answers for a player in any dimension, and does not say in which.
- FILL_REGION covers at most 4096 chunks.

### Whole chunks

- SET_CHUNK sends all that is to be written into one chunk, in this order, so a later section goes over an earlier one.
  When it does not fit into one message, `more` is 1 in all but the last, and no other chunk may come in between. They
  are answered together, once the chunk is in the world.
- A chunk the server has never made is created with these blocks in it, on the server's helper threads; light is worked
  out once. That is several times less work for the main thread. A chunk that exists is changed block by block, as by
  SET_BLOCKS. It all looks the same to the client.
- The server begins empty neighbours, two deep, round each chunk it creates, and those can only be built block by block
  afterwards. So send neighbours together: the plugin waits for those of the same region until nothing has come for 5
  ticks.
- This needs `generator: McWorldBridge` for the world in the server's `bukkit.yml` (`scripts/set-generator.sh`). Without
  it every chunk is changed block by block. The generator makes nothing up: a chunk nobody sent stays empty.
- A SET_CHUNK without sections does nothing. It is a way to ask whether the plugin knows it: older ones answer with
  error 3.

### Extras: what signs, banners and lecterns hold

An `extra` is `xyz, u8 kind` and then, by kind:

| Kind | On | Body |
|------|----|------|
| 0 | anything else (only in answers) | nothing |
| 1 | signs, also hanging ones | front, then back: `u8 ink, u8 glowing, 4 strings` |
| 2 | banners | `u8 count, count times (string pattern, u8 colour)`, lowest layer first |
| 3 | lecterns | `string title, string author, u8 count, count strings`: the pages; none means no book |

- The block itself must be in place already; SET_EXTRAS only fills it, without block updates. A lectern's state says
  whether a book is seen on it (`has_book=true`), so that is part of its block.
- Colours are numbered as in the game: 0 white, 1 orange, 2 magenta, 3 light blue, 4 yellow, 5 lime, 6 pink, 7 gray,
  8 light gray, 9 cyan, 10 purple, 11 blue, 12 brown, 13 green, 14 red, 15 black. Patterns have the game's names
  (`stripe_top`, `border`), without `minecraft:`.
- Limits, in bytes of UTF-8: 512 extras in one message, 64 a line, 6 patterns with names up to 32, 32 for a title or an
  author, 16 pages of 512. Control characters are refused, except line breaks (`\n`) in pages.
- Signs are waxed, so a click does not open the editor.
- An empty SET_EXTRAS is a way to ask whether the plugin knows it: older ones answer with error 3.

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
| 4 | unknown block state or banner pattern | stays open |
| 5 | player offline | stays open |
| 7 | internal error | stays open |
| 8 | outside the world's height | stays open |
| 9 | block or palette part does not match the palette | stays open |
| 12 | an extra does not fit the block at its place; those before it in the message were applied | stays open |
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
