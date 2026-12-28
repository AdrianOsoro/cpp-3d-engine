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

# What players do

Also on the life port. The plugin holds no rules of the game: it reports what players do and carries out orders. Nothing
here touches what players build or own, except an EXCHANGE that takes what it names.

| Type | Name | Payload | OK payload |
|------|------|---------|------------|
| 0x30 | GET_EVENTS | empty | list of `event`, list of `rider`, `u32 time of day, u8 storm` |
| 0x31 | SEAT | list of `string player, id, place refuge` | `done` |
| 0x32 | SET_DOWN | list of `string player, place, f32 yaw` | `done` |
| 0x33 | TELL | list of `string player, u8 where, string text` | `done` |
| 0x34 | SHOW_MENU | `string player, u32 number, string title`, list of `string item, string name, string note` | `done` |
| 0x35 | EXCHANGE | list of `string player, u8 gives, string item, u8 count, string label, string tag` | `done` |
| 0x36 | SPAWN_HANDLES | list of `id, place, f32 width, f32 height` | `done` |
| 0x37 | SEND_FAR | `string player, place, f32 yaw` | `done`, and later an event 10 |
| 0x38 | FIND_BLOCKS | `xyz lowest, xyz highest`, list of `string name` | `u16 count`, each `xyz, string state` |
| 0x39 | SET_DOORS | list of `xyz, u8 open` | `done` |

- `event` is `u8 kind, string player, u32 thing, u8 flags, xyz, string text`; what does not apply is 0 or empty. Flag 1 is
  the left button, 2 sneaking; in kind 10, flag 1 means that they arrived.

| kind | what the player did | fields |
|------|---------------------|--------|
| 1, 2 | joined, left | those online when a client comes are reported as joined |
| 3 | clicked a thing | `thing`, `flags` |
| 4 | clicked a block with the right button | `xyz`, `text` is its state |
| 5 | hit the air | |
| 6 | wants to leave the seat | `thing`; `text` is `gone` if they are out already |
| 7, 8 | picked from a menu, closed it | `thing` is the menu's number, `x` the choice from 0 |
| 9 | gave a command | `text` is the command and the rest of the line |
| 10 | a SEND_FAR is over | |
| 11 | caught a fish | `text` is the item |
| 12 | used an item of ours | `text` is its tag |

- `rider` is `string name, id, u8 keys, f32 yaw, f32 pitch` for everyone who sits on a thing. Keys, from the lowest bit:
  forward, back, left, right, jump, sneak, sprint.
- Of one player at most 20 clicks a second are reported, and at most 512 events wait; an answer brings up to 96.
- A player in a seat stays there until SET_DOWN. Crouching only asks (event 6). If no answer comes within 60 ticks, if the
  seat is removed or if the client goes away, the player is put at the `refuge` instead. SEAT for the seat they already sit
  on changes only the refuge and starts the 60 ticks again.
- `where`: 0 the chat, 1 above the hot bar, 2 a title (title and subtitle on two lines), 3 a sound by its name.
- A menu has 1 to 54 choices and cannot be used to take or leave items. Texts have at most 512 characters.
- An EXCHANGE of 1 to 64 items happens completely or not at all. Items that are taken must carry the same label and tag.
- A handle is invisible and can be clicked, because models cannot be. It is a thing like any other for MOVE and REMOVE.
- SEND_FAR may go where nothing is loaded yet; it never makes the server generate land.
- FIND_BLOCKS looks at up to 32768 blocks in loaded chunks for up to 16 names, and finds at most 256. States are without
  `minecraft:`.
- SET_DOORS works for doors, trapdoors and fence gates. When the client goes away they are put back as they were.
