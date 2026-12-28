#include "melbourne/town.hpp"

#include <algorithm>
#include <array>
#include <format>

#include "core/noise.hpp"
#include "core/settle.hpp"
#include "core/connect.hpp"
#include "melbourne/melbourne.hpp"

namespace melbourne {

Town::Town(World& world, std::uint64_t seed, std::vector<metro::Spot>* spots) : w_(&world), seed_(stream_seed(seed, "melbourne")), spots_(spots) {
    asphalt = world.mix({{"gray_concrete", 30}, {"cyan_terracotta", 1}});
    bluestone = world.mix({{"polished_andesite", 5}, {"andesite", 2}, {"stone", 1}});
    kerb = world.mix({{"polished_deepslate", 5}, {"deepslate_tiles", 1}});
    cobbles = world.mix({{"cobbled_deepslate", 4}, {"deepslate_tiles", 4}, {"deepslate_bricks", 2}, {"polished_deepslate", 1}});
    lawn = world.mix({{"grass_block[snowy=false]", 16}, {"moss_block", 1}});
    steel = world.mix({{"light_gray_concrete", 1}});
    cream = world.mix({{"smooth_sandstone", 6}, {"cut_sandstone", 1}});
    brick = world.mix({{"bricks", 7}, {"granite", 1}});
    sandstone = world.mix({{"smooth_sandstone", 5}, {"sandstone", 1}});
}

void Town::spot(std::string name, int x, int h, int z) const {
    if (spots_ != nullptr) {
        spots_->push_back({std::move(name), kX0 + x, street_level + h + 1, kZ0 + z});
    }
}

std::string stair(std::string_view family, Dir up, bool top) { return std::format("{}_stairs[facing={},half={}]", family, name_of(up), top ? "top" : "bottom"); }

void write(const metro::Kit& kit, int u, int h, int v, std::string_view words, std::string_view block) {
    struct Extra {
        char of;
        std::array<std::string_view, 5> rows;
    };
    static constexpr std::array kExtras{
        Extra{'J', {"###", "  #", "  #", "# #", "###"}}, Extra{'Q', {"###", "# #", "# #", "###", "  #"}}, Extra{'X', {"# #", "# #", " # ", "# #", "# #"}},
        Extra{'Z', {"###", "  #", " # ", "#  ", "###"}}, Extra{'&', {" # ", "# #", " # ", "# #", " ##"}}, Extra{'-', {"   ", "   ", "###", "   ", "   "}},
        Extra{'\'', {" # ", " # ", "   ", "   ", "   "}}, Extra{'.', {"   ", "   ", "   ", "   ", " # "}}};
    kit.text(u, h, v, words, block);
    for (std::size_t n = 0; n < words.size(); ++n) {
        const auto extra = std::ranges::find(kExtras, words[n], &Extra::of);
        for (int row = 0; extra != kExtras.end() && row < 5; ++row) {
            for (int column = 0; column < 3; ++column) {
                if (extra->rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] == '#') {
                    kit.put(u + static_cast<int>(n) * 4 + column, h + 4 - row, v, block);
                }
            }
        }
    }
}

void Town::lamp(int x, int z) const {
    if (!empty(x, 1, z) || !empty(x, 6, z)) {
        return;
    }
    set(x, 1, z, "polished_blackstone_wall");
    box(x, 2, z, x, 5, z, "iron_bars");
    set(x, 6, z, "lantern[hanging=false]");
    set(x, 5, z, "polished_blackstone_wall");
}

namespace {

// A cloud of leaves with an uneven edge; it only fills empty space.
void crown(const Town& t, double x, double h, double z, double wide, double high, const Mix& leaves, std::uint64_t seed) {
    const int r = static_cast<int>(std::ceil(wide)), v = static_cast<int>(std::ceil(high));
    const int cx = static_cast<int>(std::floor(x)), ch = static_cast<int>(std::floor(h)), cz = static_cast<int>(std::floor(z));
    for (int dh = -v; dh <= v; ++dh) {
        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                const double away = std::sqrt((dx * dx + dz * dz) / (wide * wide) + dh * dh / (high * high));
                if (away < 0.78 + 0.34 * unit_at(seed, cx + dx, ch + dh, cz + dz)) {
                    t.fill(cx + dx, ch + dh, cz + dz, leaves);
                }
            }
        }
    }
}

}  // namespace

