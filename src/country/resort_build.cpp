#include "country/resort_build.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>

#include "building/frame.hpp"
#include "building/house.hpp"
#include "country/boats.hpp"
#include "country/dog_beach.hpp"
#include "country/wild.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kFade = 30;          // how far the levelled ground takes to become the natural land again
constexpr int kBeachY = sea_level + 2;
constexpr int kBuoys = 25;         // from the water's edge out to the line of buoys
constexpr int kWheel = 12;         // radius of the ferris wheel
constexpr double kTau = 2 * std::numbers::pi;

struct Paint {
    std::string_view one, two;
};
constexpr std::array kPaints{Paint{"red", "white"}, Paint{"light_blue", "white"}, Paint{"yellow", "white"}, Paint{"orange", "white"}, Paint{"lime", "yellow"}, Paint{"cyan", "white"}, Paint{"pink", "white"}, Paint{"blue", "yellow"}};

// Which column of the resort's own grid a place in the world is.
struct Local {
    int u, v;
};
Local local_of(const Resort& r, int x, int z) {
    const int ox = x - r.x, oz = z - r.z;
    const Dir right = turn(r.sea, 3);
    return {ox * dx(right) + oz * dz(right), -(ox * dx(r.sea) + oz * dz(r.sea))};
}

int shore_at(const Resort& r, int u) { return r.shore[static_cast<std::size_t>(std::clamp(u, 0, r.length - 1))]; }
bool in_marina(const Resort& r, int u) { return u >= r.marina_from && u <= r.marina_to; }

class Builder {
public:
    Builder(World& world, const Resort& r)
        : w_(world), r_(r), f_(world, r.x, 0, r.z, r.sea), rng_(r.seed), paint_(rng_.of(kPaints)), winter_(r.kind == ResortKind::winter_harbour),
          city_(r.kind == ResortKind::city_beach) {
        wood_ = winter_ ? "spruce" : city_ ? "birch" : rng_.chance(0.5) ? "oak" : "birch";
    }

    void build() {
        sand();
        promenade();
        if (r_.marina_to > r_.marina_from) {
            marina();
        }
        if (!winter_) {
            swimming();
        }
        for (const Zone& zone : r_.zones) {
            const Local a = local_of(r_, zone.x0, zone.z0), b = local_of(r_, zone.x1, zone.z1);
            const int u0 = std::min(a.u, b.u), u1 = std::max(a.u, b.u), v0 = std::min(a.v, b.v), v1 = std::max(a.v, b.v);
            switch (zone.kind) {
                case ZoneKind::hotel: hotel(u0, v0, u1, v1); break;
                case ZoneKind::cafe: cafe(u0, v0); break;
                case ZoneKind::kiosk: kiosk(u0, v0); break;
                case ZoneKind::huts: huts(u0, u1, v0); break;
                case ZoneKind::garden: garden(u0, v0, u1, v1); break;
                case ZoneKind::car_park: car_park(u0, v0, u1, v1); break;
                case ZoneKind::volleyball: volleyball(u0, v0, u1, v1); break;
                default: break;
            }
        }
        backyard();
        if (r_.pier_at > 0) {
            pier();
        }
        winter_ ? winter_beach() : beach_life();
    }

private:
    template <typename What>
    void put(int u, int y, int v, const What& what) {
        f_.put(u, y, v, what);
    }
    void fill(int u0, int y0, int v0, int u1, int y1, int v1, const Mix& what) {
        for (int y = y0; y <= y1; ++y) {
            for (int v = v0; v <= v1; ++v) {
                for (int u = u0; u <= u1; ++u) {
                    f_.put(u, y, v, what);
                }
            }
        }
    }
    void fill(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view what) { fill(u0, y0, v0, u1, y1, v1, Mix(w_.id(what))); }
    bool open(int u, int y, int v) const { return f_.get(u, y, v) == air; }
    std::string wool(std::string_view colour) const { return std::string(colour) + "_wool"; }
    std::string stair(std::string_view family, Side facing, bool top = false) const {
        return f_.facing(std::string(family) + "_stairs", facing, top ? "half=top" : "half=bottom");
    }
    std::string slab(std::string_view family, bool top = false) const { return std::string(family) + (top ? "_slab[type=top]" : "_slab[type=bottom]"); }

