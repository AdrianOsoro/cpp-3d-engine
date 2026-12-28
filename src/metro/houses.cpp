#include "metro/houses.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "interior/room.hpp"

namespace metro {

namespace {

constexpr int kFront = 6;   // the front wall; the drive lies before it
constexpr int kRise = 4;
constexpr int kGarage = 5;  // the wall between the garage and the house

class Villa {
public:
    Villa(const Kit& kit, const HouseLook& look, std::uint64_t seed)
        : k_(kit), look_(look), rng_(seed), seed_(seed), w_(kit.width()), d_(kit.depth()), back_(std::min(kFront + 10, kit.depth() - 5)), right_(w_ - 2), rooms_wall_(back_ - 4) {}

    void build() {
        for (int floor = 0; floor < 2; ++floor) {
            shell(floor);
        }
        roof();
        inside();
        openings();
        furnish();
        front_garden();
        back_garden();
    }

private:
    int door_u() const { return kGarage + 2; }

    void shell(int floor) {
        const int h = floor * kRise;
        const BlockId accent = k_.id(look_.accent), boards = k_.id(floor == 0 ? "birch_planks" : "oak_planks"), glass = k_.id(look_.glass);
        const Mix upper(k_.id(look_.upper));
        k_.box(1, h, kFront, right_, h, back_, boards);
        k_.ring(1, h, kFront, right_, h, back_, accent);
        k_.clear(2, h + 1, kFront + 1, right_ - 1, h + kRise - 1, back_ - 1);
        k_.ring(1, h + 1, kFront, right_, h + kRise - 1, back_, floor == 0 ? look_.wall : upper);
        for (const int u : {1, right_}) {
            for (const int v : {kFront, back_}) {
                k_.box(u, h + 1, v, u, h + kRise - 1, v, accent);
            }
        }
        // Windows: a pair in each room at the front, more towards the garden, one at each side.
        const auto window = [&](int u, int v, Side out, int wide) {
            const bool along_u = dv(out) != 0;
            for (int i = 0; i < wide; ++i) {
                const int cu = u + (along_u ? i : 0), cv = v + (along_u ? 0 : i);
                k_.put(cu, h + 2, cv, glass);
                k_.put(cu, h + 3, cv, glass);
                const int ou = cu + du(out), ov = cv + dv(out);
                if (k_.empty(ou, h + 1, ov)) {
                    k_.put(ou, h + 1, ov, k_.stairs(look_.trim, across(out), true));
                }
                if (look_.arched && k_.empty(ou, h + 4, ov)) {
                    k_.put(ou, h + 4, ov, k_.stairs(look_.trim, across(out), true));
                }
            }
        };
        if (floor == 0) {
            window(door_u() + 2, kFront, Side::front, std::max(2, right_ - door_u() - 4));
        } else {
            window(3, kFront, Side::front, 2);
            window(door_u() + 2, kFront, Side::front, right_ - door_u() - 4 > 3 ? 3 : 2);
        }
        for (int u = floor == 0 ? 10 : 3; u + 1 < right_ - 1; u += 4) {
            window(u, back_, Side::back, 2);
        }
        window(right_, kFront + 3, Side::right, 2);
        window(1, back_ - 3, Side::left, 2);
        // A band between the floors.
        if (floor == 1) {
            for (int u = 1; u <= right_; ++u) {
                k_.put(u, h, kFront - 1, k_.stairs(look_.trim, Side::back, true));
                if (k_.empty(u, h, back_ + 1)) {
                    k_.put(u, h, back_ + 1, k_.stairs(look_.trim, Side::front, true));
                }
            }
        }
    }

    // The stairs climb along the back wall; upstairs a landing beside them leads to every room.
    void stairs_up(int h) const {
        constexpr int kFirst = 3;
        for (int u = kFirst; u < kFirst + kRise; ++u) {
            const int step = h + 1 + u - kFirst;
            k_.clear(u, step, back_ - 1, u, step + 3, back_ - 1);
            k_.put(u, step, back_ - 1, k_.stairs("oak", Side::right));
            if (h == 0 && step > 1) {
                k_.box(u, 1, back_ - 1, u, step - 1, back_ - 1, "oak_planks");
            }
            k_.put(u, h + kRise + 1, back_ - 2, "oak_fence");
            k_.put(u, h + 1, back_ - 2, h == 0 && u == kFirst ? "oak_fence" : h == 0 ? "bookshelf" : "oak_fence");
        }
    }

