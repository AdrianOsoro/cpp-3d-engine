// One 512x512 region of the endless world, addressed in Minecraft coordinates. The capital is region 0, 0.
#pragma once

#include <algorithm>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/extras.hpp"
#include "core/grid.hpp"
#include "core/noise.hpp"
#include "core/palette.hpp"

enum class Dir : int { north = 0, east = 1, south = 2, west = 3 };

constexpr Dir turn(Dir d, int quarter_turns) { return static_cast<Dir>((static_cast<int>(d) + quarter_turns) & 3); }
constexpr Dir opposite(Dir d) { return turn(d, 2); }
constexpr int dx(Dir d) { return d == Dir::east ? 1 : d == Dir::west ? -1 : 0; }
constexpr int dz(Dir d) { return d == Dir::south ? 1 : d == Dir::north ? -1 : 0; }
constexpr std::string_view name_of(Dir d) {
    constexpr std::string_view names[]{"north", "east", "south", "west"};
    return names[static_cast<int>(d)];
}
inline constexpr Dir all_dirs[]{Dir::north, Dir::east, Dir::south, Dir::west};

inline constexpr int region_size = 512;
// The heights of every region of the invented world. A region of the real one has its own, so ask the World.
inline constexpr int bottom_y = 32;
inline constexpr int top_y = 288;  // first height above the grid
inline constexpr int sea_level = 63;

// Several similar blocks that weather a surface. Patches come from smooth noise, single odd blocks from white noise.
class Mix {
public:
    Mix() = default;
    Mix(BlockId only) : blocks_{{only, 1.0}} {}
    Mix(std::vector<std::pair<BlockId, double>> weighted) : blocks_(std::move(weighted)) {
        double total = 0;
        for (const auto& [block, weight] : blocks_) {
            total += weight;
        }
        double sum = 0;
        for (auto& [block, weight] : blocks_) {
            sum += weight / total;
            weight = sum;
        }
    }
    BlockId at(int x, int y, int z) const {
        if (blocks_.size() == 1) {
            return blocks_.front().first;
        }
        const double patch = noise3(0x51ed, x * 0.21, y * 0.21, z * 0.21);
        // The average of noise clusters round 0.5; stretching it keeps the weights roughly true.
        const double value = clamp01(((patch * 0.45 + unit_at(0x77, x, y, z) * 0.55) - 0.5) * 1.35 + 0.5);
        for (const auto& [block, upto] : blocks_) {
            if (value < upto) {
                return block;
            }
        }
        return blocks_.back().first;
    }
    BlockId main() const { return blocks_.front().first; }

private:
    std::vector<std::pair<BlockId, double>> blocks_;
};

class World {
public:
    // Holds the blocks from y `bottom` up to, but not including, `top`. Both are multiples of 16, and may be negative.
    explicit World(int region_x = 0, int region_z = 0, int bottom = bottom_y, int top = top_y)
        : x0_(region_x * region_size), z0_(region_z * region_size), bottom_(bottom), top_(top),
          grid_({region_size / 16, sections_between(bottom, top), region_size / 16}, {x0_ / 16, bottom / 16, z0_ / 16}) {}

    // The region's north-west corner.
    int x0() const { return x0_; }
    int z0() const { return z0_; }
    int bottom() const { return bottom_; }
    int top() const { return top_; }  // the first height above the grid

    bool inside(int x, int y, int z) const {
        return x >= x0_ && x < x0_ + region_size && z >= z0_ && z < z0_ + region_size && y >= bottom_ && y < top_;
    }

    BlockId get(int x, int y, int z) const { return inside(x, y, z) ? grid_.at(x - x0_, y - bottom_, z - z0_) : air; }
    void set(int x, int y, int z, BlockId block) {
        if (inside(x, y, z)) {
            grid_.at(x - x0_, y - bottom_, z - z0_) = block;
        }
    }
    void set_if_air(int x, int y, int z, BlockId block) {
        if (get(x, y, z) == air) {
            set(x, y, z, block);
        }
    }
    // Includes both corners, in any order.
    void box(int x0, int y0, int z0, int x1, int y1, int z1, const Mix& mix) {
        for (int y = std::min(y0, y1); y <= std::max(y0, y1); ++y) {
            for (int z = std::min(z0, z1); z <= std::max(z0, z1); ++z) {
                for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
                    set(x, y, z, mix.at(x, y, z));
                }
            }
        }
    }

    // What the sign, banner or lectern at this place holds. Place the block itself with set(). See src/words for easier ways.
    void write_on(int x, int y, int z, Extra what) {
        if (const auto problem = problem_with(what); !problem.empty()) {
            throw std::invalid_argument(std::string(problem));
        }
        if (inside(x, y, z)) {
            written_.insert_or_assign({x, y, z}, std::move(what));
        }
    }
    // As written; extras_of() gives what the finished region really holds.
    const std::map<Vec3, Extra, ByChunk>& written() const { return written_; }

    // Accepts names with or without states: "stone", "oak_log[axis=x]".
    BlockId id(std::string_view state) { return palette_.add("minecraft:" + std::string(state)); }
    Mix mix(std::initializer_list<std::pair<std::string_view, double>> weighted) {
        std::vector<std::pair<BlockId, double>> blocks;
        for (const auto& [name, weight] : weighted) {
            blocks.emplace_back(id(name), weight);
        }
        return Mix(std::move(blocks));
    }

    const std::string& state(BlockId block) const { return palette_.states()[block]; }
    const Palette& palette() const { return palette_; }
    const Grid& grid() const { return grid_; }

private:
    static int sections_between(int bottom, int top) {
        if (bottom % section_edge != 0 || top % section_edge != 0 || top <= bottom) {
            throw std::invalid_argument("a region's heights must be multiples of 16, the lower one first");
        }
        return (top - bottom) / section_edge;
    }

    int x0_;
    int z0_;
    int bottom_;
    int top_;
    Palette palette_;
    Grid grid_;
    std::map<Vec3, Extra, ByChunk> written_;
};
