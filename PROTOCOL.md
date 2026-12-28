# Wire protocol v1

TCP on `127.0.0.1:4711`. One client is served at a time; a second connection waits until the first closes.
There is no authentication: any program on this machine can connect.

## Frame

    u32 length | u8 type | u32 request_id | payload

- `length` counts everything after itself: 5 to 65536.
- Integers and floats are big-endian. `string` is `u16 byte_length` + UTF-8.
- `xyz` is three `i32`, in the overworld.
- Requests may be pipelined. Every request gets exactly one `OK` or `ERROR` with the same `request_id`.

## Requests

| Type | Name | Payload | OK payload | Status |
|------|------|---------|------------|--------|
| 0x01 | HELLO | `u16 version` | `u16 version` | done |
| 0x02 | SET_BLOCK | `xyz, string block` | empty | done |
| 0x03 | GET_BLOCK | `xyz` | `string block` | planned |
| 0x04 | GET_PLAYER_POS | `string player` | `f64 x, y, z, f32 yaw, pitch, u8 on_ground` | planned |
| 0x05 | SEND_CHAT | `string player` (empty = everyone), `string text` | empty | planned |
| 0x06 | SET_BLOCKS | `u16 n, n strings, u32 count, count x (xyz, u16 height, u16 name_index)`; fills columns upward | empty | planned |

HELLO must come first. SET_BLOCK accepts block states (`minecraft:oak_stairs[facing=east]`) and places the block
exactly as asked, without triggering neighbour updates.

## Replies and events

| Type | Name | Payload | Status |
|------|------|---------|--------|
| 0x80 | OK | depends on the request | done |
| 0x81 | ERROR | `u16 code, string message` | done |
| 0xC0 | BLOCK_HIT (request_id 0) | `string player, xyz, u8 face, u8 button` (0 left, 1 right) | planned |

## Error codes

| Code | Meaning | Connection |
|------|---------|------------|
| 1 | bad frame: illegal length (request_id 0) | closed |
| 1 | bad frame: payload does not match the type | stays open |
| 2 | bad version, or first message was not HELLO | closed |
| 3 | unknown type | stays open |
| 4 | unknown block | stays open |
| 5 | player offline | stays open |
| 6 | chunk not loaded | stays open |
| 7 | internal error | stays open |
| 8 | y is outside the world's height | stays open |
