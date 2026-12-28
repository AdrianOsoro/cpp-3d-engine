#include "metro/tower.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>

#include "building/lift.hpp"

namespace {

constexpr int kStorey = 4;   // from one floor to the next
constexpr int kLobby = 6;
constexpr int kCoreLong = 8, kCoreWide = 5;

class Builder {
public:
    Builder(World& world, const TowerPlan& plan, const TowerLook& look, Rng rng)
        : w_(world), p_(plan), look_(look), rng_(rng), seed_(rng_.bits()), cx_((plan.x0 + plan.x1) / 2), cz_((plan.z0 + plan.z1) / 2) {}

    void build() {
        plan_lift();
        int y = p_.ground;
        for (int floor = 0; floor < p_.floors; ++floor) {
            const int height = floor == 0 ? kLobby : kStorey;
            storey(floor, y, height);
            y += height;
        }
        roof(y);
        entrance();
        core(y);
        if (lift_) {
            build_lift(w_, *lift_);
        }
    }

private:
    // Beside the stairs, wherever every floor has room for it; low houses and narrow tops do without.
    void plan_lift() {
        if (p_.floors < 4) {
            return;
        }
        // The shaft's far wall is the stairwell's.
        LiftPlan lift{cx_ + kCoreLong / 2 + 2, cz_ + kCoreWide / 2, Dir::south, -1, {}, 0};
        int y = p_.ground;
        for (int floor = 0; floor < p_.floors; ++floor) {
            const LiftFootprint need = footprint(lift);
            for (int x = need.x0; x <= need.x1; ++x) {
                for (int z = need.z0; z <= need.z1; ++z) {
                    if (!within(x, z, floor) || edge(x, z, floor)) {
                        return;
                    }
                }
            }
            lift.floors.push_back(y);
            y += floor == 0 ? kLobby : kStorey;
        }
        lift.top = y - 1;
        lift_ = lift;
    }
    bool in_lift(int x, int z) const {
        if (!lift_) {
            return false;
        }
        const LiftFootprint f = footprint(*lift_);
        return x >= f.x0 && x <= f.x1 && z >= f.z0 && z <= f.z1;
    }

    bool within(int x, int z, int floor) const {
        const int in = std::min({x - p_.x0, p_.x1 - x, z - p_.z0, p_.z1 - z});
        if (in < 0) {
            return false;
        }
        const double half_x = (p_.x1 - p_.x0) / 2.0, half_z = (p_.z1 - p_.z0) / 2.0;
        switch (p_.outline) {
            case Outline::box: return true;
            case Outline::chamfered: return std::min(x - p_.x0, p_.x1 - x) + std::min(z - p_.z0, p_.z1 - z) >= 4;
            case Outline::round: return std::hypot((x - p_.x0 - half_x) / (half_x + 0.4), (z - p_.z0 - half_z) / (half_z + 0.4)) <= 1;
            case Outline::stepped: {
                const int shrink = floor * 3 / std::max(1, p_.floors) * 3;
                return in >= std::min(shrink, static_cast<int>(std::min(half_x, half_z)) - 6);
            }
            case Outline::ell: return !(x > cx_ + 5 && z > cz_ + 5);
        }
        return false;
    }
    bool edge(int x, int z, int floor) const {
        return std::ranges::any_of(all_dirs, [&](Dir d) { return !within(x + dx(d), z + dz(d), floor); });
    }
    bool in_core(int x, int z) const { return x >= cx_ - kCoreLong / 2 && x < cx_ + kCoreLong / 2 && z >= cz_ - kCoreWide / 2 && z <= cz_ + kCoreWide / 2; }

