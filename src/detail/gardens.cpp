#include "detail/gardens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

#include "core/noise.hpp"

namespace {

// One plot in its own coordinates: a goes along the back of the house, b away from it.
struct Plot {
    World& w;
    int x0, z0;  // the corner where a = b = 0
    Dir away;    // from the house
    int width, depth, y;

    int x(int a, int b) const { return x0 + dx(away) * b + dx(turn(away, 1)) * a; }
    int z(int a, int b) const { return z0 + dz(away) * b + dz(turn(away, 1)) * a; }
    void put(int a, int h, int b, std::string_view what) const { w.set(x(a, b), y + h, z(a, b), w.id(what)); }
    bool edge(int a, int b) const { return a == 0 || a == width - 1 || b == depth - 1; }
};

void fence(const Plot& p, std::string_view kind, int gate) {
    for (int b = 0; b < p.depth; ++b) {
        for (int a = 0; a < p.width; ++a) {
            if (!p.edge(a, b)) {
                continue;
            }
            const bool way_in = b == p.depth - 1 && a == gate;
            if (way_in) {
                if (kind != "hedge") {
                    p.put(a, 1, b, std::format("oak_fence_gate[facing={},open=true,in_wall=false,powered=false]", name_of(p.away)));
                }
                continue;
            }
            p.put(a, 1, b, kind == "hedge" ? "dark_oak_leaves[persistent=true]" : kind);
            if (kind == "hedge" && b == p.depth - 1 && (a == 0 || a == p.width - 1 || std::abs(a - gate) == 1)) {
                p.put(a, 2, b, "dark_oak_leaves[persistent=true]");  // piers of clipped hedge at the corners and the gate
            }
        }
    }
}

void noble_garden(const Plot& p, int gate, Rng& rng) {
    static constexpr std::array flowers{"red_tulip", "white_tulip", "pink_tulip", "allium", "blue_orchid", "lily_of_the_valley", "cornflower", "oxeye_daisy"};
    fence(p, "hedge", gate);
    const std::string_view one = rng.of(flowers), two = rng.of(flowers);
    const int middle = p.depth / 2;
    for (int b = 0; b < p.depth - 1; ++b) {
        for (int a = 1; a < p.width - 1; ++a) {
            if (a == gate || b == 0 || b == middle) {
                p.put(a, 0, b, (a + b) % 3 == 0 ? "polished_andesite" : "stone_bricks");
            } else {
                p.put(a, 0, b, "grass_block[snowy=false]");
                p.put(a, 1, b, (a + b) % 2 == 0 ? one : two);
            }
        }
    }
    // In the middle of the crossing paths: a sundial, an urn or a clipped yew.
    if (p.depth >= 5 && gate + 1 < p.width - 1) {
        switch (rng.pick(0, 2)) {
            case 0:
                p.put(gate + 1, 1, middle, "chiseled_quartz_block");
                p.put(gate + 1, 2, middle, "waxed_lightning_rod[facing=up]");
                break;
            case 1:
                p.put(gate + 1, 1, middle, "quartz_pillar[axis=y]");
                p.put(gate + 1, 2, middle, "potted_flowering_azalea_bush");
                break;
            default:
                for (int h = 1; h <= 3; ++h) {
                    p.put(gate + 1, h, middle, "azalea_leaves[persistent=true]");
                }
        }
    }
    if (p.width > 6) {
        // A bench against the house.
        const int a = gate > p.width / 2 ? 2 : p.width - 3;
        p.put(a, 1, 0, std::format("quartz_stairs[facing={},half=bottom]", name_of(opposite(p.away))));
    }
}

void vegetables(const Plot& p, int gate, bool poor, Rng& rng) {
    static constexpr std::array crops{"wheat[age=7]", "carrots[age=7]", "potatoes[age=7]", "beetroots[age=3]", "wheat[age=4]"};
    fence(p, poor ? "spruce_fence" : "oak_fence", gate);
    for (int a = 1; a < p.width - 1; ++a) {
        const std::string_view crop = rng.of(crops);
        for (int b = 0; b < p.depth - 1; ++b) {
            // Every bed lies within four blocks of a water hole, or it would dry out. A trapdoor keeps feet out of it.
            const bool hole = b == p.depth / 2 && (a % 8 == 4 || (a == p.width - 2 && a % 8 < 4));
            if (hole) {
                p.put(a, 0, b, "water[level=0]");
                p.put(a, 1, b, "oak_trapdoor[facing=north,half=bottom,open=false]");
            } else if (b == 0 || a == gate || (a - gate) % 3 == 0) {
                p.put(a, 0, b, "dirt_path");
            } else {
                p.put(a, 0, b, "farmland[moisture=7]");
                if (!rng.chance(poor ? 0.15 : 0.04)) {
                    p.put(a, 1, b, crop);
                }
            }
        }
    }
    // Something at the back wall, and a scarecrow if there is room.
    static constexpr std::array things{"composter[level=5]", "barrel[facing=up]", "hay_block[axis=y]", "water_cauldron[level=2]"};
    const int corner = gate > p.width / 2 ? 1 : p.width - 2;
    p.put(corner, 1, 0, rng.of(things));
    if (p.depth >= 5 && p.width >= 7) {
        const int a = gate > p.width / 2 ? 2 : p.width - 3;
        if (a != gate) {
            p.put(a, 0, p.depth - 2, "coarse_dirt");
            p.put(a, 1, p.depth - 2, "oak_fence");
            p.put(a, 2, p.depth - 2, "hay_block[axis=y]");
            p.put(a, 3, p.depth - 2, std::format("carved_pumpkin[facing={}]", name_of(p.away)));
        }
    }
}

}  // namespace