    // Marks what is taken on the sand, so things do not run into each other.
    bool claim(int u0, int v0, int u1, int v1) {
        for (const auto& [a, b, c, d] : taken_) {
            if (u0 <= c && u1 >= a && v0 <= d && v1 >= b) {
                return false;
            }
        }
        taken_.push_back({u0, v0, u1, v1});
        return true;
    }
    // On dry sand of the usual height all over?
    bool level_sand(int u0, int v0, int u1, int v1, int y) const {
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                if (u < r_.beach_from || u > r_.beach_to || !open(u, y + 1, v) || f_.get(u, y, v) != sand_id_) {
                    return false;
                }
            }
        }
        return true;
    }
    int sand_y(int u, int v) const {
        int y = kBeachY + 1;
        while (y > sea_level - 12 && f_.get(u, y, v) != sand_id_ && f_.get(u, y, v) != wet_id_) {
            --y;
        }
        return y;
    }

    void sand() {
        sand_id_ = w_.id("sand");
        wet_id_ = w_.id("sandstone");
        const Mix wet = w_.mix({{"sand", 4}, {"sandstone", 2}}), bed = w_.mix({{"sand", 1}});
        for (int u = r_.beach_from; u <= r_.beach_to; ++u) {
            const int edge = shore_at(r_, u);
            for (int v = edge - kBuoys - 4; v < r_.promenade; ++v) {
                int y = kPromenadeY + 1;
                while (y > bottom_y && (open(u, y, v) || f_.get(u, y, v) == w_.id("water[level=0]"))) {
                    --y;
                }
                put(u, y, v, v >= edge && v < edge + 4 ? wet : bed);
                put(u, y - 1, v, "sandstone");
            }
        }
    }

    void promenade() {
        const int p = r_.promenade;
        const Mix boards = w_.mix({{wood_ + "_planks", 6}, {"stripped_" + wood_ + "_wood[axis=" + (dx(f_.dir(Side::right)) != 0 ? "x" : "z") + "]", 1}});
        const Mix wall = w_.mix({{"smooth_sandstone", 3}, {"cut_sandstone", 1}}), wall_cold = w_.mix({{"stone_bricks", 4}, {"andesite", 1}});
        const BlockId light = w_.id(city_ ? "polished_diorite" : "smooth_sandstone"), dark = w_.id(city_ ? "polished_deepslate" : "polished_granite");
        const std::string rail = city_ ? "iron_bars" : wood_ + "_fence", post = city_ ? "diorite_wall" : wood_ + "_fence";
        // The whole row behind the beach is made ground.
        for (int u = 0; u < r_.length; ++u) {
            for (int v = p; v <= r_.back; ++v) {
                put(u, kPromenadeY, v, "grass_block[snowy=false]");
            }
        }
        for (int u = 0; u < r_.length; ++u) {
            for (int y = sea_level - 1; y < kPromenadeY; ++y) {
                put(u, y, p, winter_ ? wall_cold : wall);
            }
            put(u, kPromenadeY, p, winter_ ? "polished_andesite" : "smooth_quartz");
            for (int v = 1; v < kPromenadeWidth; ++v) {
                if (city_) {
                    // Black and white waves, as on the great city beaches.
                    const double wave = std::sin(u * kTau / 14) * 1.3 + v;
                    put(u, kPromenadeY, p + v, static_cast<int>(std::floor(wave / 1.7 + 10)) % 2 == 0 ? light : dark);
                } else {
                    put(u, kPromenadeY, p + v, boards);
                }
            }
            put(u, kPromenadeY, p + kPromenadeWidth, winter_ ? "polished_andesite" : "smooth_sandstone");
            const int step = (u + 9) % 20;
            if (step < 3 && u > 2 && u < r_.length - 3) {
                const bool quay = in_marina(r_, u);
                put(u, kPromenadeY - 1, p - 2, stair(winter_ ? "stone_brick" : "smooth_sandstone", Side::back));
                put(u, kPromenadeY - 1, p - 1, winter_ ? "stone_bricks" : "smooth_sandstone");
                put(u, kPromenadeY, p - 1, stair(winter_ ? "stone_brick" : "smooth_sandstone", Side::back));
                if (!quay) {
                    taken_.push_back({u, p - 5, u, p});
                }
            } else {
                put(u, kPromenadeY + 1, p, u % 5 == 0 ? post : rail);
            }
            const bool pier_mouth = r_.pier_at > 0 && std::abs(u - r_.pier_at) <= 3;
            if (pier_mouth) {
                put(u, kPromenadeY + 1, p, "air");
            } else if (u % 14 == 5) {
                lamp(u, p + 1);
            } else if (u % 14 == 11 || u % 14 == 12) {
                put(u, kPromenadeY + 1, p + 1, stair(wood_, Side::back));
            } else if (u % 14 == 13) {
                put(u, kPromenadeY + 1, p + 1, "cauldron");  // a litter bin
            }
        }
    }

    void lamp(int u, int v) {
        const int y = kPromenadeY + 1;
        if (city_) {
            for (int k = 0; k <= 4; ++k) {
                put(u, y + k, v, k == 0 ? "polished_deepslate_wall" : "iron_bars");
            }
            put(u, y + 5, v, "sea_lantern");
            put(u, y + 6, v, slab("smooth_quartz"));
        } else {
            for (int k = 0; k <= 3; ++k) {
                put(u, y + k, v, wood_ + "_fence");
            }
            put(u, y + 4, v, "lantern[hanging=false]");
        }
    }

    void parasol(int u, int y, int v, std::string_view one, std::string_view two) {
        put(u, y, v, wood_ + "_fence");
        put(u, y + 1, v, wood_ + "_fence");
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                put(u + a, y + 2, v + b, wool((a + b) % 2 == 0 ? one : two));
            }
        }
        put(u, y + 3, v, std::string(two) + "_carpet");
    }

    void beach_life() {
        const int p = r_.promenade;
        dog_beach();
        // Lifeguards first: they need a clear view.
        for (int u = r_.beach_from + 24; u < r_.beach_to - 14; u += 52) {
            const int v = shore_at(r_, u) + 9;
            if (claim(u - 2, v - 2, u + 3, v + 4)) {
                lifeguard(u, v);
            }
        }
        for (int i = 0; i < 2; ++i) {
            const int u = rng_.pick(r_.beach_from + 6, r_.beach_to - 10), v = p - 5;
            if (claim(u - 1, v - 1, u + 4, v + 2)) {
                showers(u, v);
            }
        }
        surf_rack();
        beached_boats();
        // Rows of loungers in pairs under parasols, thinner towards the ends.
        for (int v = p - 7; v > p - kBeachRows; v -= 5) {
            for (int u = r_.beach_from + 4; u < r_.beach_to - 4; u += 6) {
                const double middle = std::abs(2.0 * (u - r_.beach_from) / (r_.beach_to - r_.beach_from) - 1);
                const int uu = u + rng_.pick(0, 1), vv = v + rng_.pick(-1, 0);
                const double roll = rng_.unit();
                if (vv - 3 < shore_at(r_, uu) + 4 || !claim(uu - 1, vv - 2, uu + 3, vv + 1)) {
                    continue;
                }
                const int y = kBeachY;
                if (!level_sand(uu - 1, vv - 2, uu + 3, vv + 1, y)) {
                    continue;
                }
                const std::string_view towel = rng_.of(kPaints).one;
                if (roll < 0.78 - 0.3 * middle) {
                    parasol(uu + 1, y + 1, vv + 1, rng_.chance(0.75) ? paint_.one : towel, paint_.two);
                    for (const int a : {0, 2}) {
                        put(uu + a, y + 1, vv, stair("smooth_quartz", Side::back));
                        put(uu + a, y + 1, vv - 1, slab("smooth_quartz"));
                    }
                } else if (roll < 0.93) {
                    for (int a = 0; a <= 2; a += 2) {
                        const std::string cloth = std::string(rng_.of(kPaints).one) + "_carpet";
                        put(uu + a, y + 1, vv, cloth);
                        put(uu + a, y + 1, vv - 1, cloth);
                    }
                    if (rng_.chance(0.4)) {
                        put(uu + 1, y + 1, vv, "barrel[facing=up,open=false]");  // a cool box
                    }
                }
            }
        }
        // Sandcastles near the water.
        for (int i = 0; i < 6; ++i) {
            const int u = rng_.pick(r_.beach_from + 4, r_.beach_to - 6), v = shore_at(r_, u) + rng_.pick(5, 7), y = sand_y(u, v);
            if (level_sand(u - 1, v - 1, u + 3, v + 3, y) && claim(u - 1, v - 1, u + 3, v + 3)) {
                for (int a = 0; a <= 2; ++a) {
                    for (int b = 0; b <= 2; ++b) {
                        const bool corner = a != 1 && b != 1;
                        put(u + a, y + 1, v + b, corner ? "cut_sandstone" : a == 1 && b == 1 ? "chiseled_sandstone" : "sandstone_wall");
                        if (corner) {
                            put(u + a, y + 2, v + b, "sandstone_wall");
                        }
                    }
                }
                put(u + 1, y + 2, v + 1, rng_.chance(0.5) ? "red_candle[candles=1,lit=false,waterlogged=false]" : "sandstone_wall");
            }
        }
    }

    // See dog_beach.hpp. Claimed before anything else, so that no towel lies where dogs dig.
    void dog_beach() {
        const auto dogs = dog_beach_in(r_);
        if (!dogs) {
            return;
        }
        claim(std::min(dogs->u0, dogs->fence), shore_at(r_, dogs->u0) - 4, std::max(dogs->u1, dogs->fence), r_.promenade - 1);
        const auto stand = [&](int u, int v, const std::string& what) {
            if (level_sand(u, v, u, v, kBeachY)) {
                put(u, kBeachY + 1, v, what);
                return true;
            }
            return false;
        };
        // Weathered posts of different heights with a rail between them.
        const std::string trunk = "stripped_spruce_wood[axis=y]";
        for (int v = dogs->v0; v < r_.promenade; ++v) {
            if (v == dogs->gate || v == dogs->gate + 1) {
                continue;
            }
            const bool post = (v - dogs->v0) % 4 == 0 || v == dogs->gate - 1 || v == dogs->gate + 2;
            if (stand(dogs->fence, v, post ? trunk : "spruce_fence") && post && (v == dogs->gate - 1 || v == dogs->gate + 2)) {
                put(dogs->fence, kBeachY + 2, v, trunk);
                put(dogs->fence, kBeachY + 3, v, trunk);
            }
        }
        // Over the gate a great white bone.
        if (f_.get(dogs->fence, kBeachY + 3, dogs->gate - 1) != air && f_.get(dogs->fence, kBeachY + 3, dogs->gate + 2) != air) {
            const std::string bone = f_.axis("bone_block", Side::back);
            for (int k = -1; k <= 2; ++k) {
                put(dogs->fence, kBeachY + 4, dogs->gate + k, bone);
            }
            for (const int k : {-2, 3}) {
                put(dogs->fence, kBeachY + 4, dogs->gate + k, slab("smooth_quartz", true));
                put(dogs->fence, kBeachY + 5, dogs->gate + k, slab("smooth_quartz"));
            }
        }
        // Water to drink by the gate, a trunk washed ashore to jump over, and another to sit on.
        const int inward = dogs->fence > dogs->u1 ? -1 : 1;
        stand(dogs->fence + inward, dogs->gate + 3, "flower_pot");
        stand(dogs->fence + inward, dogs->gate + 4, "flower_pot");
        const int middle = (dogs->u0 + dogs->u1) / 2, half = (dogs->v0 + dogs->gate) / 2;
        for (int k = 0; k < 4; ++k) {
            stand(middle - 3 + k, half, f_.axis("stripped_birch_wood", Side::right));
            stand(dogs->fence + inward * 13, dogs->gate - 2 + k, f_.axis("stripped_spruce_wood", Side::back));
        }
    }

    void lifeguard(int u, int v) {
        const int y = sand_y(u, v) + 1;
        for (const int a : {-1, 1}) {
            for (const int b : {-1, 1}) {
                for (int k = 0; k <= 2; ++k) {
                    put(u + a, y + k, v + b, wood_ + "_fence");
                }
            }
        }
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                put(u + a, y + 3, v + b, "birch_planks");
                const bool front = b == -1;
                put(u + a, y + 4, v + b, a == 0 ? "air" : front ? "birch_fence" : "white_concrete");
                put(u + a, y + 5, v + b, a == 0 || front ? "air" : "red_concrete");
                put(u + a, y + 7, v + b, a == 0 ? "red_concrete" : slab("smooth_quartz"));
                put(u + a, y + 6, v + b, a != 0 ? (b == 0 ? "white_concrete" : "birch_fence") : "air");
            }
        }
        put(u, y + 4, v, stair("birch", Side::back));
        put(u, y + 4, v - 1, "birch_fence");
        // Up from behind.
        for (int k = 0; k <= 2; ++k) {
            put(u, y + k, v + 1, "birch_planks");
            put(u, y + k, v + 2, f_.facing("ladder", Side::back, "waterlogged=false"));
        }
        put(u, y + 3, v + 2, f_.facing("ladder", Side::back, "waterlogged=false"));
        put(u, y + 8, v, "birch_fence");
        put(u, y + 9, v, "birch_fence");
        put(u + 1, y + 9, v, "red_wool");
        put(u + 1, y + 8, v, "yellow_wool");
    }

    void showers(int u, int v) {
        for (int a = 0; a <= 3; ++a) {
            for (int b = 0; b <= 1; ++b) {
                put(u + a, kBeachY, v + b, "smooth_stone");
            }
            if (a % 2 == 0) {
                for (int k = 1; k <= 3; ++k) {
                    put(u + a, kBeachY + k, v + 1, "diorite_wall");
                }
                put(u + a, kBeachY + 3, v, f_.facing("iron_trapdoor", Side::front, "half=top,open=false,powered=false,waterlogged=false"));
            }
        }
    }

    void surf_rack() {
        const int u = r_.beach_to - 14, v = r_.promenade - 6;
        if (!level_sand(u, v, u + 8, v, kBeachY) || !claim(u, v - 1, u + 8, v + 1)) {
            return;
        }
        static constexpr std::array kBoards{"orange", "light_blue", "yellow", "magenta", "lime", "red"};
        for (int a = 0; a <= 8; a += 2) {
            const std::string pane = std::string(rng_.of(kBoards)) + "_stained_glass_pane";
            put(u + a, kBeachY + 1, v, pane);
            put(u + a, kBeachY + 2, v, pane);
            put(u + a, kBeachY + 3, v, pane);
            if (a < 8) {
                put(u + a + 1, kBeachY + 1, v, slab(wood_, false));
            }
        }
    }

    void beached_boats() {
        for (int i = 0; i < 3; ++i) {
            const int u = r_.beach_from + 6 + i * 5 + rng_.pick(0, 1), v = shore_at(r_, u) + 7;
            const int y = sand_y(u, v);
            if (level_sand(u - 1, v - 2, u + 1, v + 2, y) && claim(u - 2, v - 3, u + 2, v + 3)) {
                const std::string_view paint = i == 0 ? "light_blue_concrete" : i == 1 ? "white_concrete" : "red_concrete";
                rowing_boat(f_, u, v, y + 1, "spruce", paint);
            }
        }
    }

    void winter_beach() {
        // A fire with seats round it, boats laid up for the winter, and stacks of firewood.
        for (int u = r_.beach_from + 14; u < r_.beach_to - 14; u += 26) {
            const int v = shore_at(r_, u) + 13;
            if (level_sand(u - 3, v - 3, u + 3, v + 3, kBeachY) && claim(u - 4, v - 4, u + 4, v + 4)) {
                fill(u - 1, kBeachY, v - 1, u + 1, kBeachY, v + 1, "cobblestone");
                put(u, kBeachY + 1, v, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
                for (int a = -1; a <= 1; ++a) {
                    put(u + a, kBeachY + 1, v - 3, f_.axis("stripped_spruce_log", Side::right));
                    put(u - 3, kBeachY + 1, v + a, f_.axis("stripped_spruce_log", Side::back));
                    put(u + 3, kBeachY + 1, v + a, f_.axis("stripped_spruce_log", Side::back));
                }
            }
        }
        beached_boats();
        for (int i = 0; i < 4; ++i) {
            const int u = rng_.pick(r_.beach_from + 5, r_.beach_to - 9), v = r_.promenade - 6;
            if (level_sand(u, v, u + 3, v + 1, kBeachY) && claim(u - 1, v - 1, u + 4, v + 2)) {
                fill(u, kBeachY + 1, v, u + 3, kBeachY + 1, v + 1, f_.axis("spruce_log", Side::back));
                fill(u + 1, kBeachY + 2, v, u + 2, kBeachY + 2, v + 1, f_.axis("spruce_log", Side::back));
            }
        }
    }

    void swimming() {
        const BlockId water = w_.id("water[level=0]");
        const std::string rope = f_.axis("iron_chain", Side::right);
        const std::string wet_rope = rope.substr(0, rope.size() - 1) + ",waterlogged=true]";
        int before = shore_at(r_, r_.beach_from) - kBuoys;
        for (int u = r_.beach_from; u <= r_.beach_to; ++u) {
            const int v = shore_at(r_, u) - kBuoys;
            if (r_.pier_at > 0 && std::abs(u - r_.pier_at) < 6) {
                before = v;
                continue;
            }
            if (f_.get(u, sea_level, v) == water) {
                put(u, sea_level, v, u % 4 == 0 || v != before ? (u % 8 < 4 ? "red_wool" : "white_wool") : wet_rope);
            }
            before = v;
        }
        // A raft to swim out to.
        const int u = r_.pier_at > 0 ? (r_.beach_from + r_.pier_at) / 2 : (r_.beach_from + r_.beach_to) / 2, v = shore_at(r_, u) - 16;
        fill(u - 2, sea_level, v - 2, u + 2, sea_level, v + 2, "birch_planks");
        for (const int a : {-2, 2}) {
            for (const int b : {-2, 2}) {
                put(u + a, sea_level, v + b, "blue_concrete");
            }
        }
    }

    // The table `parasol` and chairs belong to cafes and hotels.
    void table(int u, int y, int v, bool shade) {
        put(u - 1, y, v, stair(wood_, Side::left));
        put(u + 1, y, v, stair(wood_, Side::right));
        if (shade) {
            parasol(u, y, v, paint_.one, paint_.two);
        } else {
            put(u, y, v, wood_ + "_fence");
            put(u, y + 1, v, wood_ + "_pressure_plate[powered=false]");
        }
    }

    void cafe(int u, int v) {
        const int y = kPromenadeY, front = v + 6, back = v + 15;
        const Mix floor = w_.mix({{"smooth_stone", 1}});
        fill(u, y, v, u + 14, y, front - 1, wood_ + "_planks");
        fill(u, y, front, u + 14, y, back, floor);
        for (const int a : {2, 7, 12}) {
            table(u + a, y + 1, v + 2, true);
        }
        for (int h = 1; h <= 4; ++h) {
            for (int a = 0; a <= 14; ++a) {
                for (int b = front; b <= back; ++b) {
                    const bool side = a == 0 || a == 14, face = b == front, rear = b == back;
                    if (!side && !face && !rear) {
                        put(u + a, y + h, b, "air");
                    } else if (face && a % 7 != 0) {
                        put(u + a, y + h, b, h == 1 ? "white_concrete" : h == 4 ? "white_concrete" : "glass_pane");
                    } else if (side && (b - front) % 4 == 2 && h > 1 && h < 4) {
                        put(u + a, y + h, b, "glass_pane");
                    } else {
                        put(u + a, y + h, b, h == 1 ? std::string(paint_.one) + "_terracotta" : "white_concrete");
                    }
                }
            }
        }
        door(u + 3, y + 1, front, Side::front);
        door(u + 11, y + 1, front, Side::front);
        for (int a = -1; a <= 15; ++a) {
            for (int b = front - 1; b <= back + 1; ++b) {
                const bool edge = a == -1 || a == 15 || b == front - 1 || b == back + 1;
                put(u + a, y + 5, b, edge ? slab("smooth_quartz") : "smooth_quartz");
            }
            // A striped awning over the terrace.
            put(u + a, y + 4, front - 1, wool(a % 2 == 0 ? paint_.one : paint_.two));
            put(u + a, y + 4, front - 2, std::string(a % 2 == 0 ? paint_.one : paint_.two) + "_carpet");
            put(u + a, y + 3, front - 2, wool(a % 2 == 0 ? paint_.one : paint_.two));
        }
        for (int a = 3; a <= 11; ++a) {
            put(u + a, y + 6, front + 1, std::string(a % 2 == 0 ? paint_.one : "white") + "_concrete");
        }
        // Counter, shelves behind it, and tables inside.
        for (int a = 2; a <= 12; ++a) {
            put(u + a, y + 1, back - 3, a == 2 ? "air" : a == 6 ? "decorated_pot[cracked=false,facing=north,waterlogged=false]" : "polished_andesite");
            put(u + a, y + 1, back - 1, a % 3 == 0 ? f_.facing("smoker", Side::front, "lit=false") : "barrel[facing=up,open=false]");
            put(u + a, y + 3, back - 1, a % 4 == 0 ? "bookshelf" : slab(wood_, true));
        }
        put(u + 9, y + 2, back - 3, "cake[bites=0]");
        put(u + 4, y + 2, back - 3, "flower_pot");
        for (const int a : {3, 7, 11}) {
            table(u + a, y + 1, front + 3, false);
            put(u + a, y + 4, front + 3, "lantern[hanging=true]");
            put(u + a, y + 4, back - 2, "lantern[hanging=true]");
        }
        door(u + 13, y + 1, back, Side::back);
    }

    void door(int u, int y, int v, Side side, std::string_view wood = "") {
        const std::string name = std::string(wood.empty() ? std::string_view(wood_) : wood) + "_door";
        for (const bool upper : {false, true}) {
            put(u, y + (upper ? 1 : 0), v, f_.facing(name, side, upper ? "half=upper,hinge=left,open=false,powered=false" : "half=lower,hinge=left,open=false,powered=false"));
        }
    }

    void kiosk(int u, int v) {
        const int y = kPromenadeY;
        const int what = static_cast<int>(rng_.pick(0, 3));
        const Paint paint = rng_.of(kPaints);
        const std::string wall = std::string(paint.one) + "_concrete";
        fill(u, y, v, u + 6, y, v + 5, "smooth_stone");
        for (int h = 1; h <= 3; ++h) {
            for (int a = 0; a <= 6; ++a) {
                for (int b = 1; b <= 5; ++b) {
                    const bool shell = a == 0 || a == 6 || b == 1 || b == 5;
                    const bool hatch = b == 1 && a > 0 && a < 6 && h >= 2;
                    put(u + a, y + h, v + b, !shell || hatch ? "air" : (a + b) % 2 == 0 ? wall : "white_concrete");
                }
            }
        }
        for (int a = 0; a <= 6; ++a) {
            for (int b = 1; b <= 5; ++b) {
                put(u + a, y + 4, v + b, a == 0 || a == 6 || b == 1 || b == 5 ? slab("smooth_quartz") : "smooth_quartz");
            }
            put(u + a, y + 3, v, wool(a % 2 == 0 ? paint.one : "white"));
        }
        for (int a = 1; a <= 5; ++a) {
            put(u + a, y + 1, v + 1, a % 2 == 0 ? wall : "white_concrete");
            put(u + a, y + 2, v + 1, a == 2 ? "flower_pot" : a == 4 ? "cake[bites=0]" : "air");
        }
        door(u + 5, y + 1, v + 5, Side::back);
        put(u + 1, y + 1, v + 4, f_.facing("smoker", Side::front, "lit=false"));
        put(u + 2, y + 1, v + 4, "barrel[facing=up,open=false]");
        put(u + 3, y + 3, v + 3, "lantern[hanging=true]");
        // A sign on the roof that children see from far away.
        const int su = u + 3, sv = v + 3, sy = y + 5;
        if (what == 0) {
            put(su, sy, sv, "brown_terracotta");
            for (int a = -1; a <= 1; ++a) {
                put(su + a, sy + 1, sv, "orange_terracotta");
                put(su, sy + 1, sv + a, "orange_terracotta");
            }
            for (int h = 2; h <= 4; ++h) {
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) {
                        if (h < 4 || (a == 0 && b == 0)) {
                            put(su + a, sy + h, sv + b, h == 2 ? "pink_wool" : "white_wool");
                        }
                    }
                }
            }
            put(su, sy + 5, sv, "red_wool");
        } else if (what == 1) {
            static constexpr std::array kBurger{"orange_terracotta", "lime_wool", "brown_wool", "yellow_wool", "orange_terracotta"};
            for (int h = 0; h < 5; ++h) {
                for (int a = -1; a <= 1; ++a) {
                    for (int b = -1; b <= 1; ++b) {
                        put(su + a, sy + h, sv + b, kBurger[static_cast<std::size_t>(h)]);
                    }
                }
            }
        } else if (what == 2) {
            // A glass with a straw.
            for (int h = 0; h < 4; ++h) {
                for (const auto& [a, b] : {std::pair{0, 0}, std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}}) {
                    put(su + a, sy + h, sv + b, h == 3 ? "light_blue_stained_glass" : "orange_stained_glass");
                }
            }
            put(su, sy + 4, sv, "red_wool");
            put(su, sy + 5, sv, "white_wool");
        } else {
            for (int a = -2; a <= 2; ++a) {
                put(su + a, sy, sv, std::string(a % 2 == 0 ? paint.one : "white") + "_wool");
                put(su + a, sy + 1, sv, std::string(a % 2 == 0 ? "white" : paint.one) + "_wool");
            }
        }
    }

    void huts(int u0, int u1, int v) {
        static constexpr std::array kPastel{"light_blue", "yellow", "pink", "lime", "orange", "white", "cyan", "red"};
        static constexpr std::array kWarm{"red", "brown", "orange", "yellow"};
        int number = rng_.pick(0, 7);
        const int y = kPromenadeY;
        for (int u = u0; u + 4 <= u1; u += 6, ++number) {
            const std::string_view colour = winter_ ? kWarm[static_cast<std::size_t>(number) % kWarm.size()] : kPastel[static_cast<std::size_t>(number) % kPastel.size()];
            const std::string board = std::string(colour) + (winter_ ? "_terracotta" : "_concrete");
            fill(u, y, v, u + 4, y, v + 5, wood_ + "_planks");
            for (int h = 1; h <= 4; ++h) {
                for (int a = 0; a <= 4; ++a) {
                    for (int b = 1; b <= 5; ++b) {
                        const bool shell = a == 0 || a == 4 || b == 1 || b == 5;
                        if (h <= 3 || (shell && a > 0 && a < 4)) {
                            put(u + a, y + h, v + b, shell ? (a % 2 == 0 && colour != "white" ? "white_concrete" : board) : "air");
                        }
                    }
                }
            }
            // Gable towards the sea.
            for (int b = 0; b <= 6; ++b) {
                const std::string roof = winter_ ? "spruce" : "birch";
                put(u - 1, y + 3, v + b, stair(roof, Side::right));
                put(u + 5, y + 3, v + b, stair(roof, Side::left));
                put(u, y + 4, v + b, stair(roof, Side::right));
                put(u + 4, y + 4, v + b, stair(roof, Side::left));
                put(u + 1, y + 5, v + b, stair(roof, Side::right));
                put(u + 3, y + 5, v + b, stair(roof, Side::left));
                put(u + 2, y + 5, v + b, roof + "_planks");
                put(u + 2, y + 6, v + b, slab(roof));
            }
            door(u + 2, y + 1, v + 1, Side::front);
            put(u + 1, y + 1, v + 4, stair(wood_, Side::back));
            put(u + 3, y + 1, v + 4, winter_ ? f_.facing("furnace", Side::front, "lit=false") : "barrel[facing=up,open=false]");
            put(u + 2, y + 3, v + 3, winter_ ? "lantern[hanging=true]" : "air");
            if (winter_ && number % 2 == 0) {
                // Somebody is heating the sauna.
                for (int h = 5; h <= 7; ++h) {
                    put(u + 3, y + h, v + 4, "bricks");
                }
                put(u + 3, y + 8, v + 4, "campfire[facing=north,lit=true,signal_fire=false,waterlogged=false]");
            }
        }
    }

    void garden(int u0, int v0, int u1, int v1) {
        static constexpr std::array kFlowers{"red_tulip", "orange_tulip", "allium", "cornflower", "oxeye_daisy", "pink_tulip"};
        const int y = kPromenadeY, middle = (u0 + u1) / 2;
        const bool warm = !winter_;
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                const bool path = std::abs(u - middle) <= 1, edge = u == u0 || u == u1 || v == v1;
                if (path) {
                    put(u, y, v, winter_ ? "polished_andesite" : "smooth_sandstone");
                } else if (edge && u1 - u0 > 8) {
                    put(u, y + 1, v, winter_ ? "spruce_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                } else if (std::abs(u - middle) == 2 && v % 4 != 0) {
                    put(u, y + 1, v, winter_ ? "fern" : kFlowers[static_cast<std::size_t>(v / 4 + r_.length) % kFlowers.size()]);
                } else if (unit_at(r_.seed, u, 2, v) < 0.2) {
                    put(u, y + 1, v, winter_ ? "fern" : "short_grass");
                }
            }
        }
        for (int v = v0 + 3; v <= v1 - 3; v += 6) {
            for (const int u : {(u0 + middle) / 2 - 1, (u1 + middle) / 2 + 1}) {
                if (u - u0 < 2 || u1 - u < 2) {
                    continue;
                }
                put(u, y, v, "dirt");
                const int x = f_.x(u, v), z = f_.z(u, v);
                if (warm) {
                    grow_palm(w_, x, y + 1, z, Rng(rng_.bits()));
                } else {
                    grow_tree(w_, x, y + 1, z, Tree::spruce, Rng(rng_.bits()));
                }
            }
        }
        for (const int side : {-1, 1}) {
            put(middle + side * 2, y + 1, v0 + 4, stair(wood_, side < 0 ? Side::left : Side::right));
        }
    }

    // The ground behind the row of buildings: a path from the car park, and lawns with things to do on them.
    void backyard() {
        const int y = kPromenadeY, behind = r_.promenade + kPromenadeWidth + 1, path = behind + 20;
        const int u0 = r_.car_park_from == 0 ? r_.car_park_to + 1 : 1, u1 = r_.car_park_from == 0 ? r_.length - 2 : r_.car_park_from - 1;
        const std::string paving = winter_ ? "polished_andesite" : "smooth_sandstone";
        for (int u = u0; u <= u1; ++u) {
            for (int v = path; v <= path + 1 && v < r_.back; ++v) {
                put(u, y, v, paving);
                put(u, y + 1, v, "air");
            }
            if (u % 16 == 8 && path < r_.back) {
                for (int k = 1; k <= 3; ++k) {
                    put(u, y + k, path - 1, wood_ + "_fence");
                }
                put(u, y + 4, path - 1, "lantern[hanging=false]");
            }
        }
        // Where the path meets the car park the hedge gives way.
        const int hedge = r_.car_park_from == 0 ? r_.car_park_to : r_.car_park_from;
        for (int v = path; v <= path + 1 && v < r_.back; ++v) {
            put(hedge, y + 1, v, "air");
            put(hedge, y, v, paving);
        }
        const int first = path + 3, deep = r_.back - first;
        if (deep >= 8) {
            int turn_of = rng_.pick(0, 3);
            for (int u = u0 + 2; u + 15 <= u1; u += 18, ++turn_of) {
                if (winter_) {
                    switch (turn_of % 4) {
                        case 0: rink(u, first, deep); break;
                        case 1: picnic(u, first, deep); break;
                        case 2: snowmen(u, first, deep); break;
                        default: break;  // left to the trees
                    }
                    continue;
                }
                switch (turn_of % 4) {
                    case 0: playground(u, first); break;
                    case 1: court(u, first, deep); break;
                    case 2: pool(u, first, deep); break;
                    default: picnic(u, first, deep);
                }
            }
        }
        // Trees wherever there is still lawn.
        for (int v = behind + 9; v < r_.back - 1; v += 5) {
            for (int u = u0 + 3; u < u1 - 2; u += 6) {
                const int a = u + rng_.pick(-1, 1), b = v + rng_.pick(-1, 1);
                const bool wanted = rng_.chance(0.6);
                Rng own(rng_.bits());
                bool lawn = wanted;
                for (int i = -2; i <= 2 && lawn; ++i) {
                    for (int k = -2; k <= 2 && lawn; ++k) {
                        lawn = f_.get(a + i, y, b + k) == w_.id("grass_block[snowy=false]") && open(a + i, y + 1, b + k) && open(a + i, y + 6, b + k);
                    }
                }
                if (!lawn) {
                    continue;
                }
                put(a, y, b, "dirt");
                const int x = f_.x(a, b), z = f_.z(a, b);
                if (winter_) {
                    grow_tree(w_, x, y + 1, z, Tree::spruce, own);
                } else if (own.chance(0.6)) {
                    grow_palm(w_, x, y + 1, z, own);
                } else {
                    grow_tree(w_, x, y + 1, z, Tree::oak, own);
                }
            }
        }
    }

    void playground(int u, int v) {
        const int y = kPromenadeY;
        fill(u, y, v, u + 14, y, v + 7, "sand");
        fill(u, y - 1, v, u + 14, y - 1, v + 7, "sandstone");
        // Swings.
        for (const int a : {1, 7}) {
            for (int k = 1; k <= 4; ++k) {
                put(u + a, y + k, v + 2, "oak_fence");
            }
        }
        for (int a = 1; a <= 7; ++a) {
            put(u + a, y + 5, v + 2, f_.axis("stripped_oak_log", Side::right));
            if (a == 3 || a == 5) {
                put(u + a, y + 4, v + 2, "iron_chain[axis=y]");
                put(u + a, y + 3, v + 2, "iron_chain[axis=y]");
                put(u + a, y + 2, v + 2, slab("oak"));
            }
        }
        // A small tower with a slide.
        for (int k = 1; k <= 5; ++k) {
            for (const auto& [a, b] : {std::pair{10, 3}, std::pair{12, 3}, std::pair{10, 5}, std::pair{12, 5}}) {
                put(u + a, y + k, v + b, k == 3 ? "yellow_concrete" : "oak_fence");
            }
        }
        for (int a = 10; a <= 12; ++a) {
            for (int b = 3; b <= 5; ++b) {
                put(u + a, y + 3, v + b, "yellow_concrete");
                put(u + a, y + 6, v + b, a == 11 && b == 4 ? "red_wool" : slab("mangrove"));
            }
        }
        for (int k = 1; k <= 3; ++k) {
            put(u + 13, y + k, v + 4, f_.facing("ladder", Side::right, "waterlogged=false"));
        }
        for (int k = 0; k <= 2; ++k) {
            put(u + 9 - k, y + 3 - k, v + 4, stair("smooth_quartz", Side::right));
        }
        // A seesaw.
        put(u + 3, y + 1, v + 5, "oak_planks");
        for (int a = 0; a <= 6; ++a) {
            put(u + a, y + (a < 3 ? 1 : 2), v + 5, a < 3 ? slab("mangrove", true) : slab("mangrove"));
        }
        put(u + 3, y + 1, v + 5, "oak_planks");
    }

    void court(int u, int v, int deep) {
        const int y = kPromenadeY, d = std::min(deep, 9);
        for (int a = 0; a <= 15; ++a) {
            for (int b = 0; b < d; ++b) {
                const bool rim = a == 0 || a == 15 || b == 0 || b == d - 1;
                const bool line = !rim && (a == 2 || a == 13 || b == 1 || b == d - 2 || a == 5 || a == 10) && a >= 2 && a <= 13;
                put(u + a, y, v + b, line ? "white_concrete" : rim ? "green_terracotta" : "blue_terracotta");
                if (rim && !(b == 0 && a >= 7 && a <= 8)) {
                    for (int k = 1; k <= 3; ++k) {
                        put(u + a, y + k, v + b, "iron_bars");
                    }
                }
                if ((a == 7) && !rim) {
                    put(u + a, y + 1, v + b, "white_stained_glass_pane");
                }
            }
        }
    }

    void pool(int u, int v, int deep) {
        const int y = kPromenadeY, d = std::min(deep, 10);
        for (int a = 0; a <= 15; ++a) {
            for (int b = 0; b < d; ++b) {
                const bool deck_edge = a < 2 || a > 11 || b < 2 || b > d - 2;
                if (deck_edge) {
                    put(u + a, y, v + b, "smooth_quartz");
                    continue;
                }
                put(u + a, y - 3, v + b, "light_blue_concrete");
                for (int k = 0; k <= 2; ++k) {
                    put(u + a, y - k, v + b, "water[level=0]");
                }
            }
        }
        // Tiles round the inside, under the deck.
        for (int k = 1; k <= 3; ++k) {
            for (int a = 1; a <= 12; ++a) {
                put(u + a, y - k, v + 1, "light_blue_concrete");
                put(u + a, y - k, v + d - 1, "light_blue_concrete");
            }
            for (int b = 1; b < d; ++b) {
                put(u + 1, y - k, v + b, "light_blue_concrete");
                put(u + 12, y - k, v + b, "light_blue_concrete");
            }
        }
        for (int b = 1; b + 1 < d; b += 3) {
            put(u + 15, y + 1, v + b, stair("smooth_quartz", Side::right));
            put(u + 14, y + 1, v + b, slab("smooth_quartz"));
        }
        parasol(u + 14, y + 1, v + 3, paint_.one, paint_.two);
    }

    void rink(int u, int v, int deep) {
        const int y = kPromenadeY, d = std::min(deep, 11);
        for (int a = 0; a <= 15; ++a) {
            for (int b = 0; b < d; ++b) {
                const bool corner = (a < 2 || a > 13) && (b < 2 || b > d - 3), rim = a == 0 || a == 15 || b == 0 || b == d - 1;
                const bool inner_corner = corner && !rim;
                put(u + a, y, v + b, rim ? "spruce_planks" : "packed_ice");  // the lamps would melt plain ice
                if (inner_corner || (rim && !(b == 0 && a >= 7 && a <= 8))) {
                    put(u + a, y + 1, v + b, (a == 0 || a == 15) && (b == 0 || b == d - 1) ? "spruce_log[axis=y]" : "spruce_fence");
                }
                if ((a == 0 || a == 15) && (b == 0 || b == d - 1)) {
                    put(u + a, y + 2, v + b, "lantern[hanging=false]");
                }
            }
        }
    }

    void snowmen(int u, int v, int deep) {
        const int y = kPromenadeY;
        for (const auto& [a, b] : {std::pair{3, 2}, std::pair{8, deep / 2}, std::pair{12, 3}}) {
            put(u + a, y + 1, v + b, "snow_block");
            put(u + a, y + 2, v + b, "snow_block");
            put(u + a, y + 3, v + b, f_.facing("carved_pumpkin", Side::front));
        }
    }

    void picnic(int u, int v, int deep) {
        const int y = kPromenadeY;
        for (int a = 3; a <= 11; a += 8) {
            const int b = v + deep / 2 - 1;
            for (int k = -1; k <= 1; ++k) {
                put(u + a + k, y + 1, b, slab("spruce", true));
                put(u + a + k, y + 1, b - 2, slab("spruce"));
                put(u + a + k, y + 1, b + 2, slab("spruce"));
            }
        }
        put(u + 7, y + 1, v + deep / 2, "campfire[facing=north,lit=false,signal_fire=false,waterlogged=false]");
    }

    void car_park(int u0, int v0, int u1, int v1) {
        const int y = kPromenadeY;
        const Mix asphalt = w_.mix({{"gray_concrete", 5}, {"cyan_terracotta", 1}, {"light_gray_concrete", 0.3}});
        const BlockId white = w_.id("white_concrete");
        for (int v = v0 + 1; v <= v1 + 1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                const int a = u - u0;
                const bool hedge = (a == 0 || a == u1 - u0) || v == v0 + 1;
                for (int h = 1; h <= 4; ++h) {
                    put(u, y + h, v, "air");
                }
                if (hedge) {
                    // The way through to the promenade stays open.
                    const bool gap = v == v0 + 1 && std::abs(2 * a - (u1 - u0)) <= 5;
                    put(u, y, v, gap ? "smooth_sandstone" : "grass_block[snowy=false]");
                    if (!gap) {
                        put(u, y + 1, v, winter_ ? "spruce_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                    }
                    continue;
                }
                const bool bay = a <= 7 || a >= u1 - u0 - 7;
                const bool line = bay && (v - v0 - 2) % 4 == 0;
                if (line) {
                    put(u, y, v, white);
                } else {
                    put(u, y, v, asphalt);
                }
            }
        }
        for (int v = v0 + 6; v < v1; v += 12) {
            for (const int u : {u0, u1}) {
                for (int k = 1; k <= 5; ++k) {
                    put(u, y + k, v, k == 1 ? "polished_deepslate_wall" : "iron_bars");
                }
                put(u, y + 6, v, slab("smooth_stone"));
                put(u + (u == u0 ? 1 : -1), y + 6, v, slab("smooth_stone"));
                put(u + (u == u0 ? 1 : -1), y + 5, v, "sea_lantern");
            }
        }
    }

    void volleyball(int u0, int v0, int u1, int v1) {
        const int y = kBeachY + 1, net = (u0 + u1) / 2;
        taken_.push_back({u0 - 2, v0 - 1, u1 + 2, v1 + 1});  // whatever else is near: no parasol hangs over the lines
        // The court is level even where the beach already slopes.
        fill(u0, sea_level - 1, v0, u1, kBeachY - 1, v1, "sandstone");
        fill(u0, kBeachY, v0, u1, kBeachY, v1, "sand");
        for (int u = u0; u <= u1; ++u) {
            for (int v = v0; v <= v1; ++v) {
                if (u == net) {
                    const bool post = v == v0 || v == v1;
                    put(u, y, v, post ? "birch_fence" : "air");
                    put(u, y + 1, v, post ? "birch_fence" : "white_stained_glass_pane");
                    put(u, y + 2, v, post ? "birch_fence" : "air");
                } else if (u == u0 || u == u1 || v == v0 || v == v1) {
                    put(u, y, v, "blue_carpet");
                }
            }
        }
    }

    void deck(int u0, int v0, int u1, int v1, bool railed) {
        const Mix boards = w_.mix({{"spruce_planks", 5}, {"oak_planks", 1}, {"stripped_spruce_wood[axis=x]", 1}});
        const BlockId pile = w_.id("spruce_log[axis=y]"), water = w_.id("water[level=0]");
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                put(u, kPromenadeY, v, boards);
                const bool edge = u == u0 || u == u1 || v == v0;
                if (railed && edge) {
                    put(u, kPromenadeY + 1, v, "spruce_fence");
                }
                const bool row = (v - v1) % 6 == 0;
                if ((u - u0) % 6 == 0 && row) {
                    for (int y = kPromenadeY - 1; y > bottom_y && (open(u, y, v) || f_.get(u, y, v) == water); --y) {
                        put(u, y, v, pile);
                    }
                } else if (row) {
                    put(u, kPromenadeY - 1, v, f_.axis("spruce_log", Side::right));
                }
            }
        }
    }

    void pier() {
        const int m = r_.pier_at, from = r_.promenade - 1;
        int end = r_.promenade, half = 7;
        for (const Zone& zone : r_.zones) {
            if (zone.kind == ZoneKind::funfair || zone.kind == ZoneKind::pier) {
                const Local a = local_of(r_, zone.x0, zone.z0), b = local_of(r_, zone.x1, zone.z1);
                end = std::min({end, a.v, b.v});
                half = std::max(half, std::abs(a.u - b.u) / 2);
            }
        }
        const int neck = end + (r_.funfair ? 24 : 10);
        taken_.push_back({m - 5, end, m + 5, r_.promenade});
        deck(m - 3, neck, m + 3, from, true);
        deck(m - half, end, m + half, neck - 1, true);
        // Open the rails where the neck meets the head, and close the head's near side.
        for (int u = m - half; u <= m + half; ++u) {
            put(u, kPromenadeY + 1, neck - 1, std::abs(u - m) <= 2 ? "air" : "spruce_fence");
            if (std::abs(u - m) <= 2) {
                put(u, kPromenadeY + 1, neck, "air");
            }
        }
        for (int v = neck + 5; v < from - 3; v += 10) {
            for (const int u : {m - 3, m + 3}) {
                for (int k = 2; k <= 3; ++k) {
                    put(u, kPromenadeY + k, v, "spruce_fence");
                }
                put(u, kPromenadeY + 4, v, "lantern[hanging=false]");
            }
            put(m - 2, kPromenadeY + 1, v + 4, stair("spruce", Side::left));
            put(m - 2, kPromenadeY + 1, v + 5, stair("spruce", Side::left));
            put(m + 2, kPromenadeY + 1, v + 6, stair("spruce", Side::right));
        }
        // Down to the sand on both sides, so the pier does not cut the beach in two.
        for (const int side : {-1, 1}) {
            const int v = from - 9, u = m + side * 3;
            for (int b = 0; b <= 1; ++b) {
                put(u, kPromenadeY + 1, v + b, "air");
                put(u + side, kPromenadeY, v + b, stair("spruce", side < 0 ? Side::right : Side::left));
                put(u + side, kPromenadeY - 1, v + b, "spruce_planks");
                put(u + 2 * side, kPromenadeY - 1, v + b, stair("spruce", side < 0 ? Side::right : Side::left));
            }
        }
        if (r_.funfair) {
            ferris_wheel(m, end + 6);
            carousel(m - 11, end + 17);
            slide_tower(m + 11, end + 17);
            stall(m - 17, end + 6, 0);
            stall(m + 14, end + 6, 1);
        } else {
            pavilion(m, end + 5);
        }
    }

    void pavilion(int u, int v) {
        const int y = kPromenadeY;
        for (const int a : {-4, 4}) {
            for (const int b : {-3, 3}) {
                for (int k = 1; k <= 3; ++k) {
                    put(u + a, y + k, v + b, "stripped_spruce_log[axis=y]");
                }
            }
        }
        for (int k = 0; k <= 3; ++k) {
            for (int a = -5 + k; a <= 5 - k; ++a) {
                for (int b = -4 + k; b <= 4 - k; ++b) {
                    const bool front = b == -4 + k, rear = b == 4 - k, left = a == -5 + k, right = a == 5 - k;
                    if (front || rear || left || right) {
                        put(u + a, y + 4 + k, v + b, stair("dark_oak", front ? Side::back : rear ? Side::front : left ? Side::right : Side::left));
                    } else {
                        put(u + a, y + 4 + k, v + b, k == 3 ? "dark_oak_planks" : "air");
                    }
                }
            }
        }
        put(u, y + 6, v, "lantern[hanging=true]");
        for (int a = -2; a <= 2; ++a) {
            put(u + a, y + 1, v - 3, stair("spruce", Side::front));
        }
        put(u + 3, y + 1, v + 2, "barrel[facing=up,open=false]");
        put(u - 3, y + 1, v + 2, "barrel[facing=up,open=false]");
    }

    void ferris_wheel(int u, int v) {
        const int hub = kPromenadeY + kWheel + 4;
        constexpr int kSpokes = 8;
        const BlockId rim = w_.id("white_concrete"), spoke = w_.id("light_gray_concrete");
        for (int a = -kWheel; a <= kWheel; ++a) {
            for (int h = -kWheel; h <= kWheel; ++h) {
                const double r = std::hypot(a, h);
                if (r > kWheel + 0.45) {
                    continue;
                }
                const double turned = std::atan2(h, a) / kTau * kSpokes;
                const bool on_spoke = std::abs(turned - std::round(turned)) * kTau / kSpokes * r < 0.5;
                for (const int side : {-1, 1}) {
                    if (r > kWheel - 0.55) {
                        put(u + a, hub + h, v + side, rim);
                    } else if (on_spoke && (side > 0 || r < 4)) {
                        put(u + a, hub + h, v + side, spoke);
                    }
                }
            }
        }
        // Legs on both sides, wide apart at the foot.
        for (const int side : {-2, 2}) {
            for (int h = 0; h < hub - kPromenadeY; ++h) {
                const int spread = static_cast<int>(std::lround(8.0 * (1 - static_cast<double>(h) / (hub - kPromenadeY))));
                for (const int leg : {-1, 1}) {
                    put(u + leg * spread, kPromenadeY + 1 + h, v + side, std::string(paint_.one) + "_concrete");
                }
            }
        }
        for (int b = -2; b <= 2; ++b) {
            put(u, hub, v + b, b == -2 || b == 2 ? "sea_lantern" : "polished_deepslate");
        }
        static constexpr std::array kCabins{"red", "yellow", "light_blue", "lime", "orange", "magenta"};
        for (int i = 0; i < 12; ++i) {
            const double angle = (i + 0.5) * kTau / 12;
            const int a = u + static_cast<int>(std::lround(std::cos(angle) * kWheel)), h = hub + static_cast<int>(std::lround(std::sin(angle) * kWheel));
            const std::string_view colour = kCabins[static_cast<std::size_t>(i) % kCabins.size()];
            put(a, h, v, "iron_bars");
            for (int s = -1; s <= 1; ++s) {
                put(a + s, h - 1, v, wool(colour));
                put(a + s, h - 2, v, s == 0 ? "air" : "glass_pane");
                put(a + s, h - 3, v, std::string(colour) + "_concrete");
            }
        }
        // Where people get on.
        for (int a = -2; a <= 2; ++a) {
            put(u + a, kPromenadeY + 1, v + 4, a == 0 ? "air" : "spruce_fence");
        }
        put(u + 3, kPromenadeY + 1, v + 4, std::string(paint_.one) + "_concrete");
        put(u + 3, kPromenadeY + 2, v + 4, "glass");
        put(u + 3, kPromenadeY + 3, v + 4, slab("smooth_quartz"));
    }

    void carousel(int u, int v) {
        const int y = kPromenadeY + 1;
        constexpr double kRadius = 5.4;
        for (int a = -6; a <= 6; ++a) {
            for (int b = -6; b <= 6; ++b) {
                const double r = std::hypot(a, b);
                const int slice = static_cast<int>(std::floor(std::atan2(b, a) / kTau * 16 + 16));
                const std::string stripe = wool(slice % 2 == 0 ? paint_.one : "white");
                if (r < kRadius) {
                    put(u + a, y, v + b, r > kRadius - 1 ? slab("smooth_quartz") : slab("birch"));
                }
                if (r < kRadius + 0.7 && r > kRadius - 0.9) {
                    put(u + a, y + 5, v + b, stripe);
                }
                if (r < 4.8) {
                    put(u + a, y + 6, v + b, stripe);
                }
                if (r < 2.9) {
                    put(u + a, y + 7, v + b, stripe);
                }
                if (r < 1.2) {
                    put(u + a, y + 8, v + b, "yellow_wool");
                    for (int k = 0; k <= 5; ++k) {
                        put(u + a, y + k, v + b, k == 3 ? "sea_lantern" : k % 2 == 0 ? "white_concrete" : "gold_block");
                    }
                }
            }
        }
        put(u, y + 9, v, "gold_block");
        put(u, y + 10, v, "end_rod[facing=up]");
        static constexpr std::array kHorses{"white", "brown", "black", "light_gray"};
        for (int i = 0; i < 8; ++i) {
            const double angle = (i + 0.5) * kTau / 8;
            const int a = static_cast<int>(std::lround(std::cos(angle) * 3.7)), b = static_cast<int>(std::lround(std::sin(angle) * 3.7));
            for (int k = 1; k <= 5; ++k) {
                put(u + a, y + k, v + b, "iron_chain[axis=y]");
            }
            const std::string coat = std::string(kHorses[static_cast<std::size_t>(i) % kHorses.size()]);
            put(u + a, y + 1 + i % 2, v + b, coat + "_wool");
        }
    }

    // A tower with a slide winding down round it.
    void slide_tower(int u, int v) {
        const int y = kPromenadeY + 1;
        constexpr int kTall = 13;
        for (int h = 0; h < kTall; ++h) {
            for (int a = -3; a <= 3; ++a) {
                for (int b = -3; b <= 3; ++b) {
                    const double r = std::hypot(a, b), angle = std::atan2(b, a) / kTau;
                    if (r > 1.9 && r < 2.9) {
                        const int band = static_cast<int>(std::floor(angle * 4 + h / 3.0 + 40)) % 2;
                        put(u + a, y + h, v + b, std::string(band == 0 ? paint_.one : "white") + "_concrete");
                    }
                }
            }
        }
        for (int k = 0; k < kTall; ++k) {
            put(u, y + k, v + 1, f_.facing("ladder", Side::front, "waterlogged=false"));
        }
        for (int h = 0; h <= 1; ++h) {
            put(u, y + h, v + 2, "air");  // way in
        }
        // The ladder hangs on the wall opposite the way in.
        for (int k = 0; k < kTall; ++k) {
            put(u, y + k, v + 1, "air");
            put(u, y + k, v - 1, f_.facing("ladder", Side::back, "waterlogged=false"));
        }
        const int steps = 58;
        for (int i = 0; i < steps; ++i) {
            const double t = static_cast<double>(i) / (steps - 1), angle = t * 2.25 * kTau + 1.2;
            const double height = (kTall - 1) * (1 - t);
            for (const double r : {3.4, 4.2}) {
                const int a = static_cast<int>(std::lround(std::cos(angle) * r)), b = static_cast<int>(std::lround(std::sin(angle) * r));
                const int hy = static_cast<int>(height);
                if (open(u + a, y + hy, v + b)) {
                    put(u + a, y + hy, v + b, slab("birch", height - hy >= 0.5));
                }
            }
        }
        for (int k = 0; k <= 3; ++k) {
            for (int a = -4; a <= 4; ++a) {
                for (int b = -4; b <= 4; ++b) {
                    if (std::hypot(a, b) < 3.6 - k * 1.1) {
                        put(u + a, y + kTall + 2 + k, v + b, wool(k % 2 == 0 ? paint_.one : "yellow"));
                    }
                }
            }
        }
        for (const int a : {-2, 2}) {
            for (const int b : {-1, 1}) {
                for (int h = kTall; h <= kTall + 1; ++h) {
                    put(u + a, y + h, v + b, "birch_fence");
                }
            }
        }
        put(u, y + kTall + 6, v, "white_wool");
    }

    void stall(int u, int v, int kind) {
        const int y = kPromenadeY;
        for (int a = 0; a <= 3; ++a) {
            for (int b = 0; b <= 4; ++b) {
                const bool corner = (a == 0 || a == 3) && (b == 0 || b == 4);
                put(u + a, y + 4, v + b, wool(b % 2 == 0 ? "yellow" : kind == 0 ? "purple" : "lime"));
                if (corner) {
                    for (int k = 1; k <= 3; ++k) {
                        put(u + a, y + k, v + b, "birch_fence");
                    }
                } else if (b == 0 || b == 4 || (u > r_.pier_at ? a == 0 : a == 3)) {
                    put(u + a, y + 1, v + b, "birch_planks");
                } else if (u > r_.pier_at ? a == 3 : a == 0) {
                    put(u + a, y + 1, v + b, "bookshelf");
                    put(u + a, y + 2, v + b, kind == 0 ? "target" : "pink_wool");
                    put(u + a, y + 3, v + b, "light_blue_wool");
                }
            }
        }
    }

    void marina() {
        const int u0 = r_.marina_from, u1 = r_.marina_to, q = r_.quay, p = r_.promenade;
        const Mix paving = w_.mix({{"stone_bricks", 5}, {"andesite", 2}, {"polished_andesite", 3}}), wall = w_.mix({{"stone_bricks", 4}, {"mossy_stone_bricks", 1}, {"cobblestone", 1}});
        const Mix boards = w_.mix({{"spruce_planks", 5}, {"oak_planks", 1}});
        const BlockId water = w_.id("water[level=0]");
        for (int u = u0; u <= u1; ++u) {
            for (int v = q; v < p; ++v) {
                for (int y = bottom_y + 2; y <= kQuayY; ++y) {
                    if (y == kQuayY || v == q || u == u0 || u == u1) {
                        put(u, y, v, y == kQuayY ? paving : wall);
                    }
                }
            }
            put(u, kQuayY, q, "smooth_stone");
            // The steps up to the promenade were made before the paving.
            const int step = (u + 9) % 20;
            if (step >= 3 && u % 6 == 0) {
                put(u, kQuayY + 1, q, "polished_blackstone_wall");  // bollards
            }
        }
        // Jetties with boats on both sides.
        constexpr std::array kSails{"white_wool", "white_wool", "orange_wool", "light_blue_wool"};
        constexpr std::array kHulls{"white_concrete", "blue_concrete", "red_concrete", "green_concrete", "light_blue_concrete"};
        for (const int j : {u0 + 11, u0 + 35}) {
            for (int v = q - 30; v < q; ++v) {
                for (int a = -1; a <= 1; ++a) {
                    put(j + a, kQuayY, v, boards);
                    if (a != 0 && (q - v) % 6 == 0) {
                        for (int y = kQuayY - 1; y > bottom_y && (open(j + a, y, v) || f_.get(j + a, y, v) == water); --y) {
                            put(j + a, y, v, "spruce_log[axis=y]");
                        }
                        put(j + a, kQuayY + 1, v, "spruce_fence");
                        if ((q - v) % 12 == 0) {
                            put(j + a, kQuayY + 2, v, "lantern[hanging=false]");
                        }
                    }
                }
            }
            for (const int side : {-1, 1}) {
                for (const int v : {q - 9, q - 24}) {
                    const double roll = rng_.unit();
                    const int u = j + side * 5;
                    const std::string_view hull = rng_.of(kHulls);
                    if (winter_ ? roll < 0.3 : roll < 0.45) {
                        sailing_boat(f_, u, v, hull, rng_.of(kSails));
                    } else if (roll < 0.8) {
                        motor_yacht(f_, u, v, hull);
                    } else if (roll < 0.95) {
                        rowing_boat(f_, j + side * 4, v, sea_level, "spruce", hull);
                        rowing_boat(f_, j + side * 4, v - 6, sea_level, "spruce", rng_.of(kHulls));
                    }
                }
            }
        }
        // A harbour wall of boulders keeps the waves out; boats leave past the light at its end.
        const bool from_left = u0 == 0;
        const Mix rubble = w_.mix({{"stone", 3}, {"andesite", 3}, {"cobblestone", 2}, {"mossy_cobblestone", 1}});
        const int far = q - 40, wall_u = from_left ? u0 + 2 : u1 - 2, tip = from_left ? u1 - 14 : u0 + 14;
        const auto mound = [&](int cu, int cv) {
            for (int a = -4; a <= 4; ++a) {
                for (int b = -4; b <= 4; ++b) {
                    const double r = std::hypot(a, b) + 0.9 * (unit_at(r_.seed, cu + a, 5, cv + b) - 0.5);
                    const int up = sea_level + 3 - static_cast<int>(r * 1.2);
                    for (int y = bottom_y + 1; y <= up && r < 4.6; ++y) {
                        const BlockId there = f_.get(cu + a, y, cv + b);
                        if (there == water || there == air) {
                            put(cu + a, y, cv + b, rubble);
                        }
                    }
                }
            }
        };
        for (int v = far; v < q - 1; v += 2) {
            mound(wall_u, v);
        }
        for (int u = std::min(wall_u, tip); u <= std::max(wall_u, tip); u += 2) {
            mound(u, far);
        }
        for (int k = 4; k <= 8; ++k) {
            put(tip, sea_level + k, far, k == 8 ? "sea_lantern" : k % 2 == 0 ? "red_concrete" : "white_concrete");
        }
        put(tip, sea_level + 9, far, slab("smooth_quartz"));
        // The harbour master's hut, crates and nets on the quay.
        const int hu = from_left ? u0 + 3 : u1 - 9;
        if (p - q > 13) {
            for (int h = 1; h <= 3; ++h) {
                for (int a = 0; a <= 6; ++a) {
                    for (int b = 0; b <= 4; ++b) {
                        const bool shell = a == 0 || a == 6 || b == 0 || b == 4, window = h == 2 && (a == 2 || a == 4 || b == 2);
                        put(hu + a, kQuayY + h, q + 5 + b, !shell ? "air" : window ? "glass_pane" : "white_concrete");
                    }
                }
            }
            for (int a = -1; a <= 7; ++a) {
                put(hu + a, kQuayY + 4, q + 4, stair("dark_prismarine", Side::back));
                put(hu + a, kQuayY + 4, q + 10, stair("dark_prismarine", Side::front));
                put(hu + a, kQuayY + 5, q + 5, stair("dark_prismarine", Side::back));
                put(hu + a, kQuayY + 5, q + 9, stair("dark_prismarine", Side::front));
                for (int b = 6; b <= 8; ++b) {
                    put(hu + a, kQuayY + 5, q + b, "dark_prismarine");
                }
                if (a >= 0 && a <= 6) {
                    fill(hu + a, kQuayY + 4, q + 5, hu + a, kQuayY + 4, q + 9, "spruce_planks");
                }
            }
            door(hu + 3, kQuayY + 1, q + 5, Side::front, "spruce");
            put(hu + 1, kQuayY + 1, q + 8, "barrel[facing=up,open=false]");
            put(hu + 5, kQuayY + 1, q + 8, stair("spruce", Side::back));
        }
        for (int i = 0; i < 9; ++i) {
            const int u = rng_.pick(u0 + 12, u1 - 12), v = q + rng_.pick(3, 5);
            if (open(u, kQuayY + 1, v)) {
                put(u, kQuayY + 1, v, i % 3 == 0 ? "composter[level=0]" : "barrel[facing=up,open=false]");
                if (i % 4 == 0) {
                    put(u, kQuayY + 2, v, "barrel[facing=up,open=false]");
                }
            }
        }
    }

    void hotel(int u0, int v0, int u1, int v1) {
        constexpr int kStorey = 4, kRoom = 6;
        const int floors = city_ ? rng_.pick(6, 9) : rng_.pick(3, 4), y = kPromenadeY, wide = u1 - u0;
        const int rooms = 4, tower = u0 + rooms * kRoom;  // the stairs stand at the right-hand end
        const std::string accent = std::string(paint_.one) + "_concrete", panel = winter_ ? "spruce_planks" : "white_concrete";
        const Mix plaster = w_.mix({{winter_ ? "white_terracotta" : "white_concrete", 1}});
        const int corridor = v0 + 11, rear = v1;
        fill(u0, y, v0, u1, y, v1, "smooth_stone");
        fill(u0, y, v0 - 3, u1, y, v0 - 1, "smooth_sandstone");
        for (int floor = 0; floor < floors; ++floor) {
            const int base = y + floor * kStorey;
            fill(u0, base + 1, v0, u1, base + kStorey, v1, "air");
            // Outer walls: balconies open the front, so the wall there stands two blocks back.
            for (int h = 1; h <= kStorey; ++h) {
                for (int u = u0; u <= u1; ++u) {
                    const bool window = h == 2 || h == 3;
                    put(u, base + h, rear, window && (u - u0) % 3 != 0 ? Mix(w_.id("light_blue_stained_glass_pane")) : plaster);
                    if (u >= tower) {
                        put(u, base + h, v0, u > tower && u < u1 && h < 4 ? Mix(w_.id("light_blue_stained_glass")) : Mix(w_.id(accent)));
                    } else if (floor == 0) {
                        put(u, base + h, v0, h == 4 ? plaster : (u - u0) % kRoom == 0 ? Mix(w_.id(accent)) : Mix(w_.id("glass")));
                    } else {
                        const int a = (u - u0) % kRoom;
                        if (h == 4) {
                            put(u, base + h, v0 + 2, plaster);
                        } else {
                            put(u, base + h, v0 + 2, a == 0 ? plaster : a == 1 || a == 5 ? Mix(w_.id(panel)) : Mix(w_.id("glass_pane")));
                        }
                    }
                }
                for (int v = v0; v <= v1; ++v) {
                    const bool window = (h == 2 || h == 3) && (v - v0) % 4 == 2 && v > v0 + 3;
                    put(u0, base + h, v, window ? Mix(w_.id("light_blue_stained_glass_pane")) : plaster);
                    put(u1, base + h, v, window ? Mix(w_.id("light_blue_stained_glass_pane")) : Mix(w_.id(v < v0 + 3 ? accent : panel)));
                }
            }
            // The floor above.
            fill(u0, base + kStorey, v0, u1, base + kStorey, v1, floor + 1 == floors ? "smooth_quartz" : winter_ ? "spruce_planks" : "smooth_quartz");
            if (floor > 0) {
                for (int room = 0; room < rooms; ++room) {
                    bedroom(u0 + room * kRoom, base, v0, corridor, room);
                }
                // Balcony rails and the walls between neighbours.
                for (int u = u0; u < tower; ++u) {
                    const int a = (u - u0) % kRoom;
                    put(u, base + 1, v0, a == 0 ? accent : "light_blue_stained_glass_pane");
                    if (a == 0) {
                        for (int h = 1; h < kStorey; ++h) {
                            put(u, base + h, v0, accent);
                            put(u, base + h, v0 + 1, panel);
                        }
                    }
                }
                put(tower - 1 + 1, base + 1, v0, accent);
            }
            // Corridor.
            for (int u = u0 + 1; u < u1; ++u) {
                if (floor > 0) {
                    put(u, base + 1, corridor + 2, std::string(paint_.one) + "_carpet");
                    put(u, base + 1, corridor + 1, std::string(paint_.one) + "_carpet");
                }
                if ((u - u0) % 6 == 3) {
                    put(u, base + kStorey, corridor + 1, "sea_lantern");
                }
            }
            if (floor + 1 <= floors) {
                stairs(tower - 1, base, rear - 2, kStorey);
            }
        }
        lobby(u0, y, v0, corridor, tower);
        // A canopy over the way in, and the name in lights on the roof.
        door(tower + 2, y + 1, v0, Side::front, "dark_oak");
        door(tower + 3, y + 1, v0, Side::front, "dark_oak");
        for (int u = tower; u <= u1; ++u) {
            for (int v = v0 - 3; v < v0; ++v) {
                put(u, y + 4, v, v == v0 - 3 ? wool(u % 2 == 0 ? paint_.one : "white") : slab("smooth_quartz", true));
            }
        }
        const int top = y + floors * kStorey;
        for (int u = u0; u <= u1; ++u) {
            for (int v = v0; v <= v1; ++v) {
                if (u == u0 || u == u1 || v == v0 || v == v1) {
                    put(u, top + 1, v, "glass_pane");
                }
            }
        }
        // The stairs come out through a small house on the roof.
        for (int u = tower - 3; u <= u1 - 1; ++u) {
            for (int v = rear - 5; v <= rear - 1; ++v) {
                const bool shell = u == tower - 3 || u == u1 - 1 || v == rear - 5 || v == rear - 1;
                for (int h = 1; h <= 3; ++h) {
                    if (shell) {
                        put(u, top + h, v, plaster);
                    }
                }
                put(u, top + 4, v, slab("smooth_quartz"));
            }
        }
        door(tower - 1, top + 1, rear - 5, Side::front, "dark_oak");
        for (int i = 0; i < 3; ++i) {
            table(u0 + 4 + i * 6, top + 1, v0 + 4, true);
        }
        for (int u = u0 + 3; u <= u0 + 15; ++u) {
            put(u, top + 1, rear - 2, u % 3 == 0 ? "potted_flowering_azalea_bush" : "azalea_leaves[persistent=true]");
        }
        for (int h = 1; h <= 9; ++h) {
            for (int u = tower + 1; u <= tower + 3; ++u) {
                put(u, top + h, v0 + 1, h % 3 == 0 ? "sea_lantern" : accent);
            }
        }
        (void)wide;
    }

    void bedroom(int u, int base, int v0, int corridor, int number) {
        constexpr int kRoom = 6;
        const std::string_view colour = rng_.of(kPaints).one;
        for (int h = 1; h <= 3; ++h) {
            for (int v = v0 + 2; v <= corridor; ++v) {
                put(u + kRoom, base + h, v, "white_concrete");
            }
            for (int a = 1; a < kRoom; ++a) {
                put(u + a, base + h, corridor, "white_concrete");
            }
        }
        door(u + 2, base + 1, corridor, Side::back, "birch");
        door(u + 4, base + 1, v0 + 2, Side::front, "birch");  // out to the balcony
        for (int a = 1; a <= 5; ++a) {
            for (int v = v0 + 4; v <= v0 + 8; ++v) {
                put(u + a, base + 1, v, std::string(number % 2 == 0 ? "light_gray" : "white") + "_carpet");
            }
        }
        const std::string bed = std::string(colour) + "_bed";
        for (const int a : {1, 2}) {
            const int v = v0 + 5 + (a - 1);
            put(u + 2, base + 1, v, f_.facing(bed, Side::left, "occupied=false,part=foot"));
            put(u + 1, base + 1, v, f_.facing(bed, Side::left, "occupied=false,part=head"));
        }
        put(u + 1, base + 1, v0 + 7, "barrel[facing=up,open=false]");
        put(u + 1, base + 2, v0 + 7, "lantern[hanging=false]");
        put(u + 5, base + 1, v0 + 7, stair("birch", Side::right));
        put(u + 5, base + 1, v0 + 9, "bookshelf");
        put(u + 5, base + 2, v0 + 9, "bookshelf");
        put(u + 1, base + 1, v0 + 10, "quartz_block");
        put(u + 1, base + 1, v0 + 9, "water_cauldron[level=3]");
        put(u + 1, base + 1, v0 + 1, stair("birch", Side::left));
        put(u + 3, base + 4, v0 + 6, "sea_lantern");
    }

    void lobby(int u0, int y, int v0, int corridor, int tower) {
        for (int v = v0 + 6; v <= v0 + 9; ++v) {
            put(tower - 3, y + 1, v, "dark_oak_planks");
            put(tower - 3, y + 2, v, v == v0 + 7 ? "bell[attachment=floor,facing=north,powered=false]" : "air");
        }
        for (int u = u0 + 3; u < tower - 6; u += 6) {
            table(u + 1, y + 1, v0 + 4, false);
            table(u + 1, y + 1, v0 + 8, false);
            put(u + 1, y + 4, v0 + 6, "sea_lantern");
        }
        for (int u = u0 + 2; u < tower - 4; ++u) {
            put(u, y + 1, corridor + 3, u % 5 == 0 ? "bookshelf" : u % 5 == 1 ? "potted_bamboo" : "polished_andesite");
        }
    }

    // One flight along u in the strip at the back; each storey's flight stands over the one below.
    void stairs(int u, int base, int v, int storey) {
        for (int i = 0; i < storey; ++i) {
            for (int b = 0; b <= 1; ++b) {
                for (int k = 1; k <= storey - 1 && i > 0; ++k) {
                    if (base + i + k + 1 <= base + storey) {
                        put(u + i, base + i + k + 1, v + b, "air");
                    }
                }
                put(u + i, base + storey, v + b, i == storey - 1 ? stair("smooth_quartz", Side::right) : "air");
                if (i < storey - 1) {
                    put(u + i, base + i + 1, v + b, stair("smooth_quartz", Side::right));
                }
            }
        }
    }

    static constexpr int kBeachRows = 32;
    World& w_;
    const Resort& r_;
    Frame f_;
    Rng rng_;
    Paint paint_;
    bool winter_, city_;
    std::string wood_;
    BlockId sand_id_ = 0, wet_id_ = 0;
    std::vector<std::array<int, 4>> taken_;
};

}  // namespace