    void storey(int floor, int y, int height) {
        const BlockId light = w_.id("sea_lantern"), glass = look_.window;
        const bool shop = floor == 0 && p_.shops_below;
        const BlockId clear = w_.id("glass"), ceiling = w_.id("smooth_quartz");
        const BlockId boards = w_.id(p_.inside == Inside::flats ? "birch_planks" : "light_gray_concrete");
        for (int z = p_.z0; z <= p_.z1; ++z) {
            for (int x = p_.x0; x <= p_.x1; ++x) {
                if (!within(x, z, floor)) {
                    continue;
                }
                const bool rim = edge(x, z, floor);
                w_.set(x, y, z, rim ? look_.band : floor == 0 ? w_.id((x + z) % 2 == 0 ? "polished_andesite" : "polished_diorite") : boards);
                for (int h = 1; h < height; ++h) {
                    if (!rim) {
                        w_.set(x, y + h, z, air);
                        continue;
                    }
                    const bool side_x = !within(x - 1, z, floor) || !within(x + 1, z, floor);
                    const int along = side_x ? z - p_.z0 : x - p_.x0;
                    const bool corner = side_x && (!within(x, z - 1, floor) || !within(x, z + 1, floor));
                    const bool pier = (corner && p_.outline != Outline::round) || along % look_.pier_every == 0;
                    const bool sill = !look_.full_height_glass && floor > 0 && h == 1;
                    w_.set(x, y + h, z, pier || sill || (shop && h == height - 1) ? look_.wall.at(x, y + h, z) : shop ? clear : glass);
                }
                if (!rim && floor + 1 < p_.floors + 1 && (x - cx_) % 5 == 0 && (z - cz_) % 5 == 0 && !in_core(x, z) && !in_lift(x, z)) {
                    lights_.push_back({x, y + height, z});
                }
                // Balconies and ledges give the front some depth.
                if (rim && floor > 0) {
                    for (const Dir d : all_dirs) {
                        const int ox = x + dx(d), oz = z + dz(d);
                        if (within(ox, oz, floor) || w_.get(ox, y, oz) != air) {
                            continue;
                        }
                        const int along = dx(d) != 0 ? z - p_.z0 : x - p_.x0;
                        if (p_.inside == Inside::flats && along % (2 * look_.pier_every) > look_.pier_every) {
                            w_.set(ox, y, oz, look_.band);
                            w_.set(ox, y + 1, oz, w_.id("iron_bars"));
                        } else if (!look_.full_height_glass) {
                            w_.set(ox, y, oz, w_.id(std::format("{}[facing={},half=top]", look_.trim_stairs, name_of(opposite(d)))));
                        }
                    }
                }
                if (shop && rim) {
                    for (const Dir d : all_dirs) {
                        const int ox = x + dx(d), oz = z + dz(d);
                        if (!within(ox, oz, 0) && w_.get(ox, y + height - 2, oz) == air) {
                            w_.set(ox, y + height - 2, oz, w_.id((x + z) % 2 == 0 ? look_.awning + "_wool" : "white_wool"));
                        }
                    }
                }
            }
        }
        for (const Vec3& at : lights_) {
            pending_.push_back(at);
        }
        lights_.clear();
        // The lights hang in the slab above, which the next floor would overwrite.
        if (floor > 0) {
            place_lights(y, light);
        }
        if (floor + 1 == p_.floors) {
            last_ceiling_ = ceiling;
        }
        furnish(floor, y);
    }

    void place_lights(int y, BlockId light) {
        std::erase_if(pending_, [&](const Vec3& at) {
            if (at.y != y) {
                return false;
            }
            w_.set(at.x, at.y, at.z, light);
            return true;
        });
    }

    void furnish(int floor, int y) {
        const Inside use = floor == 0 ? (p_.shops_below ? Inside::shop : Inside::offices) : p_.inside;
        if (floor == 0 && !p_.shops_below) {
            // A reception desk and some seats.
            for (int i = -2; i <= 2; ++i) {
                put(cx_ + i, y + 1, cz_ + dz(p_.front) * 6 + dx(p_.front) * 0, "smooth_quartz_slab[type=top]", floor);
            }
            return;
        }
        for (int z = p_.z0 + 3; z <= p_.z1 - 3; z += 4) {
            for (int x = p_.x0 + 3; x <= p_.x1 - 4; x += 5) {
                if (in_core(x, z) || in_core(x + 2, z) || in_core(x + 1, z + 1) || in_core(x - 1, z) || in_core(x, z - 1)) {
                    continue;
                }
                const double roll = unit_at(seed_, x, y, z);
                if (use == Inside::offices) {
                    put(x, y + 1, z, "smooth_quartz_slab[type=top]", floor);
                    put(x + 1, y + 1, z, "smooth_quartz_slab[type=top]", floor);
                    put(x, y + 2, z, roll < 0.7 ? "black_stained_glass_pane" : "potted_fern", floor);  // a screen
                    put(x, y + 1, z + 1, "warped_stairs[facing=south,half=bottom]", floor);
                } else if (use == Inside::flats) {
                    if (roll < 0.3) {
                        put(x, y + 1, z, "light_blue_bed[facing=east,part=foot]", floor);
                        put(x + 1, y + 1, z, "light_blue_bed[facing=east,part=head]", floor);
                    } else if (roll < 0.55) {
                        put(x, y + 1, z, "quartz_stairs[facing=west,half=bottom]", floor);
                        put(x, y + 1, z + 1, "quartz_stairs[facing=west,half=bottom]", floor);
                        put(x + 2, y + 1, z, "birch_slab[type=bottom]", floor);
                    } else if (roll < 0.8) {
                        put(x, y + 1, z, "smoker[facing=south]", floor);
                        put(x + 1, y + 1, z, "water_cauldron[level=3]", floor);
                        put(x + 2, y + 1, z, "barrel[facing=up]", floor);
                    } else {
                        put(x, y + 1, z, "bookshelf", floor);
                        put(x, y + 2, z, "bookshelf", floor);
                    }
                } else {
                    static constexpr std::array kGoods{"barrel[facing=up]", "bookshelf", "melon", "pumpkin", "hay_block[axis=y]", "white_wool", "composter[level=8]", "decorated_pot", "red_wool", "cake"};
                    for (int i = 0; i < 3; ++i) {
                        put(x + i, y + 1, z, kGoods[hash_at(seed_, x + i, y, z) % kGoods.size()], floor);
                    }
                }
            }
        }
    }