    void inside() {
        const BlockId wall = k_.id("white_concrete");
        const int split = (1 + right_) / 2;
        // Downstairs: garage and living room in front, kitchen and stairs behind.
        k_.box(2, 1, rooms_wall_, right_ - 1, kRise - 1, rooms_wall_, wall);
        k_.box(kGarage, 1, kFront + 1, kGarage, kRise - 1, rooms_wall_ - 1, wall);
        k_.box(2, 0, kFront + 1, kGarage - 1, 0, rooms_wall_ - 1, "smooth_stone");
        k_.clear(door_u(), 1, rooms_wall_, door_u() + 1, 2, rooms_wall_);
        k_.door(3, 1, rooms_wall_, Side::front, look_.wood);
        // Upstairs: two bedrooms in front, the landing and a bathroom behind.
        k_.box(2, kRise + 1, rooms_wall_, right_ - 1, 2 * kRise - 1, rooms_wall_, wall);
        k_.box(split, kRise + 1, kFront + 1, split, 2 * kRise - 1, rooms_wall_ - 1, wall);
        k_.box(right_ - 4, kRise + 1, rooms_wall_ + 1, right_ - 4, 2 * kRise - 1, back_ - 1, wall);
        k_.door(split - 2, kRise + 1, rooms_wall_, Side::front, look_.wood);
        k_.door(split + 2, kRise + 1, rooms_wall_, Side::front, look_.wood);
        k_.door(right_ - 4, kRise + 1, rooms_wall_ + 1, Side::right, look_.wood);

        stairs_up(0);
        if (look_.kind == RoofKind::terrace) {
            stairs_up(kRise);
        }

        k_.spot("house living room", door_u(), 0, kFront + 2);
        k_.spot("house kitchen", door_u(), 0, back_ - 3);
        k_.spot("house garage", 3, 0, kFront + 2);
        k_.spot("house bedroom", split - 2, kRise, rooms_wall_ - 1);
        k_.spot("house second bedroom", split + 2, kRise, rooms_wall_ - 1);
        k_.spot("house bathroom", right_ - 3, kRise, rooms_wall_ + 1);
    }

    // The rooms are read from the walls, doors and windows that stand now.
    void furnish() const {
        using enum interior::Purpose;
        const int split = (1 + right_) / 2;
        interior::Blocks blocks(k_.world());
        interior::Wording wording(k_.world());
        const auto wealth = seed_ % 3 == 0 ? interior::Wealth::rich : interior::Wealth::plain;
        const interior::Taste taste = interior::taste_for(static_cast<interior::Manner>(seed_ / 3 % 6), wealth, seed_);
        const auto room = [&](int u0, int v0, int u1, int v1, int h, interior::Purpose purpose, const std::vector<std::pair<int, int>>& clear) {
            const int xs[]{k_.x(u0, v0), k_.x(u1, v1)}, zs[]{k_.z(u0, v0), k_.z(u1, v1)};
            interior::Room r{std::min(xs[0], xs[1]), std::min(zs[0], zs[1]), std::max(xs[0], xs[1]), std::max(zs[0], zs[1]), k_.ground() + h, kRise, purpose};
            for (const auto& [u, v] : clear) {
                r.keep_clear.push_back({k_.x(u, v), k_.ground() + h + 1, k_.z(u, v)});
            }
            interior::furnish_room(blocks, wording, r, taste, hash_at(seed_, u0, h, v0));
        };
        constexpr int kStairFoot = 2, kStairHead = 7;
        const std::vector<std::pair<int, int>> stairs{{kStairFoot, back_ - 1}, {kStairFoot, back_ - 2}, {kStairFoot, back_ - 3}, {kStairHead - 1, back_ - 1}, {kStairHead, back_ - 1}, {kStairHead, back_ - 2}, {kStairHead, back_ - 3}};
        room(kGarage + 1, kFront + 1, right_ - 1, rooms_wall_ - 1, 0, living, {});
        room(2, rooms_wall_ + 1, right_ - 1, back_ - 1, 0, kitchen, stairs);
        room(2, kFront + 1, kGarage - 1, rooms_wall_ - 1, 0, garage, {});
        room(2, kFront + 1, split - 1, rooms_wall_ - 1, kRise, bedroom, {});
        room(split + 1, kFront + 1, right_ - 1, rooms_wall_ - 1, kRise, seed_ % 4 == 0 ? guest : child, {});
        room(right_ - 3, rooms_wall_ + 1, right_ - 1, back_ - 1, kRise, bath, {});
        room(2, rooms_wall_ + 1, right_ - 5, back_ - 1, kRise, hall, stairs);
    }

