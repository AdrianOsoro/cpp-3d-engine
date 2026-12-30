// What changes/X_Z.changes holds, the file of a save for what differs in region X, Z:
//   i32 x, i32 z, u64 checksum of the land as the region file has it, or 0 if the changes were made on
//   different ones, u32 number of names, each name as u16 length and text, u32 number of sections, and for
//   each i32 x3 place in sections and then two sections: what the changed cells hold now, and what the land
//   had there. Each is u32 length and its bytes as in section.cpp, or length 0 and u16 number of the name
//   that fills it. The number 0xffff means in the first that the cell is as in the region file, and in the
//   second that nobody knows.
// It is sealed by whoever writes it, see world_save.cpp. The inside of WorldSave.
#pragma once

#include <cstdint>

#include "engine/base/bytes.hpp"
#include "engine/change/difference.hpp"
#include "engine/voxel/names.hpp"

namespace engine::saved {

Bytes to_bytes(int x, int z, std::uint64_t land, const PackedSections& sections, const Names& names);

struct ReadChanges {
    std::uint64_t land = 0;
    Sections sections;
};
// Throws std::runtime_error if these bytes are not what they should be. `region_sections`: how many sections a region is wide.
ReadChanges from_bytes(ByteView bytes, int x, int z, int region_sections, Names& names);

}  // namespace engine::saved
