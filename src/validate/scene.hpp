// A region together with what is known about its blocks, shared by all the checks that work on any region.
#pragma once

#include <vector>

#include "city/plan.hpp"
#include "core/world.hpp"
#include "validate/blocks.hpp"
#include "validate/validate.hpp"

struct Scene {
    Scene(const World& world, const BlockBook& book) : w(world), blocks(blocks_of(world.palette(), book)) {}
    const Block& at(int x, int y, int z) const { return blocks[w.get(x, y, z)]; }  // air outside the region
    bool inside(int x, int y, int z) const { return w.inside(x, y, z); }
    int x1() const { return w.x0() + region_size; }
    int z1() const { return w.z0() + region_size; }

    // Visits every cell that is not air, section by section; most of a region is empty sky, which costs next to nothing.
    template <typename Visit>
    void each_block(Visit visit) const {
        const Vec3 count = w.grid().sections();
        for (int sz = 0; sz < count.z; ++sz) {
            for (int sx = 0; sx < count.x; ++sx) {
                for (int sy = 0; sy < count.y; ++sy) {
                    const ConstSection cells = w.grid().section(sx, sy, sz);
                    BlockId any = air;
                    for (const BlockId cell : cells) {
                        any |= cell;
                    }
                    if (any == air) {
                        continue;
                    }
                    for (int i = 0; i < static_cast<int>(section_cells); ++i) {
                        if (const BlockId id = cells[static_cast<std::size_t>(i)]; id != air) {
                            visit(w.x0() + sx * section_edge + (i & 15), bottom_y + sy * section_edge + (i >> 8), w.z0() + sz * section_edge + (i >> 4 & 15), id);
                        }
                    }
                }
            }
        }
    }

    const World& w;
    std::vector<Block> blocks;
};

// Every check adds what it finds to `out`, in world coordinates.

// Names and properties the game would refuse.
void check_states(const Scene& scene, const BlockBook& book, std::vector<Problem>& out);
// Blocks that would fall, pop off, decay, dry out, weather or grow in the live game, and halves without their other half.
void check_still(const Scene& scene, std::vector<Problem>& out);
// Water and lava that would run out into the open.
void check_fluids(const Scene& scene, std::vector<Problem>& out);
// Anything in the region's top layer has probably been cut off there.
void check_top(const Scene& scene, std::vector<Problem>& out);
// Streets, freeways and tunnels need lamps, rooms need light, and ice and snow must not be lit so brightly that they melt.
void check_light(const Scene& scene, const Layout& layout, std::vector<Problem>& out);
// Road surfaces: complete, without steps, clear above, and leading somewhere. From the builders' notes.
void check_roads(const Scene& scene, std::vector<Problem>& out);