void level_resort(const Resort& r, Map<float>& height, Map<unsigned char>& used) {
    const int x0 = r.region_x * region_size, z0 = r.region_z * region_size;
    const int pier_end = r.pier_at > 0 ? r.sea_end : 0;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const auto [u, v] = local_of(r, x0 + x, z0 + z);
            const int beside = std::max({0, -u, u - (r.length - 1)});
            const int behind = std::max(0, v - r.back), before = std::max(0, r.sea_end - v);
            if (beside > kFade || behind > kFade || before > kFade) {
                continue;
            }
            const int to_border = std::min({x, z, region_size - 1 - x, region_size - 1 - z});
            const double weight = smoothstep(kFade, 0, beside) * smoothstep(kFade, 0, behind) * smoothstep(kFade, 0, before) * smoothstep(0, 7, to_border);
            const bool marina = in_marina(r, u);
            // The harbour is deep right up to its wall; elsewhere the sea floor slopes.
            const double d = v - (marina ? r.quay : shore_at(r, u));
            double level = 0;
            if (v >= r.promenade) {
                level = kPromenadeY + 0.3;
            } else if (marina) {
                level = d >= 0 ? kQuayY + 0.3 : sea_level - 5.5;
                if (d < 0) {
                    level = std::min(static_cast<double>(height(x, z)), level);  // dredged where it is not deep enough
                }
            } else if (d >= 0) {
                level = std::min(sea_level + 0.1 + d * 0.17, kBeachY + 0.3);
            } else {
                // Shallow enough to stand in for a good way out.
                level = sea_level - 0.6 - std::min(6.5, -d * 0.13);
                level = lerp(level, std::min(level, static_cast<double>(height(x, z))), smoothstep(22, 45, -d));
            }
            height(x, z) = static_cast<float>(lerp(height(x, z), level, weight));
            const bool built = beside == 0 && behind == 0 &&
                               (marina ? d > -46 : d > -kBuoys - 5 || (pier_end != 0 && std::abs(u - r.pier_at) < 21 && v >= pier_end));
            if (built) {
                used(x, z) = 1;
            }
        }
    }
}