    void openings() {
        // The garage door is half up, so the garage can be walked into.
        for (int u = 2; u < kGarage; ++u) {
            k_.clear(u, 1, kFront, u, 2, kFront);
            k_.put(u, 3, kFront, "iron_block");
            k_.clear(u, 1, kFront - 1, u, 2, kFront - 1);
        }
        k_.door(door_u(), 1, kFront, Side::back, look_.wood);
        k_.clear(door_u() - 1, 1, kFront - 1, door_u() + 1, 3, kFront - 1);
        // A porch over the front door.
        for (int u = door_u() - 1; u <= door_u() + 1; ++u) {
            k_.put(u, 3, kFront - 1, k_.stairs(look_.trim, Side::back, true));
            k_.put(u, 3, kFront - 2, look_.trim + "_slab[type=top]");
        }
        for (const int u : {door_u() - 1, door_u() + 1}) {
            k_.box(u, 1, kFront - 2, u, 2, kFront - 2, look_.wood + "_fence");
        }
        const int garden_door = 8;
        k_.door(garden_door, 1, back_, Side::front, look_.wood);
        k_.clear(garden_door, 1, back_ + 1, garden_door, 3, back_ + 1);
    }

    void roof() {
        const int top = 2 * kRise;
        switch (look_.kind) {
            case RoofKind::terrace: terrace(top); break;
            case RoofKind::along: pitched(top, true); break;
            case RoofKind::facing: pitched(top, false); break;
        }
    }

    void terrace(int top) const {
        k_.box(1, top, kFront, right_, top, back_, "smooth_stone");
        for (int u = 0; u <= right_ + 1; ++u) {
            for (int v = kFront - 1; v <= back_ + 1; ++v) {
                const bool outside = u == 0 || u == right_ + 1 || v == kFront - 1 || v == back_ + 1;
                const bool edge = u == 1 || u == right_ || v == kFront || v == back_;
                if (outside) {
                    k_.put(u, top, v, look_.trim + "_slab[type=top]");
                } else if (edge) {
                    k_.put(u, top, v, look_.accent);
                    k_.put(u, top + 1, v, look_.arched ? look_.upper : "glass_pane");
                    if (look_.arched && (u + v) % 3 == 0) {
                        k_.put(u, top + 2, v, look_.trim + "_slab[type=bottom]");
                    }
                }
            }
        }
        // A small room keeps rain off the stairs.
        constexpr int kHutRight = 8;
        const int v0 = back_ - 3;
        k_.ring(1, top + 1, v0, kHutRight, top + 3, back_, look_.upper);
        k_.box(1, top + 4, v0, kHutRight, top + 4, back_, look_.accent);
        k_.clear(2, top + 1, v0 + 1, kHutRight - 1, top + 3, back_ - 1);
        k_.door(kHutRight - 1, top + 1, v0, Side::back, look_.wood);
        k_.spot("house roof", kHutRight - 1, top, v0 - 1);
        const int split = right_ / 2;
        for (int v = kFront + 2; v < v0 - 1; ++v) {
            for (int u = 3; u < right_ - 1; ++u) {
                if (u < split - 1) {
                    k_.put(u, top + 1, v, look_.planted ? "azalea_leaves[persistent=true]" : "deepslate_tile_slab[type=bottom]");  // greenery or solar panels
                }
            }
        }
        k_.furnish(split + 2, top + 1, kFront + 2, k_.stairs("birch", Side::back));
        k_.furnish(split + 3, top + 1, kFront + 2, k_.stairs("birch", Side::back));
        k_.furnish(right_ - 1, top + 1, kFront + 1, "potted_azalea_bush");
    }

