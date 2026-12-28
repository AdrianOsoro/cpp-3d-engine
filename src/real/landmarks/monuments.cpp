// Statues, fountains, memorials and works of art where the map has them.
#include <cmath>
#include <string_view>

#include "real/landmarks/pieces.hpp"

namespace real::built {

namespace {

struct Place {
    World& world;
    int x, y, z;  // y: the ground
    void put(int east, int h, int south, std::string_view block) const { world.set(x + east, y + h, z + south, world.id(block)); }
};

// A bronze figure a little over life size. `out` is where it looks.
void figure(const Place& p, int h, Dir out, const std::string& age) {
    const std::string cut = "waxed_" + age + "_cut_copper";
    const Dir side = turn(out, 1);
    p.put(0, h, 0, cut);
    p.put(0, h + 1, 0, "waxed_" + age + "_copper");
    p.put(dx(side), h + 1, dz(side), stair(cut, opposite(side), true));
    p.put(-dx(side), h + 1, -dz(side), stair(cut, side, true));
    p.put(0, h + 2, 0, slab(cut));
}

void statue(const Place& p, Dir out, std::uint64_t seed) {
    const std::string stone = seed % 3 == 0 ? "polished_granite" : seed % 3 == 1 ? "polished_andesite" : "polished_deepslate";
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            p.put(a, 1, b, slab(stone));
        }
    }
    for (int h = 1; h <= 3; ++h) {
        p.put(0, h, 0, stone);
    }
    figure(p, 4, out, seed % 2 == 0 ? "weathered" : "exposed");
}

void fountain(const Place& p, std::uint64_t seed) {
    constexpr int kRadius = 3;
    for (int a = -kRadius; a <= kRadius; ++a) {
        for (int b = -kRadius; b <= kRadius; ++b) {
            const double off = std::hypot(a, b);
            if (off <= kRadius + 0.3) {
                p.put(a, 0, b, "smooth_stone");
                p.put(a, 1, b, off > kRadius - 0.9 ? "smooth_sandstone" : "water[level=0]");
            }
        }
    }
    const std::string stone = seed % 2 == 0 ? "smooth_quartz" : "polished_granite";
    for (int h = 1; h <= 3; ++h) {
        p.put(0, h, 0, stone);
    }
    for (const Dir d : all_dirs) {
        p.put(dx(d), 3, dz(d), slab(stone, true));
    }
    p.put(0, 4, 0, slab(stone));
}

void memorial(const Place& p, std::uint64_t seed) {
    const std::string stone = seed % 2 == 0 ? "polished_granite" : "polished_diorite";
    for (int a = -1; a <= 1; ++a) {
        for (int b = -1; b <= 1; ++b) {
            p.put(a, 1, b, stone);
        }
    }
    const int high = 3 + static_cast<int>(seed / 7 % 4);
    for (int h = 2; h <= high; ++h) {
        p.put(0, h, 0, stone);
    }
    p.put(0, high + 1, 0, slab(stone));
}

void artwork(const Place& p, std::uint64_t seed) {
    static constexpr std::string_view kColours[]{"red_concrete", "yellow_concrete", "blue_concrete", "white_concrete", "waxed_weathered_copper", "iron_block"};
    const std::string_view colour = kColours[seed % std::size(kColours)];
    p.put(0, 0, 0, "smooth_stone");
    p.put(0, 1, 0, "polished_andesite");
    int a = 0, b = 0;
    for (int h = 2; h <= 5; ++h) {
        p.put(a, h, b, colour);
        const Dir d = static_cast<Dir>(seed >> (h * 2) & 3);
        if (h % 2 == 1 && std::abs(a + dx(d)) <= 1 && std::abs(b + dz(d)) <= 1) {
            a += dx(d), b += dz(d);
            p.put(a, h, b, colour);
        }
    }
}

}  // namespace

void build_monuments(World& world, const Tile& tile, const Field& field, std::vector<SignText>*) {
    for (const Spot& s : tile.spots) {
        if (s.kind != SpotKind::statue && s.kind != SpotKind::fountain && s.kind != SpotKind::memorial && s.kind != SpotKind::artwork) {
            continue;
        }
        const int x = static_cast<int>(std::floor(s.at.x)), z = static_cast<int>(std::floor(s.at.z)), reach = s.kind == SpotKind::fountain ? 3 : 1;
        bool room = true;
        for (int a = -reach; a <= reach; ++a) {
            for (int b = -reach; b <= reach; ++b) {
                room = room && field.known(x + a, z + b) && field.owner(x + a, z + b) == -1 && field.street(x + a, z + b) > 0;
            }
        }
        if (!room) {
            continue;
        }
        const Place p{world, x, ground_y(tile, x, z), z};
        const std::uint64_t seed = stream_seed(static_cast<std::uint64_t>(s.id), "monument");
        Dir out = Dir::south;  // it looks to the nearest street
        float nearest = Field::kFarAway;
        for (const Dir d : all_dirs) {
            if (const float off = field.street(x + 4 * dx(d), z + 4 * dz(d)); off < nearest) {
                nearest = off;
                out = d;
            }
        }
        switch (s.kind) {
            case SpotKind::statue: statue(p, out, seed); break;
            case SpotKind::fountain: fountain(p, seed); break;
            case SpotKind::memorial: memorial(p, seed); break;
            default: artwork(p, seed); break;
        }
    }
}

}  // namespace real::built
