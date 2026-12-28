// The shape of the finished ground: what covers each block column and how high it stands.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "real/survey.hpp"

namespace real {

enum class Cover : std::uint8_t { green, water, road, lane, kerb, footpath, strip, path, tram, train, island, building };

struct Ground {
    const Survey* survey = nullptr;
    Field<Cover> cover;
    Field<std::int16_t> top;  // half blocks above the sea

    // The first block above the ground: plants, posts and benches stand here. On a slab they would leave half a block of
    // air, so whoever puts something on paving calls stand_on (streets.hpp) first.
    int y_on(int x, int z) const { return kSea + 1 + floor_half(top.at(x, z) + 1); }
    static int floor_half(int halves) { return halves >= 0 ? halves / 2 : -((1 - halves) / 2); }
};

// A surface that comes in whole and half blocks.
struct Paver {
    BlockId full = air, slab = air;  // slab stays air if there is none
};
Paver paver(World& world, std::string_view full, std::string_view slab = "");  // "gray_concrete", or "stone_bricks", "stone_brick_slab"
// Lays the surface so that it ends at this height, and leaves what lies below.
void pave(World& world, int x, int z, int halves, const Paver& what);

// Where the city paves everything that is not a park, with bluestone.
bool in_city(int x, int z);

Ground shape_ground(const Survey& survey);
// Earth, rock, banks and water. Surfaces come later.
void lay_land(World& world, const Ground& ground);

// How far kerb and footpath reach beyond the roadway's edge on this side.
float skirt_of(const Course& course, float side);
bool quiet_street(const Way& way);

}  // namespace real