void Town::plant(int x, int z, Plant kind, int h) const {
    const std::string& soil = w_->state(get(x, h, z));
    if (!empty(x, h + 1, z) || !empty(x, h + 5, z) || soil.contains("water")) {
        return;
    }
    const std::uint64_t own = hash_at(seed_ ^ 0x7ee, x, h, z);
    Rng rng(own);
    const auto leaf = [&](std::initializer_list<std::pair<std::string_view, double>> kinds) {
        std::vector<std::pair<BlockId, double>> blocks;
        for (const auto& [name, weight] : kinds) {
            blocks.emplace_back(id(std::string(name) + "_leaves[persistent=true]"), weight);
        }
        return Mix(std::move(blocks));
    };
    const auto trunk = [&](std::string_view log, int from, int to) { box(x, h + from, z, x, h + to, z, std::string(log) + "[axis=y]"); };
    if (kind == Plant::palm) {
        set(x, h, z, "grass_block[snowy=false]");
        metro::grow_palm(*w_, kX0 + x, street_level + h + 1, kZ0 + z, own);
        return;
    }
    set(x, h, z, "dirt");
    switch (kind) {
        case Plant::plane: {
            const int top = rng.pick(6, 8);
            trunk("stripped_birch_log", 1, top);
            const Mix leaves = leaf({{"oak", 5}, {"azalea", 1}});
            crown(*this, x + 0.5, h + top + 1.0, z + 0.5, rng.range(2.6, 3.3), rng.range(2.6, 3.4), leaves, own);
            break;
        }
        case Plant::elm: {
            // The trunk forks, so the crown is wider at the top than below.
            const int fork = rng.pick(5, 6), top = fork + 3;
            trunk("oak_log", 1, fork);
            const Mix leaves = leaf({{"dark_oak", 3}, {"oak", 2}});
            for (const auto& [ox, oz] : {std::pair{1, 1}, std::pair{-1, -1}, std::pair{1, -1}, std::pair{-1, 1}}) {
                set(x + ox, h + fork + 1, z + oz, "oak_wood[axis=y]");
                set(x + 2 * ox, h + fork + 2, z + 2 * oz, "oak_wood[axis=y]");
            }
            trunk("oak_log", fork + 1, top);
            crown(*this, x + 0.5, h + top + 1.0, z + 0.5, rng.range(4.0, 4.7), 2.6, leaves, own);
            crown(*this, x + 0.5, h + top + 3.0, z + 0.5, 2.8, 1.8, leaves, own ^ 5);
            break;
        }
        case Plant::gum: {
            const int top = rng.pick(9, 14);
            trunk("pale_oak_log", 1, 2);
            trunk("stripped_pale_oak_log", 3, top);
            const Mix leaves = leaf({{"acacia", 3}, {"mangrove", 2}});
            // Airy clouds at the ends of a few steep branches.
            const int boughs = rng.pick(3, 4);
            const double first = rng.range(0, 6.28);
            for (int n = 0; n < boughs; ++n) {
                const double angle = first + n * 6.28 / boughs, reach = rng.range(1.6, 3.2);
                const int from = top - rng.pick(2, 6);
                for (int s = 1; s <= 3; ++s) {
                    const int bx = x + static_cast<int>(std::lround(std::cos(angle) * reach * s / 3)), bz = z + static_cast<int>(std::lround(std::sin(angle) * reach * s / 3));
                    set(bx, h + from + s, bz, "stripped_pale_oak_wood[axis=y]");
                }
                crown(*this, x + 0.5 + std::cos(angle) * reach, h + from + 4.0, z + 0.5 + std::sin(angle) * reach, rng.range(1.7, 2.3), 1.3, leaves, own + static_cast<std::uint64_t>(n));
            }
            crown(*this, x + 0.5, h + top + 1.0, z + 0.5, 2.2, 1.6, leaves, own ^ 9);
            break;
        }
        case Plant::fig: {
            // Moreton Bay figs: thick buttressed trunks under a huge dark dome.
            box(x, h + 1, z, x + 1, h + 5, z + 1, "jungle_wood[axis=y]");
            for (const auto& [ox, oz] : {std::pair{-1, 0}, std::pair{2, 1}, std::pair{0, 2}, std::pair{1, -1}}) {
                fill(x + ox, h + 1, z + oz, "jungle_wood[axis=y]");
            }
            const Mix leaves = leaf({{"jungle", 2}, {"dark_oak", 3}});
            crown(*this, x + 1.0, h + 7.0, z + 1.0, 5.6, 3.0, leaves, own);
            break;
        }
        default: {
            const int top = rng.pick(3, 4);
            trunk("oak_log", 1, top);
            crown(*this, x + 0.5, h + top + 1.0, z + 0.5, 2.0, 1.9, leaf({{"oak", 3}, {"azalea", 2}}), own);
        }
    }
}

void Town::trees(const Block& b, Plant kind, int apart, const std::function<bool(int, int)>& free) const {
    for (int gz = b.z0 / apart; gz <= b.z1 / apart; ++gz) {
        for (int gx = b.x0 / apart; gx <= b.x1 / apart; ++gx) {
            const std::uint64_t own = hash_at(seed_ ^ 0x7ef, gx, static_cast<int>(kind), gz);
            const int x = gx * apart + static_cast<int>(own % static_cast<std::uint64_t>(apart)), z = gz * apart + static_cast<int>(own / 64 % static_cast<std::uint64_t>(apart));
            if (x >= b.x0 && x <= b.x1 && z >= b.z0 && z <= b.z1 && free(x, z)) {
                plant(x, z, kind);
            }
        }
    }
}

}  // namespace melbourne

void generate_melbourne(World& world, const Atlas& atlas, std::vector<metro::Spot>* spots) {
    using namespace melbourne;
    const Town t(world, atlas.seed(), spots);
    lay_ground(t);
    lay_streets(t);
    build_river(t);
    build_station(t);
    build_square(t);
    build_north(t);
    build_east(t);
    build_docklands(t);
    build_centre(t);
    furnish_streets(t);
    settle_plants(world);
    connect_blocks(world);
}