void build_resort(World& world, const Resort& resort) { Builder(world, resort).build(); }

namespace {

constexpr int kLightGround = 15;  // half the width of the level ground round a lighthouse
constexpr int kCottage = 8;       // from the tower to the middle of the keeper's cottage

}  // namespace

void level_lighthouse(const Lighthouse& light, int region_x0, int region_z0, Map<float>& height, Map<unsigned char>& used) {
    const int cx = light.x - region_x0 + dx(light.land) * kCottage / 2, cz = light.z - region_z0 + dz(light.land) * kCottage / 2;
    constexpr int kSlope = 8;
    for (int z = std::max(0, cz - kLightGround - kSlope); z <= std::min(region_size - 1, cz + kLightGround + kSlope); ++z) {
        for (int x = std::max(0, cx - kLightGround - kSlope); x <= std::min(region_size - 1, cx + kLightGround + kSlope); ++x) {
            const double out = std::hypot(x - cx, z - cz) - kLightGround;
            const int to_border = std::min({x, z, region_size - 1 - x, region_size - 1 - z});
            height(x, z) = static_cast<float>(lerp(height(x, z), light.y + 0.3, smoothstep(kSlope, 0, out) * smoothstep(0, 6, to_border)));
            if (out < -1) {
                used(x, z) = 1;
            }
        }
    }
}