    void put(int x, int y, int z, std::string_view state, int floor) {
        if (within(x, z, floor) && !edge(x, z, floor) && !in_lift(x, z)) {
            w_.set(x, y, z, w_.id(state));
        }
    }

    // One straight flight per floor, all above each other; you walk back beside it to reach the next.
    void core(int top) {
        const BlockId wall = w_.id("light_gray_concrete"), step = w_.id("polished_andesite_stairs[facing=east,half=bottom]");
        const int x0 = cx_ - kCoreLong / 2, x1 = cx_ + kCoreLong / 2 - 1, z0 = cz_ - kCoreWide / 2, z1 = cz_ + kCoreWide / 2;
        for (int y = p_.ground + 1; y <= top + 3; ++y) {
            for (int x = x0; x <= x1; ++x) {
                for (int z = z0; z <= z1; ++z) {
                    const bool rim = x == x0 || x == x1 || z == z0 || z == z1;
                    if (rim) {
                        w_.set(x, y, z, wall);
                    } else if (y > top) {
                        w_.set(x, y, z, air);
                    }
                }
            }
        }
        for (int x = x0; x <= x1; ++x) {
            for (int z = z0; z <= z1; ++z) {
                w_.set(x, top + 4, z, w_.id("smooth_stone"));
            }
        }
        int y = p_.ground;
        for (int floor = 0; floor <= p_.floors; ++floor) {
            const int height = floor == 0 ? kLobby : kStorey;
            // The door out of the stairwell, on the side people come back along.
            for (int h = 1; h <= 2; ++h) {
                w_.set(x0 + 1, y + h, z1, air);
                w_.set(x0 + 1, y + h, z1 - 1, air);
            }
            w_.set(x0 + 1, y + 3, z1 - 1, air);
            w_.set(x1 - 1, y + 3, z1 - 1, w_.id("lantern[hanging=true]"));
            if (floor < p_.floors) {
                flight(x0, z0, y, height, step);
            }
            y += height;
        }
    }

    void flight(int x0, int z0, int y, int height, BlockId step) {
        // The lobby is taller: its flight begins two steps further back, round the corner of the stairwell.
        const int lane = z0 + 1;
        const int first = x0 + 1 + (kStorey + 1 - std::min(height, kStorey + 1)) ;
        for (int i = 0; i < height; ++i) {
            const int x = height > kStorey && i < 2 ? x0 + 1 + i : first + i - (height > kStorey ? 0 : 0);
            const int at = std::min(x, x0 + kCoreLong - 2);
            w_.set(at, y + 1 + i, lane, step);
            for (int k = y + 1; k < y + 1 + i; ++k) {
                if (w_.get(at, k, lane) == air) {
                    w_.set(at, k, lane, w_.id("light_gray_concrete"));
                }
            }
            for (int h = 1; h <= 3; ++h) {
                w_.set(at, y + 1 + i + h, lane, air);
            }
        }
    }