void plant_gardens(World& world, CityPlan& plan, std::uint64_t seed) {
    const std::uint64_t stream = stream_seed(seed, "gardens");
    for (const Lot& lot : plan.lots) {
        Rng rng(hash_at(stream, lot.x0, lot.y, lot.z0));
        if (lot.district == District::docks && rng.chance(0.5)) {
            continue;
        }
        const Dir away = opposite(lot.front);
        const Dir along = turn(away, 1);
        Plot p{world, 0, 0, away, lot.width(), 0, 0};
        p.x0 = (away == Dir::east ? lot.x1 + 1 : away == Dir::west ? lot.x0 - 1 : dx(along) > 0 ? lot.x0 : lot.x1);
        p.z0 = (away == Dir::south ? lot.z1 + 1 : away == Dir::north ? lot.z0 - 1 : dz(along) > 0 ? lot.z0 : lot.z1);
        for (int depth = 7; depth >= 3 && p.depth == 0; --depth) {
            // The whole plot must be open ground that needs little levelling.
            int low = 1000, high = 0;
            bool open = true;
            for (int b = 0; b < depth && open; ++b) {
                for (int a = 0; a < p.width && open; ++a) {
                    const int x = p.x(a, b), z = p.z(a, b);
                    open = Map<int>::inside(x, z) && plan.use(x, z) == Use::open && plan.wall_distance(x, z) > 5;
                    if (open) {
                        low = std::min(low, plan.ground(x, z));
                        high = std::max(high, plan.ground(x, z));
                        open = world.get(x, high + 1, z) == air && world.get(x, high + 2, z) == air && world.get(x, high + 3, z) == air;
                    }
                }
            }
            if (open && high - low <= 3) {
                p.depth = depth;
                p.y = (low + high + 1) / 2;
            }
        }
        if (p.depth == 0) {
            continue;
        }
        const Mix bank = world.mix({{"cobblestone", 3}, {"mossy_cobblestone", 2}, {"stone_bricks", 1}});
        for (int b = 0; b < p.depth; ++b) {
            for (int a = 0; a < p.width; ++a) {
                const int x = p.x(a, b), z = p.z(a, b);
                for (int y = plan.ground(x, z); y <= p.y; ++y) {
                    world.set(x, y, z, p.edge(a, b) ? bank.at(x, y, z) : world.id("dirt"));
                }
                for (int y = p.y + 1; y <= p.y + 4; ++y) {
                    if (y <= plan.ground(x, z)) {
                        world.set(x, y, z, air);
                    }
                }
                plan.use(x, z) = Use::apron;
                plan.height(x, z) = static_cast<float>(p.y);
            }
        }
        const int gate = rng.pick(2, p.width - 3);
        if (lot.district == District::nobles || lot.district == District::cathedral) {
            noble_garden(p, gate, rng);
        } else {
            vegetables(p, gate, lot.district == District::slums, rng);
        }
    }
}