    // One course of stairs per block of height from both eaves to the ridge, with the gable ends walled in.
    void pitched(int top, bool along) {
        k_.box(1, top, kFront, right_, top, back_, "oak_planks");
        k_.ring(1, top, kFront, right_, top, back_, look_.accent);
        const int a0 = along ? kFront - 1 : 0, a1 = along ? back_ + 1 : right_ + 1;            // across the ridge
        const int b0 = along ? 0 : kFront - 1, b1 = along ? right_ + 1 : back_ + 1;            // along it
        const auto put = [&](int a, int h, int b, std::string_view what) { along ? k_.put(b, h, a, what) : k_.put(a, h, b, what); };
        const Side up_low = along ? Side::back : Side::right, up_high = across(up_low);
        int h = top;
        for (int low = a0, high = a1; low <= high; ++low, --high, ++h) {
            for (int b = b0; b <= b1; ++b) {
                if (low == high) {
                    put(low, h, b, look_.roof_full);
                    continue;
                }
                put(low, h, b, k_.stairs(look_.roof, up_low));
                put(high, h, b, k_.stairs(look_.roof, up_high));
                if (b == b0 || b == b1) {
                    // The edge of the roof has a lining of its own.
                    put(low + 1, h, b, k_.stairs(look_.trim, across(up_low), true));
                    put(high - 1, h, b, k_.stairs(look_.trim, across(up_high), true));
                }
            }
            if (h > top) {
                for (const int b : {b0 + 1, b1 - 1}) {
                    for (int a = low + 1; a < high; ++a) {
                        const bool light = h == top + 2 && std::abs(2 * a - a0 - a1) <= 2;
                        put(a, h, b, light ? look_.glass : look_.upper);
                    }
                }
            }
        }
        // A chimney through the roof, against the side wall.
        const int cu = right_ - 2, cv = along ? back_ - 3 : back_ - 4;
        k_.box(cu, top + 1, cv, cu, h + 1, cv, "bricks");
        k_.put(cu, h + 2, cv, "brick_wall");
        if (along && w_ > 13) {
            dormer(top);
        }
    }

    // A small gabled window in the front slope.
    void dormer(int top) const {
        const int mu = right_ - 5, v = kFront + 1;
        k_.box(mu - 1, top + 1, v, mu + 1, top + 3, v, look_.upper);
        k_.put(mu, top + 2, v, look_.glass);
        for (int deep = v - 1; deep <= v + 3; ++deep) {
            k_.put(mu - 2, top + 3, deep, k_.stairs(look_.roof, Side::right));
            k_.put(mu - 1, top + 4, deep, k_.stairs(look_.roof, Side::right));
            k_.put(mu, top + 5, deep, look_.roof_full);
            k_.put(mu + 1, top + 4, deep, k_.stairs(look_.roof, Side::left));
            k_.put(mu + 2, top + 3, deep, k_.stairs(look_.roof, Side::left));
            if (deep >= v) {
                k_.put(mu, top + 4, deep, look_.upper);
            }
        }
    }

    void front_garden() {
        for (int v = 0; v < kFront; ++v) {
            for (int u = 1; u < kGarage; ++u) {
                k_.put(u, 0, v, "light_gray_concrete");
            }
            k_.put(door_u(), 0, v, "smooth_stone");
        }
        for (int v = 1; v < kFront - 1; ++v) {
            for (int u = door_u() + 2; u < w_ - 1; ++u) {
                const std::uint64_t dice = hash_at(seed_, u, 2, v) % 9;
                static constexpr std::array kFlowers{"poppy", "oxeye_daisy", "cornflower", "short_grass"};
                if (dice < kFlowers.size()) {
                    k_.put(u, 1, v, kFlowers[dice]);
                }
            }
        }
        const std::uint64_t kind = seed_ % 3;
        for (int u = kGarage + 1; u < w_; ++u) {
            if (u != door_u()) {
                k_.put(u, 1, 0, kind == 0 ? "azalea_leaves[persistent=true]" : kind == 1 ? look_.wood + "_fence" : "stone_brick_wall");
            }
        }
        if (kind != 0 && w_ > 14) {
            k_.tree(w_ - 3, 3, rng_.chance(0.5) ? Tree::cherry : Tree::birch, rng_.bits());
        }
    }