    void entrance() {
        const Dir side = turn(p_.front, 1);
        int x = cx_, z = cz_;
        while (within(x + dx(p_.front), z + dz(p_.front), 0)) {
            x += dx(p_.front);
            z += dz(p_.front);
        }
        const std::string door = std::format("birch_door[facing={},hinge=left,open=false,powered=false,half=", name_of(opposite(p_.front)));
        for (int i = -2; i <= 2; ++i) {
            const int px = x + dx(side) * i, pz = z + dz(side) * i;
            for (int h = 1; h <= 4; ++h) {
                const bool opening = std::abs(i) <= 1 && h <= 2;
                w_.set(px, p_.ground + h, pz, opening && i == 0 ? w_.id(door + (h == 1 ? "lower]" : "upper]")) : opening ? w_.id("glass_pane") : h == 4 || std::abs(i) == 2 ? look_.band : w_.id("glass"));
            }
            for (int out = 1; out <= 3; ++out) {
                w_.set(px + dx(p_.front) * out, p_.ground + 4, pz + dz(p_.front) * out, w_.id("smooth_stone_slab[type=top]"));
            }
            // Keep the way in clear.
            for (int in = 1; in <= 2; ++in) {
                for (int h = 1; h <= 2; ++h) {
                    w_.set(px - dx(p_.front) * in, p_.ground + h, pz - dz(p_.front) * in, air);
                }
            }
        }
    }

    void roof(int y) {
        const int floor = p_.floors - 1;
        for (int z = p_.z0; z <= p_.z1; ++z) {
            for (int x = p_.x0; x <= p_.x1; ++x) {
                if (!within(x, z, floor)) {
                    // A terrace on every step of a stepped tower.
                    continue;
                }
                const bool rim = edge(x, z, floor);
                w_.set(x, y, z, rim ? look_.band : w_.id("smooth_stone"));
                if (rim) {
                    w_.set(x, y + 1, z, look_.wall.at(x, y + 1, z));
                }
            }
        }
        if (p_.outline == Outline::stepped) {
            int level = p_.ground + kLobby;
            for (int f = 1; f < p_.floors; ++f) {
                for (int z = p_.z0; z <= p_.z1; ++z) {
                    for (int x = p_.x0; x <= p_.x1; ++x) {
                        if (within(x, z, f - 1) && !within(x, z, f)) {
                            w_.set(x, level, z, edge(x, z, f - 1) ? look_.band : w_.id("grass_block[snowy=false]"));
                            w_.set(x, level + 1, z, edge(x, z, f - 1) ? w_.id("glass_pane") : w_.id((x + z) % 3 == 0 ? "azalea_leaves[persistent=true]" : "short_grass"));
                        }
                    }
                }
                level += kStorey;
            }
        }
        const double roll = rng_.unit();
        const int width = std::min(p_.x1 - p_.x0, p_.z1 - p_.z0);
        // Air conditioning on every roof; a mast or a helipad on the tall ones.
        for (int i = 0; i < 4; ++i) {
            const int ax = cx_ + (i % 2 == 0 ? -1 : 1) * (width / 4 + 1), az = cz_ + (i < 2 ? -1 : 1) * (width / 4 + 1);
            if (within(ax + 1, az + 1, floor) && within(ax, az, floor) && !edge(ax + 1, az + 1, floor) && !edge(ax, az, floor) && !in_core(ax, az) && !in_core(ax + 1, az + 1)) {
                for (int a = 0; a <= 1; ++a) {
                    for (int b = 0; b <= 1; ++b) {
                        w_.set(ax + a, y + 1, az + b, w_.id("iron_block"));
                        w_.set(ax + a, y + 2, az + b, w_.id("iron_trapdoor[facing=north,half=bottom,open=false]"));
                    }
                }
            }
        }
        if (p_.floors > 14 && roll < 0.55) {
            const int tall = 8 + p_.floors / 2;
            for (int h = 5; h <= 4 + tall && y + h < top_y - 2; ++h) {
                w_.set(cx_, y + h, cz_, w_.id(h < tall / 2 ? "iron_block" : h == 4 + tall ? "redstone_block" : "iron_bars"));
            }
        } else if (p_.floors > 10 && width > 20) {
            for (int a = -4; a <= 4; ++a) {
                for (int b = -4; b <= 4; ++b) {
                    const double d = std::hypot(a, b);
                    if (d < 4.5) {
                        const bool h_mark = (std::abs(a) == 2 && std::abs(b) <= 2) || (b == 0 && std::abs(a) < 2);
                        const BlockId paint = w_.id(d > 3.5 ? "yellow_concrete" : h_mark ? "white_concrete" : "gray_concrete");
                        w_.set(cx_ + a, y + 5, cz_ + b, paint);
                    }
                }
            }
        }
    }

    World& w_;
    TowerPlan p_;
    const TowerLook& look_;
    Rng rng_;
    std::uint64_t seed_;
    int cx_, cz_;
    std::optional<LiftPlan> lift_;
    std::vector<Vec3> lights_, pending_;
    BlockId last_ceiling_ = air;
};

}  // namespace

void build_tower(World& world, const TowerPlan& plan, const TowerLook& look, Rng rng) { Builder(world, plan, look, rng).build(); }