void build_lighthouse(World& w, const Lighthouse& light) {
    Rng rng(hash_at(0x11687, light.x, light.y, light.z));
    static constexpr std::array kBands{"red_concrete", "red_concrete", "blue_concrete", "black_concrete", "orange_concrete"};
    const BlockId band = w.id(rng.of(kBands)), white = w.id("white_concrete"), glass = w.id("glass"), lamp = w.id("sea_lantern");
    const Mix footing = w.mix({{"stone_bricks", 4}, {"andesite", 1}, {"cobblestone", 1}});
    const Mix path = w.mix({{"gravel", 2}, {"dirt_path", 2}, {"coarse_dirt", 1}});
    const int x = light.x, z = light.z, y = light.y, tall = rng.pick(24, 34);
    const Dir land = light.land, side = turn(land, 1);
    const auto radius = [&](int h) { return h < 3 ? 5.2 : lerp(4.6, 3.1, static_cast<double>(h) / tall); };
    for (int h = 0; h <= tall; ++h) {
        const double r = radius(h);
        for (int oz = -7; oz <= 7; ++oz) {
            for (int ox = -7; ox <= 7; ++ox) {
                const double d = std::hypot(ox, oz);
                if (d >= r) {
                    continue;
                }
                const bool wall = d >= r - 1.15;
                const bool floor = h % 6 == 0;
                if (wall) {
                    w.set(x + ox, y + h, z + oz, h < 3 ? footing.at(x + ox, y + h, z + oz) : (h / 5) % 2 == 0 ? white : band);
                } else {
                    w.set(x + ox, y + h, z + oz, floor ? w.id("spruce_planks") : air);
                }
            }
        }
    }
    // A ladder up the wall away from the door, through every floor, and windows on the way.
    int back = 1;
    const BlockId ladder = w.id("ladder[facing=" + std::string(name_of(land)) + ",waterlogged=false]"), planks = w.id("spruce_planks");
    for (int h = 1; h <= tall + 1; ++h) {
        back = 1;
        w.set(x - dx(land) * (back + 1), y + h, z - dz(land) * (back + 1), planks);
        w.set(x - dx(land) * back, y + h, z - dz(land) * back, ladder);
        if (h % 6 == 3 && h > 5) {
            const int out = static_cast<int>(std::ceil(radius(h))) - 1;
            for (const Dir d : {side, opposite(side)}) {
                w.set(x + dx(d) * out, y + h, z + dz(d) * out, w.id("glass_pane"));
                w.set(x + dx(d) * out, y + h + 1, z + dz(d) * out, w.id("glass_pane"));
            }
        }
        if (h % 6 == 5) {
            w.set(x + dx(side), y + h, z + dz(side), w.id("lantern[hanging=true]"));
        }
    }
    for (int h = 1; h <= 2; ++h) {
        for (int k = 3; k <= 5; ++k) {
            w.set(x + dx(land) * k, y + h, z + dz(land) * k, air);
        }
        w.set(x + dx(land) * 4, y + h, z + dz(land) * 4,
              w.id("spruce_door[facing=" + std::string(name_of(land)) + ",half=" + (h == 1 ? "lower" : "upper") + ",hinge=left,open=false,powered=false]"));
    }
    // The gallery and the lamp room.
    const int top = y + tall + 1;
    for (int oz = -6; oz <= 6; ++oz) {
        for (int ox = -6; ox <= 6; ++ox) {
            const double d = std::hypot(ox, oz);
            const bool hatch = ox == -dx(land) && oz == -dz(land);
            if (d < 6.2 && !hatch) {
                w.set(x + ox, top, z + oz, w.id("smooth_stone"));
            }
            if (d < 6.2 && d >= 5.2) {  // the walk is two wide, so one can go all the way round
                w.set(x + ox, top + 1, z + oz, w.id("iron_bars"));
            }
            for (int h = 1; h <= 4 && d < 3.2 && d >= 2.2; ++h) {
                w.set(x + ox, top + h, z + oz, glass);
            }
            if (d < 3.6) {
                w.set(x + ox, top + 5, z + oz, band);
            }
            if (d < 2.3) {
                w.set(x + ox, top + 6, z + oz, band);
            }
        }
    }
    for (int h = 1; h <= 2; ++h) {
        w.set(x + dx(land) * 3, top + h, z + dz(land) * 3, air);  // out onto the gallery
        w.set(x + dx(land) * 2, top + h, z + dz(land) * 2, air);
    }
    for (int h = 1; h <= 4; ++h) {
        w.set(x, top + h, z, h == 1 ? w.id("polished_andesite") : lamp);
    }
    w.set(x, top + 7, z, band);
    w.set(x, top + 8, z, w.id("waxed_lightning_rod[facing=up]"));
    // The keeper's cottage beside the path.
    const int cx = x + dx(land) * kCottage + dx(side) * 7, cz = z + dz(land) * kCottage + dz(side) * 7;
    const Lot lot{cx - 4, cz - 4, cx + 4, cz + 4, y, opposite(side), District::docks};
    const std::vector<Style> styles = styles_for(w, lot.district, lot.width(), lot.depth());
    build_house(w, lot, styles[static_cast<std::size_t>(rng.pick(0, static_cast<int>(styles.size()) - 1))], Rng(rng.bits()));
    for (int k = 5; k <= kLightGround + 2; ++k) {
        for (int a = -1; a <= 0; ++a) {
            const int px = x + dx(land) * k + dx(side) * a, pz = z + dz(land) * k + dz(side) * a;
            if (w.get(px, y + 1, pz) == air && w.get(px, y, pz) != air) {
                w.set(px, y, pz, path.at(px, y, pz));
            }
        }
    }
}