    void back_garden() {
        const int first = back_ + 1, last = d_ - 1;
        for (int v = first; v <= last; ++v) {
            k_.put(0, 1, v, look_.wood + "_fence");
            k_.put(w_ - 1, 1, v, look_.wood + "_fence");
        }
        k_.box(0, 1, last, w_ - 1, 1, last, look_.wood + "_fence");
        k_.box(6, 0, first, 10, 0, first + 1, "smooth_stone");
        k_.spot("house garden", 8, 0, first + 1);
        const int room = last - first;
        if (room < 6) {
            k_.furnish(2, 1, last - 1, "flowering_azalea_leaves[persistent=true]");
            k_.furnish(3, 1, last - 1, "azalea_leaves[persistent=true]");
            k_.furnish(w_ - 3, 1, last - 1, "flowering_azalea_leaves[persistent=true]");
            return;
        }
        switch (rng_.pick(0, 3)) {
            case 0:  // a pool
                for (int v = first + 3; v <= last - 2; ++v) {
                    for (int u = 3; u <= w_ - 4; ++u) {
                        const bool edge = v == first + 3 || v == last - 2 || u == 3 || u == w_ - 4;
                        k_.put(u, 0, v, edge ? "smooth_quartz" : "water[level=0]");
                        k_.put(u, -1, v, "light_blue_concrete");
                    }
                }
                break;
            case 1:  // a lawn with a tree and a swing
                k_.tree(4, first + 4, Tree::oak, rng_.bits());
                k_.box(w_ - 5, 1, last - 2, w_ - 5, 3, last - 2, "oak_fence");
                k_.box(w_ - 2, 1, last - 2, w_ - 2, 3, last - 2, "oak_fence");
                k_.box(w_ - 5, 4, last - 2, w_ - 2, 4, last - 2, "oak_slab[type=bottom]");
                for (const int u : {w_ - 4, w_ - 3}) {
                    k_.put(u, 3, last - 2, "iron_chain[axis=y]");
                    k_.put(u, 2, last - 2, "iron_chain[axis=y]");
                    k_.put(u, 1, last - 2, "spruce_slab[type=top]");
                }
                break;
            case 2:  // flower beds and a shed
                k_.box(1, 1, last - 3, 4, 3, last - 1, look_.wood + "_planks");
                k_.clear(2, 1, last - 2, 3, 2, last - 2);
                k_.door(3, 1, last - 3, Side::back, look_.wood);
                k_.box(0, 4, last - 4, 5, 4, last, look_.trim + "_slab[type=bottom]");
                for (int v = first + 3; v < last - 1; v += 2) {
                    for (int u = 7; u < w_ - 2; ++u) {
                        static constexpr std::array kRow{"red_tulip", "allium", "azure_bluet", "orange_tulip"};
                        k_.put(u, 1, v, kRow[static_cast<std::size_t>(v) % kRow.size()]);
                    }
                }
                break;
            default:  // a paved corner to eat in, under a pergola
                k_.box(w_ - 7, 0, last - 5, w_ - 2, 0, last - 1, "birch_planks");
                for (const int u : {w_ - 7, w_ - 2}) {
                    for (const int v : {last - 5, last - 1}) {
                        k_.box(u, 1, v, u, 3, v, look_.wood + "_fence");
                    }
                }
                for (int u = w_ - 7; u <= w_ - 2; ++u) {
                    for (int v = last - 5; v <= last - 1; ++v) {
                        k_.put(u, 4, v, (u + v) % 3 == 0 ? "flowering_azalea_leaves[persistent=true]" : look_.wood + "_slab[type=bottom]");
                    }
                }
                k_.furnish(w_ - 5, 1, last - 3, "oak_slab[type=top]");
                k_.furnish(w_ - 4, 1, last - 3, "oak_slab[type=top]");
                k_.furnish(w_ - 6, 1, last - 3, k_.stairs("oak", Side::left));
                k_.furnish(w_ - 3, 1, last - 3, k_.stairs("oak", Side::right));
                k_.tree(3, first + 4, Tree::birch, rng_.bits());
        }
    }

    Kit k_;
    const HouseLook& look_;
    Rng rng_;
    std::uint64_t seed_;
    int w_, d_, back_, right_, rooms_wall_;
};

}  // namespace

void build_villa(const Kit& kit, const HouseLook& look, std::uint64_t seed) { Villa(kit, look, seed).build(); }

}  // namespace metro
