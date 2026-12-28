// The voxel grid everything is generated into. Cells are stored section by section (16x16x16, the unit Minecraft
// and the protocol use), so a section is one contiguous block of memory.
#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/palette.hpp"

inline constexpr int section_edge = 16;
inline constexpr std::size_t section_cells = 4096;

using Section = std::span<BlockId, section_cells>;
using ConstSection = std::span<const BlockId, section_cells>;

struct Vec3 {
    int x = 0;
    int y = 0;
    int z = 0;
    friend bool operator==(const Vec3&, const Vec3&) = default;
};

class Grid {
public:
    // Size is in sections, and so is the grid's position in the world.
    Grid(Vec3 sections, Vec3 origin_section)
        : sections_(sections), origin_(origin_section),
          cells_(static_cast<std::size_t>(sections.x) * static_cast<std::size_t>(sections.y) *
                 static_cast<std::size_t>(sections.z) * section_cells, air) {}

    Vec3 sections() const { return sections_; }
    Vec3 origin_section() const { return origin_; }
    Vec3 size() const {
        return {sections_.x * section_edge, sections_.y * section_edge, sections_.z * section_edge};
    }

    bool contains(int x, int y, int z) const {
        const Vec3 s = size();
        return x >= 0 && y >= 0 && z >= 0 && x < s.x && y < s.y && z < s.z;
    }

    // Coordinates are relative to the grid's own corner.
    BlockId& at(int x, int y, int z) { return cells_[index(x, y, z)]; }
    BlockId at(int x, int y, int z) const { return cells_[index(x, y, z)]; }

    Section section(int sx, int sy, int sz) {
        return Section(cells_.data() + section_index(sx, sy, sz) * section_cells, section_cells);
    }
    ConstSection section(int sx, int sy, int sz) const {
        return ConstSection(cells_.data() + section_index(sx, sy, sz) * section_cells, section_cells);
    }

private:
    // Vertical neighbours are adjacent in memory, because sending goes chunk by chunk from bottom to top.
    std::size_t section_index(int sx, int sy, int sz) const {
        return (static_cast<std::size_t>(sz) * static_cast<std::size_t>(sections_.x) + static_cast<std::size_t>(sx)) *
                   static_cast<std::size_t>(sections_.y) + static_cast<std::size_t>(sy);
    }

    std::size_t index(int x, int y, int z) const {
        assert(contains(x, y, z));
        const auto inside = static_cast<std::size_t>(((y & 15) << 8) | ((z & 15) << 4) | (x & 15));
        return section_index(x >> 4, y >> 4, z >> 4) * section_cells + inside;
    }

    Vec3 sections_;
    Vec3 origin_;
    std::vector<BlockId> cells_;
};
