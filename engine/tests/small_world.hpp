// A small world of stone, slabs, stairs, fences, grass, ladders and water, for tests of whatever moves in it.
#pragma once

#include <utility>
#include <vector>

#include "engine/physics/solids.hpp"
#include "engine/voxel/cell_map.hpp"

namespace small_world {

using namespace engine;

enum Kind : CellId { air, stone, slab, stairs, fence, grass, ladder, water, kKinds };

inline std::vector<Look> looks() {
    std::vector<Look> all(kKinds);
    all[air].empty = true;
    all[slab].boxes = {{{0, 0, 0}, {16, 8, 16}}};
    all[stairs].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{8, 8, 0}, {16, 16, 16}}};  // up towards the east
    all[fence].boxes = {{{6, 0, 6}, {10, 16, 10}}};
    all[grass].boxes = {{{4, 0, 4}, {12, 12, 12}}};
    all[ladder].boxes = {{{14, 0, 0}, {16, 16, 16}}};
    all[water].boxes = {{{0, 0, 0}, {16, 14, 16}}};
    return all;
}
inline std::vector<Feel> feels() {
    return {Feel::passable, Feel::solid, Feel::solid, Feel::solid, Feel::solid, Feel::passable, Feel::climbable, Feel::liquid};
}

struct World {
    explicit World(Int3 low_section = {-1, -1, -1}, Int3 sections = {2, 2, 2}, SolidTable solids = SolidTable(looks(), feels()))
        : box{low_section, sections}, cells(box.size(), Cells{}), table(std::move(solids)) {}

    CellId& at(Int3 p) {
        const Int3 section = floor_div(p, kSectionEdge), in = p - section * kSectionEdge;
        return cells.at(box.index(section))[cell_index(in.x, in.y, in.z)];
    }
    void fill(Int3 low, Int3 high, CellId id) {  // both included
        for (int y = low.y; y <= high.y; ++y) {
            for (int z = low.z; z <= high.z; ++z) {
                for (int x = low.x; x <= high.x; ++x) {
                    at({x, y, z}) = id;
                }
            }
        }
    }
    // Call it after every change.
    void pack() {
        packed.clear();
        for (const Cells& section : cells) {
            packed.push_back(PackedSection::pack(section));
        }
        map.add(box, packed);
    }

    Box3 box;
    std::vector<Cells> cells;
    std::vector<PackedSection> packed;
    CellMap map;
    SolidTable table;
};

}  // namespace small_world
