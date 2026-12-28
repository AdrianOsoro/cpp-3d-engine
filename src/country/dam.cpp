// A dam across a river, for places where the water drops from one level to the next.
#include <algorithm>
#include <cmath>

#include "country/industry_kit.hpp"
#include "country/lines.hpp"

namespace industry {

void build_dam(World& world, const DamPlace& place) {
    // u runs along the wall and v upstream, both from the middle of the river; heights count from the lower water.
    const Works s(Frame(world, place.x, place.below, place.z, place.downstream), 1, 1, hash_at(0xda3, place.x, place.below, place.z));
    const int head = place.above - place.below, crest = head + 3, half = place.half_width + 9;
    constexpr int kTop = 5;       // width of the road along the top
    constexpr int kDeepest = 14;  // how far down the wall may have to go to find rock
    const Mix face = world.mix({{"light_gray_concrete", 5}, {"smooth_stone", 2}, {"andesite", 1}});
    const auto bulge = [&](int u) { return static_cast<int>(std::lround(7.0 * (1 - std::pow(static_cast<double>(u) / half, 2)))); };
    const int bays = std::max(1, place.half_width / 4), sluice = 2 * bays - 1;  // water runs over the middle
    const auto spills = [&](int u) { return std::abs(u) <= sluice && (u + sluice) % 4 != 3; };

    for (int u = -half; u <= half; ++u) {
        const int front = bulge(u);  // the downstream edge of the crest
        if (std::abs(u) <= place.half_width) {
            // The wall curves upstream, so the bed between it and the drop is dug out to the lower level.
            for (int v = -5; v < front + 1; ++v) {
                s.clear(u, 1, v, u, crest + 4, v);
                s.box(u, -3, v, u, 0, v, "water[level=0]");
            }
        }
        for (int y = crest; y > -kDeepest; --y) {
            // The wall leans: it grows thicker downstream towards its foot, except under the falling water.
            const int thick = std::abs(u) <= sluice ? 0 : std::max(0, crest - 3 - y) / 3;
            bool rock = y < 0;
            for (int v = front - thick; v < front + kTop; ++v) {
                rock = rock && world.state(s.get(u, y, v)).find("water") == std::string::npos && s.get(u, y, v) != air;
            }
            if (rock) {
                break;
            }
            for (int v = front - thick; v < front + kTop; ++v) {
                s.set(u, y, v, (y % 6 == 0 || std::abs(u) % 9 == 8) && v == front - thick ? Mix(world.id("smooth_stone")) : face);
            }
        }
        for (int y = crest + 1; y <= crest + 6; ++y) {
            for (int v = front; v < front + kTop; ++v) {
                s.clear(u, y, v, u, y, v);
            }
        }
        // The road on top, with walls and lamps.
        for (int v = front; v < front + kTop; ++v) {
            const bool edge = v == front || v == front + kTop - 1 || (v == bulge(u + 1) - 1) || (v == bulge(u - 1) - 1);
            s.set(u, crest, v, edge ? Mix(world.id("smooth_stone")) : s.asphalt);
        }
        for (const int v : {front, front + kTop - 1}) {
            s.set(u, crest + 1, v, u % 6 == 0 ? "polished_andesite" : "andesite_wall");
            if (u % 12 == 0) {
                s.set(u, crest + 2, v, "lantern[hanging=false]");
            }
        }
        if (spills(u)) {
            // A tunnel under the road lets the top layer of water through, and it falls clear of the wall.
            for (int v = front; v < front + kTop; ++v) {
                s.set(u, head, v, "water[level=0]");
                s.clear(u, head + 1, v, u, head + 1, v);
            }
            s.set(u, head, front - 1, "water[level=1]");
            for (int y = head - 1; y > 0; --y) {
                s.set(u, y, front - 1, "water[level=8]");
            }
            for (int v = front - 1; v >= front - 5; --v) {
                for (int y = 0; y > -4; --y) {
                    s.set(u, y, v, "water[level=0]");
                }
            }
        } else if (std::abs(u) <= sluice + 1) {
            // Piers between the falls, with the gear that lifts the gates.
            s.box(u, -3, front - 2, u, crest, front - 1, "smooth_stone");
            s.box(u, crest + 1, front + kTop - 1, u, crest + 4, front + kTop - 1, "polished_andesite");
            s.set(u, crest + 5, front + kTop - 1, "smooth_stone_slab[type=bottom]");
        }
    }
    // A tower on the water's side takes water in for the turbines.
    const int tu = sluice + 5, tv = bulge(tu) + kTop;
    s.box(tu - 2, -3, tv, tu + 2, crest + 5, tv + 3, face);
    s.clear(tu - 1, crest + 1, tv, tu + 1, crest + 4, tv + 2);
    s.box(tu - 1, crest, tv, tu + 1, crest, tv + 2, "smooth_stone");
    s.box(tu - 1, crest + 2, tv + 3, tu + 1, crest + 3, tv + 3, "light_blue_stained_glass");
    s.box(tu - 3, crest + 6, tv - 1, tu + 3, crest + 6, tv + 4, "smooth_stone_slab[type=bottom]");
    s.clear(tu, crest + 1, tv - 1, tu, crest + 3, tv - 1);
    s.set(tu, crest + 4, tv + 1, "lantern[hanging=true]");

    // The powerhouse stands on the bank at the wall's foot.
    Works p(s);
    const Hall hall{place.half_width + 2, -30, place.half_width + 13, -9, 9, Roofing::gable};
    for (int u = hall.u0 - 2; u <= hall.u1 + 2; ++u) {
        for (int v = hall.v0 - 3; v <= hall.v1 + 3; ++v) {
            for (int y = 0; y > -kDeepest && (s.get(u, y, v) == air || world.state(s.get(u, y, v)).contains("water")); --y) {
                s.set(u, y, v, "stone_bricks");
            }
            s.set(u, 1, v, "smooth_stone");
            s.clear(u, 2, v, u, 20, v);
        }
    }
    const Works q(Frame(world, place.x, place.below + 1, place.z, place.downstream), 1, 1, 0);
    p = q;
    HallLook look;
    look.wall = Mix(world.id("white_concrete"));
    look.base = Mix(world.id("stone_bricks"));
    look.stripe = Mix(world.id("light_blue_concrete"));
    look.pier = "light_gray_concrete";
    look.slab = "smooth_stone";
    look.window = "light_blue_stained_glass";
    look.roof = "polished_deepslate";
    look.bay = 5;
    p.hall(hall, look);
    p.lights_under(hall, 7);
    p.door(hall, Side::front, (hall.u0 + hall.u1) / 2);
    const int cu = (hall.u0 + hall.u1) / 2;
    for (int v = hall.v0 + 5; v < hall.v1 - 2; v += 6) {
        // Upright generators.
        p.disc(cu, v, 2.3, 1, Mix(world.id("smooth_stone")));
        p.disc(cu, v, 2.3, 2, Mix(world.id("blue_concrete")));
        p.disc(cu, v, 1.6, 3, Mix(world.id("blue_concrete")));
        p.set(cu, 4, v, "iron_block");
    }
    // Pressure pipes run down the face of the wall into it.
    for (const int u : {hall.u0 + 3, hall.u1 - 3}) {
        for (int y = head - 2; y > 2; --y) {
            const int v = bulge(u) - std::max(0, crest - 3 - y) / 3 - 1;
            s.box(u, y, v - 1, u + 1, y, v, "green_concrete");
        }
        const int low = bulge(u) - (crest - 6) / 3 - 1;
        s.box(u, 2, hall.v1 + 1, u + 1, 3, std::max(low, hall.v1 + 1), "green_concrete");
    }
}

}  // namespace industry
