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

- HELLO must come first. The client should keep at most `max_waiting` requests unanswered; past that the plugin
  stops reading.
- Requests are applied in order. OK means the blocks are in the world.
- `runs` covers the 4096 cells of a section as `u16 count, u16 block` pairs. Cells go x first, then z, then y.
- `block` is an index into the palette. 0xffff leaves a cell alone when writing, and means "not in the palette" when
  reading. Reading always gives the first index of a block that was named in several ways. A palette part with `first_index` 0 starts a new palette; other parts must follow on.
- Blocks are placed exactly as asked, without block updates. Chunks are loaded as needed and released at DONE.
- After SET_ARRIVAL everyone who logs in appears there, wherever they were before. It is saved with the world.
- FILL_REGION covers at most 4096 chunks.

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
