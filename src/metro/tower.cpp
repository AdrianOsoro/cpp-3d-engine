#include "metro/tower.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>

#include "interior/plan.hpp"
#include "metro/rooms.hpp"

namespace metro {

namespace {

constexpr int kPodiumFloors = 3;
constexpr int kPodiumInset = 5;
constexpr int kCornerCut = 4;
constexpr int kHutTop = 4;  // height of the stair hut on the roof

class Builder {
public:
    Builder(const Kit& kit, const TowerPlan& plan, const TowerLook& look, Rng rng)
        : k_(kit), p_(plan), look_(look), rng_(rng), seed_(rng_.bits()), w_(kit.width()), d_(kit.depth()), cu_((w_ - 1) / 2), cv_((d_ - 1) / 2),
          planner_(kit.world(), manner(), wealth(), seed_) {
        for (int floor = 0; floor < p_.floors; ++floor) {
            levels_.push_back(top_);
            rises_.push_back(floor == 0 ? kLobby : kStorey);
            top_ += rises_.back();
        }
        stair_long_ = Kit::stairwell_length(rises_);
        stair_u_ = cu_ - stair_long_ / 2;
        stair_v_ = cv_ - 2;
        balcony_phase_ = rng_.pick(0, 1);
    }

    void build() {
        for (int floor = 0; floor < p_.floors; ++floor) {
            slab(floor);
        }
        for (int floor = 0; floor < p_.floors; ++floor) {
            walls(floor);
        }
        roof();
        terraces();
        k_.stairwell(stair_u_, 0, stair_v_, rises_, k_.id("light_gray_concrete"), "polished_andesite", true);
        for (int floor = 0; floor < p_.floors; ++floor) {
            inside(floor);
        }
        entrance();
        crown();
    }

private:
    int level(int floor) const { return levels_[static_cast<std::size_t>(floor)]; }
    int rise(int floor) const { return rises_[static_cast<std::size_t>(floor)]; }

    // How far this floor's walls stand in from the plot's edge.
    int inset(int floor) const {
        const int most = std::max(0, std::min((w_ - stair_long_) / 2 - 3, (d_ - 5) / 2 - 3));
        if (p_.outline == Outline::stepped) {
            return std::min(most, floor * 3 / std::max(1, p_.floors) * 3);
        }
        if (p_.outline == Outline::podium) {
            return floor < kPodiumFloors ? 0 : std::min(most, kPodiumInset);
        }
        return 0;
    }

    bool within(int u, int v, int floor) const {
        const int s = inset(floor);
        const int a = std::min(u, w_ - 1 - u) - s, b = std::min(v, d_ - 1 - v) - s;
        if (a < 0 || b < 0) {
            return false;
        }
        const double half_u = (w_ - 1) / 2.0, half_v = (d_ - 1) / 2.0;
        switch (p_.outline) {
            case Outline::chamfered: return a + b >= kCornerCut;
            case Outline::round: return std::hypot((u - half_u) / (half_u + 0.4), (v - half_v) / (half_v + 0.4)) <= 1;
            case Outline::ell: return !(u > cu_ + stair_long_ / 2 + 3 && v > cv_ + 5);
            case Outline::notched: return !(a < 3 && b < 3);
            default: return true;
        }
    }
    std::optional<Side> outside_of(int u, int v, int floor) const {
        for (const Side s : {Side::front, Side::back, Side::left, Side::right}) {
            if (!within(u + du(s), v + dv(s), floor)) {
                return s;
            }
        }
        return std::nullopt;
    }
    bool rim(int u, int v, int floor) const { return outside_of(u, v, floor).has_value(); }
    bool in_stairs(int u, int v) const { return u >= stair_u_ && u < stair_u_ + stair_long_ && v >= stair_v_ && v <= stair_v_ + 4; }

    std::string floor_block(int floor) const { return floor == 0 ? "polished_andesite" : p_.inside == Inside::flats ? look_.planks : "light_gray_concrete"; }

    void slab(int floor) {
        const BlockId band = k_.id(look_.band), light = k_.id("sea_lantern"), boards = k_.id(floor_block(floor));
        for (int v = 0; v < d_; ++v) {
            for (int u = 0; u < w_; ++u) {
                if (!within(u, v, floor)) {
                    continue;
                }
                const bool lit = floor > 0 && (floor == 1 || p_.inside == Inside::offices) && (u - cu_) % 5 == 0 && (v - cv_) % 5 == 0;
                k_.put(u, level(floor), v, rim(u, v, floor) ? band : lit ? light : boards);
                if (!rim(u, v, floor)) {
                    k_.clear(u, level(floor) + 1, v, u, level(floor) + rise(floor) - 1, v);
                }
            }
        }
    }

    struct Bay {
        int at;     // cells from the last pier; 0 is a pier
        int width;  // from pier to pier
        int number;
    };
    Bay bay_of(int along, int length) const {
        const int bays = std::max(1, static_cast<int>(std::lround(static_cast<double>(length - 1) / look_.bay)));
        for (int n = bays; n >= 0; --n) {
            const int start = n * (length - 1) / bays;
            if (along >= start) {
                return {along - start, n < bays ? (n + 1) * (length - 1) / bays - start : 1, n};
            }
        }
        return {0, 1, 0};
    }

    void walls(int floor) {
        for (int v = 0; v < d_; ++v) {
            for (int u = 0; u < w_; ++u) {
                if (!within(u, v, floor)) {
                    continue;
                }
                const auto out = outside_of(u, v, floor);
                if (!out) {
                    continue;
                }
                const int s = inset(floor);
                const bool along_u = dv(*out) != 0;
                const Bay bay = bay_of((along_u ? u : v) - s, (along_u ? w_ : d_) - 2 * s);
                const auto outsides = std::ranges::count_if(all_sides, [&](Side d) { return !within(u + du(d), v + dv(d), floor); });
                if (floor == 0) {
                    ground_wall(u, v, *out, bay, outsides > 1);
                } else {
                    upper_wall(u, v, floor, *out, bay, outsides > 1);
                }
            }
        }
    }

    void outer(int u, int h, int v, Side out, std::string_view state) const {
        if (k_.empty(u + du(out), h, v + dv(out))) {
            k_.put(u + du(out), h, v + dv(out), state);
        }
    }
    void outer_all(int u, int h, int v, int floor, std::string_view state) const {
        for (const Side s : all_sides) {
            if (!within(u + du(s), v + dv(s), floor)) {
                outer(u, h, v, s, state);
            }
        }
    }
    void ledge(int u, int h, int v, int floor) const {
        for (const Side s : all_sides) {
            if (!within(u + du(s), v + dv(s), floor)) {
                outer(u, h, v, s, k_.stairs(look_.trim, across(s), true));
            }
        }
    }

    void ground_wall(int u, int v, Side out, const Bay& bay, bool corner) {
        const int height = rise(0);
        const bool pier = bay.at == 0 || corner;
        for (int h = 1; h < height; ++h) {
            if (pier || h == height - 1) {
                k_.put(u, h, v, look_.wall);
            } else {
                k_.put(u, h, v, h == height - 2 && p_.shops_below ? look_.panel : "glass");
            }
        }
        if (pier && p_.outline != Outline::round) {
            for (int h = 1; h < height; ++h) {
                outer_all(u, h, v, 0, look_.frame);
            }
        }
        if (p_.shops_below && !pier) {
            const std::string colour(colour_of(shop_at(u, v)));
            outer(u, height - 2, v, out, colour + "_concrete");
            outer(u, height - 3, v, out, k_.stairs((u + v) % 2 == 0 ? colour + "_wool" : "white_wool", across(out), true));
        }
    }

    void upper_wall(int u, int v, int floor, Side out, const Bay& bay, bool corner) {
        const int y = level(floor), height = rise(floor);
        const bool pier = bay.at == 0 || corner;
        const bool round = p_.outline == Outline::round;
        const bool odd_shape = round || (p_.outline == Outline::chamfered && corner);
        const int iu = u - du(out), iv = v - dv(out);
        const bool deep = within(iu, iv, floor) && !rim(iu, iv, floor);
        if (p_.balconies && !pier && !odd_shape && deep && bay.width >= 4 && (bay.number + balcony_phase_) % 2 == 0) {
            balcony(u, v, floor, out, bay);
            return;
        }
        const Mix window(k_.id(look_.window)), panel(k_.id(look_.panel));
        switch (look_.facade) {
            case Facade::ribbon:
                for (int h = 1; h < height; ++h) {
                    k_.put(u, y + h, v, h == 1 || (pier && bay.number % 2 == 0) ? look_.wall : window);
                }
                ledge(u, y, v, floor);
                break;
            case Facade::curtain: {
                // Every so often a floor of machinery interrupts the glass.
                const bool plant_room = p_.floors > 16 && floor % 12 == 0;
                for (int h = 1; h < height; ++h) {
                    k_.put(u, y + h, v, plant_room ? panel : window);
                }
                if (floor % 2 == 1 || p_.floors < 10) {
                    k_.put(u, y, v, panel);
                }
                if (pier && !round) {
                    for (int h = 0; h < height; ++h) {
                        outer_all(u, y + h, v, floor, look_.frame);
                    }
                } else if (plant_room || round) {
                    ledge(u, y, v, floor);
                }
                break;
            }
            case Facade::frame:
                for (int h = 1; h < height; ++h) {
                    k_.put(u, y + h, v, pier && !odd_shape ? look_.wall : h == 1 && floor % 2 == 0 ? panel : window);
                }
                if (pier || floor % 2 == 1) {
                    outer_all(u, y, v, floor, look_.frame);
                }
                if (pier && !odd_shape) {
                    for (int h = 1; h < height; ++h) {
                        outer_all(u, y + h, v, floor, look_.frame);
                    }
                }
                break;
            case Facade::deco: {
                const bool mullion = bay.width >= 6 && bay.at == bay.width / 2;
                for (int h = 1; h < height; ++h) {
                    k_.put(u, y + h, v, pier || mullion ? look_.wall : h == 1 ? panel : window);
                }
                if (!pier && !mullion) {
                    k_.put(u, y, v, panel);
                }
                if (pier && !round) {
                    for (int h = 0; h < height; ++h) {
                        outer_all(u, y + h, v, floor, look_.frame);
                    }
                } else if (round) {
                    ledge(u, y, v, floor);
                }
                break;
            }
            case Facade::punched:
            case Facade::arches: set_back_window(u, v, floor, out, bay, pier, odd_shape, deep); break;
        }
    }

    void set_back_window(int u, int v, int floor, Side out, const Bay& bay, bool pier, bool odd_shape, bool deep) {
        const int y = level(floor), height = rise(floor);
        const int iu = u - du(out), iv = v - dv(out);
        const bool arches = look_.facade == Facade::arches, round = p_.outline == Outline::round;
        const int margin = !arches && bay.width >= 5 ? 2 : 1;
        const bool hole = !pier && deep && !round && bay.at >= margin && bay.at <= bay.width - margin;
        const int sill = arches ? 0 : 1;
        for (int h = 1; h < height; ++h) {
            k_.put(u, y + h, v, round && !pier && h > 1 ? Mix(k_.id(look_.window)) : look_.wall);
        }
        if (hole) {
            const bool lattice = arches && (bay.number + floor) % 3 == 0;
            for (int h = 1 + sill; h < height; ++h) {
                k_.put(iu, y + h, iv, look_.window);
                if (lattice && h < height - 1) {
                    k_.put(u, y + h, v, k_.facing("birch_trapdoor", across(out), "half=bottom,open=true"));
                } else {
                    k_.put(u, y + h, v, air);
                }
            }
            if (!arches) {
                k_.put(iu, y + 1, iv, look_.wall);
                outer(u, y + 1, v, out, k_.stairs(look_.trim, across(out), true));
            } else if (bay.at == margin || bay.at == bay.width - margin) {
                // The arch springs from the wall on either side.
                const bool first = bay.at == margin, both = 2 * margin == bay.width, along_u = dv(out) != 0;
                const Side to_wall = along_u ? (first ? Side::left : Side::right) : (first ? Side::front : Side::back);
                k_.put(u, y + height - 1, v, both ? look_.wall : Mix(k_.id(k_.stairs(look_.trim, to_wall, true))));
            }
        }
        if (pier && !odd_shape && !arches && bay.number % 2 == 0) {
            for (int h = 0; h < height; ++h) {
                outer_all(u, y + h, v, floor, look_.frame);
            }
        }
        if (floor == 1 || floor == p_.floors - 1 || floor % 5 == 0) {
            ledge(u, y, v, floor);
        }
    }

    // One block set back into the building and one standing out from it, with a door in the middle.
    void balcony(int u, int v, int floor, Side out, const Bay& bay) {
        const int y = level(floor), height = rise(floor);
        const int iu = u - du(out), iv = v - dv(out), ou = u + du(out), ov = v + dv(out);
        const bool along_u = dv(out) != 0;
        k_.clear(u, y + 1, v, u, y + height - 1, v);
        for (int h = 1; h < height; ++h) {
            k_.put(iu, y + h, iv, look_.window);
        }
        if (bay.at == bay.width / 2) {
            k_.door(iu, y + 1, iv, across(out), "birch");
        }
        k_.put(ou, y, ov, look_.band);
        k_.put(ou, y + 1, ov, look_.planted && (bay.at + floor) % 2 == 0 ? "flowering_azalea_leaves[persistent=true]" : look_.rail);
        if (bay.at == bay.width - 1 && hash_at(seed_, u, floor, v) % 2 == 0) {
            k_.put(u, y + 1, v, look_.planted ? "potted_fern" : k_.stairs("birch", along_u ? Side::right : Side::back));
        }
    }

    void roof() {
        const int floor = p_.floors - 1;
        const BlockId band = k_.id(look_.band), surface = k_.id("smooth_stone"), light = k_.id("sea_lantern");
        for (int v = 0; v < d_; ++v) {
            for (int u = 0; u < w_; ++u) {
                if (!within(u, v, floor)) {
                    continue;
                }
                const bool edge = rim(u, v, floor);
                k_.put(u, top_, v, edge ? band : (u - cu_) % 5 == 0 && (v - cv_) % 5 == 0 ? light : surface);
                if (edge) {
                    k_.put(u, top_ + 1, v, look_.wall);
                    ledge(u, top_, v, floor);
                }
            }
        }
    }

    // Where the building steps back there is a roof terrace.
    void terraces() {
        for (int floor = 1; floor < p_.floors; ++floor) {
            if (inset(floor) == inset(floor - 1)) {
                continue;
            }
            terrace_floors_.push_back(floor);
            const int y = level(floor);
            for (int v = 0; v < d_; ++v) {
                for (int u = 0; u < w_; ++u) {
                    if (!within(u, v, floor - 1) || within(u, v, floor)) {
                        continue;
                    }
                    if (rim(u, v, floor - 1)) {
                        k_.put(u, y, v, look_.band);
                        k_.put(u, y + 1, v, look_.rail);
                        ledge(u, y, v, floor - 1);
                        continue;
                    }
                    // Beds along the outer edge; the way past them stays paved.
                    const bool by_rail = outside_of(u - 1, v, floor - 1) || outside_of(u + 1, v, floor - 1) || outside_of(u, v - 1, floor - 1) || outside_of(u, v + 1, floor - 1);
                    const bool bed = by_rail && (u + v) % 7 < 4;
                    k_.put(u, y, v, bed ? "grass_block[snowy=false]" : "smooth_stone");
                    if (bed && k_.empty(u, y + 1, v)) {
                        static constexpr std::array kPlants{"flowering_azalea", "azalea_leaves[persistent=true]", "fern"};
                        k_.put(u, y + 1, v, kPlants[hash_at(seed_, u, 3, v) % kPlants.size()]);
                    }
                }
            }
        }
    }

    // Goes in from the plot's edge along one line until it meets the inner skin, and puts a door there.
    bool cut_door(int floor, Side out, int along, std::string_view wood) {
        const int y = level(floor);
        int u = dv(out) != 0 ? along : out == Side::left ? 0 : w_ - 1, v = du(out) != 0 ? along : out == Side::front ? 0 : d_ - 1;
        while (!within(u, v, floor)) {
            u -= du(out), v -= dv(out);
            if (u < 0 || v < 0 || u >= w_ || v >= d_) {
                return false;
            }
        }
        k_.clear(u + du(out), y + 1, v + dv(out), u + du(out), y + 2, v + dv(out));
        const int iu = u - du(out), iv = v - dv(out);
        if (!k_.empty(iu, y + 2, iv)) {
            k_.clear(u, y + 1, v, u, y + 2, v);  // the window is set back, so the door is too
            u = iu, v = iv;
        }
        k_.door(u, y + 1, v, across(out), wood);
        k_.clear(u - du(out), y + 1, v - dv(out), u - du(out), y + 2, v - dv(out));
        return true;
    }

    // The nearest place to `wish` along the front that is not behind a pier.
    int clear_of_piers(int wish, int floor) const {
        const int s = inset(floor), length = w_ - 2 * s;
        for (const int step : {0, 1, -1, 2, -2}) {
            const Bay bay = bay_of(wish + step - s, length);
            if (bay.at > 1 && bay.at < bay.width - 1) {
                return wish + step;
            }
        }
        for (const int step : {0, 1, -1}) {
            if (bay_of(wish + step - s, length).at != 0) {
                return wish + step;
            }
        }
        return wish;
    }

    RoomKind shop_at(int u, int v) const {
        const int quarter = (u > cu_ ? 1 : 0) + (v > cv_ ? 2 : 0);
        return kShops[(seed_ % 97 + static_cast<std::uint64_t>(quarter) * 3) % std::size(kShops)];
    }

    void partition(int u0, int v0, int u1, int v1, int floor, std::string_view block) const {
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                if (within(u, v, floor) && !rim(u, v, floor)) {
                    for (int h = 1; h < rise(floor); ++h) {
                        if (k_.empty(u, level(floor) + h, v)) {
                            k_.put(u, level(floor) + h, v, block);
                        }
                    }
                }
            }
        }
    }

    struct Space {
        int u0, v0, u1, v1;
        int turned;  // quarter turns until its front is the wall with the door
        int door;    // position of the door along that wall, in the building's coordinates
    };
    // The corridor's walls: two blocks of floor all round the stairs.
    struct Corridor {
        int u0, v0, u1, v1;
    };
    Corridor corridor() const { return {stair_u_ - 3, stair_v_ - 3, stair_u_ + stair_long_ + 2, stair_v_ + 7}; }
    int rooms_across(int floor) const { return w_ - 2 * inset(floor) > 33 ? 3 : 2; }
    int party_wall(int n, int count) const {
        const Corridor c = corridor();
        return c.u0 + (c.u1 - c.u0) * n / count;
    }

    // The rooms lie in a ring round the corridor.
    std::vector<Space> spaces(int floor) const {
        const Corridor c = corridor();
        const int s = inset(floor);
        const int u0 = s + 1, u1 = w_ - 2 - s, v0 = s + 1, v1 = d_ - 2 - s;
        const int count = rooms_across(floor);
        std::vector<Space> found;
        const auto row = [&](int a, int b, int turned) {
            if (b - a < 1) {
                return;
            }
            for (int n = 0; n < count; ++n) {
                const int from = n == 0 ? u0 : party_wall(n, count) + 1, to = n + 1 == count ? u1 : party_wall(n + 1, count) - 1;
                found.push_back({from, a, to, b, turned, (std::max(from, c.u0 + 1) + std::min(to, c.u1 - 1)) / 2});
            }
        };
        row(v0, c.v0 - 1, 2);
        row(c.v1 + 1, v1, 0);
        if (c.u0 - 1 - u0 >= 2) {
            found.push_back({u0, c.v0 + 1, c.u0 - 1, c.v1 - 1, 3, (c.v0 + c.v1) / 2});
        }
        if (u1 - c.u1 - 1 >= 2) {
            found.push_back({c.u1 + 1, c.v0 + 1, u1, c.v1 - 1, 1, (c.v0 + c.v1) / 2});
        }
        return found;
    }

    void furnish(const Space& space, int floor, RoomKind kind) const {
        const Kit room = k_.raised(level(floor)).only_on(k_.id(floor_block(floor))).part(space.u0, space.v0, space.u1, space.v1, space.turned);
        // Side rooms have their door in the middle; the others are turned by half or not at all.
        const int door = space.turned % 2 == 1 ? (space.v1 - space.v0) / 2 : space.turned == 0 ? space.door - space.u0 : space.u1 - space.door;
        fit_room(room, kind, door, hash_at(seed_, space.u0, floor, space.v0));
    }

    void corridor_door(const Space& space, int h, std::string_view wood) const {
        switch (space.turned) {
            case 0: k_.door(space.door, h, space.v0 - 1, Side::back, wood); break;
            case 2: k_.door(space.door, h, space.v1 + 1, Side::front, wood); break;
            case 3: k_.door(space.u1 + 1, h, space.door, Side::left, wood); break;
            default: k_.door(space.u0 - 1, h, space.door, Side::right, wood); break;
        }
    }

    void inside(int floor) {
        k_.spot(std::format("tower floor {}", floor), stair_u_ + 1, level(floor), stair_v_ - 1);
        if (floor > 0) {
            terrace_door(floor);
            storey_plan(floor);
        } else if (p_.shops_below) {
            shops();
        } else {
            hall();
        }
    }

    // Shops round the ground floor, with a corridor round the stairs behind them.
    void shops() {
        const Corridor c = corridor();
        constexpr std::string_view kWall = "white_concrete";
        partition(c.u0, c.v0, c.u1, c.v0, 0, kWall);
        partition(c.u0, c.v1, c.u1, c.v1, 0, kWall);
        partition(c.u0, c.v0, c.u0, c.v1, 0, kWall);
        partition(c.u1, c.v0, c.u1, c.v1, 0, kWall);
        // Party walls from the corridor out to the facade.
        const int count = rooms_across(0), s = inset(0);
        for (int n = 1; n < count; ++n) {
            partition(party_wall(n, count), s, party_wall(n, count), c.v0, 0, kWall);
            partition(party_wall(n, count), c.v1, party_wall(n, count), d_ - 1 - s, 0, kWall);
        }
        for (const int v : {c.v0, c.v1}) {
            partition(s, v, c.u0, v, 0, kWall);
            partition(c.u1, v, w_ - 1 - s, v, 0, kWall);
        }
        for (const Space& space : spaces(0)) {
            shop(space);
        }
        // A passage from the front door to the stairs, between the front shops.
        for (int v = 1; v <= c.v0; ++v) {
            for (int u = cu_ - 2; u <= cu_ + 2; ++u) {
                if (within(u, v, 0) && !rim(u, v, 0)) {
                    k_.clear(u, 1, v, u, kLobby - 1, v);
                }
            }
            partition(cu_ - 2, v, cu_ - 2, v, 0, kWall);
            partition(cu_ + 2, v, cu_ + 2, v, 0, kWall);
        }
    }

    void terrace_door(int floor) {
        if (std::ranges::contains(terrace_floors_, floor)) {
            const int along = clear_of_piers(cu_ + 4, floor);
            if (cut_door(floor, Side::front, along, "birch")) {
                k_.spot(std::format("tower terrace {}", floor), along, level(floor), inset(floor) - 1);
            }
        }
    }

    // What the people inside like, and can pay for.
    interior::Manner manner() const {
        static constexpr std::array kWork{interior::Manner::modern, interior::Manner::loft, interior::Manner::nordic, interior::Manner::modern};
        return p_.inside == Inside::offices ? kWork[seed_ / 7 % kWork.size()] : static_cast<interior::Manner>(seed_ / 7 % 6);
    }
    interior::Wealth wealth() const {
        const std::uint64_t dice = seed_ / 97 % 4;
        return dice == 0 ? interior::Wealth::poor : dice == 3 || p_.floors > 14 ? interior::Wealth::rich : interior::Wealth::plain;
    }

    // Flats or offices round the stairs, down to the last cup.
    void storey_plan(int floor) {
        const int xs[]{k_.x(stair_u_, stair_v_), k_.x(stair_u_ + stair_long_ - 1, stair_v_ + 4)}, zs[]{k_.z(stair_u_, stair_v_), k_.z(stair_u_ + stair_long_ - 1, stair_v_ + 4)};
        const interior::Storey storey{.floor = k_.ground() + level(floor), .height = rise(floor), .start_x = k_.x(stair_u_ + 1, stair_v_ - 1), .start_z = k_.z(stair_u_ + 1, stair_v_ - 1),
                                      .core_x0 = std::min(xs[0], xs[1]), .core_z0 = std::min(zs[0], zs[1]), .core_x1 = std::max(xs[0], xs[1]), .core_z1 = std::max(zs[0], zs[1]), .number = floor, .first = floor == 1};
        const bool top = floor + 1 == p_.floors && p_.floors > 5;
        const interior::StoreyPlan plan = planner_.plan_storey(storey, p_.inside == Inside::offices ? interior::Use::offices : top ? interior::Use::penthouse : interior::Use::flats);
        for (const interior::PlannedRoom& room : plan.rooms) {
            k_.spot(room.unit < 0 ? "tower room" : "flat room", room.stand);
        }
    }

    // A shop has its door on the street, not on the corridor.
    void shop(const Space& space) {
        const bool front = space.turned == 2;
        if (space.turned % 2 == 1 || (!front && !p_.open_behind)) {
            corridor_door(space, 1, "spruce");  // stores, beside the corridor
            furnish(space, 0, RoomKind::store);
            return;
        }
        int from = space.u0, to = space.u1;
        if (front) {
            // Keep clear of the passage from the front door.
            (space.u0 + space.u1) / 2 < cu_ ? to = std::min(to, cu_ - 3) : from = std::max(from, cu_ + 3);
        }
        if (to - from < 3) {
            return;
        }
        const int along = clear_of_piers((from + to) / 2, 0);
        const RoomKind kind = shop_at(along, space.v0);
        if (cut_door(0, front ? Side::front : Side::back, along, "oak")) {
            const Kit room = k_.only_on(k_.id("polished_andesite")).part(from, space.v0, to, space.v1, front ? 0 : 2);
            fit_room(room, kind, front ? along - from : to - along, hash_at(seed_, along, 0, space.v0));
            k_.spot("shop below flats", along, 0, front ? space.v0 + 1 : space.v1 - 1);
        }
    }

    void hall() {
        // A desk before the stairs, seats along the windows, and plants.
        const Kit careful = k_.only_on(k_.id("polished_andesite"));
        const int v = std::max(4, stair_v_ - 4);
        for (int i = 2; i <= 6; ++i) {
            careful.furnish(cu_ + i, 1, v, i == 4 ? "dark_oak_planks" : "smooth_quartz_slab[type=top]");
        }
        // Everything between the facade and the stairs is one lounge, but for the way in and the desk.
        const int s = inset(0), xs[]{k_.x(s, s), k_.x(w_ - 1 - s, d_ - 1 - s)}, zs[]{k_.z(s, s), k_.z(w_ - 1 - s, d_ - 1 - s)};
        interior::Room room{std::min(xs[0], xs[1]), std::min(zs[0], zs[1]), std::max(xs[0], xs[1]), std::max(zs[0], zs[1]), k_.ground(), kLobby, interior::Purpose::lounge};
        interior::Cells shape;
        for (int j = s; j < d_ - s; ++j) {
            for (int u = s; u < w_ - s; ++u) {
                if (!within(u, j, 0) || rim(u, j, 0) || in_stairs(u, j) || !k_.empty(u, 1, j)) {
                    continue;
                }
                shape.add(k_.x(u, j) - room.x0, k_.z(u, j) - room.z0);
                const bool way_in = std::abs(u - cu_) <= 2 && j < stair_v_, by_stairs = j == stair_v_ - 1 && u <= cu_ + 2 && u >= stair_u_, by_desk = std::abs(j - v) <= 1 && u >= cu_ && u <= cu_ + 7;
                if (way_in || by_stairs || by_desk) {
                    room.keep_clear.push_back({k_.x(u, j), k_.ground() + 1, k_.z(u, j)});
                }
            }
        }
        room.shape = &shape;
        interior::Wording wording(k_.world());
        interior::furnish_room(planner_.blocks(), wording, room, interior::taste_for(manner(), wealth(), seed_), seed_);
    }

    void entrance() {
        int v = 0;
        while (!within(cu_, v, 0)) {
            ++v;
        }
        const BlockId frame = k_.id(look_.frame), glass = k_.id("glass"), light = k_.id("sea_lantern"), cover = k_.id("smooth_quartz_slab[type=top]");
        for (int i = -2; i <= 2; ++i) {
            for (int out = 1; out <= 3; ++out) {
                k_.clear(cu_ + i, 1, v - out, cu_ + i, 4, v - out);
                k_.put(cu_ + i, 5, v - out, out == 3 || std::abs(i) == 2 ? frame : i == 0 && out == 2 ? light : cover);
            }
            for (int in = 0; in <= 3; ++in) {
                if (rim(cu_ + i, v + in, 0)) {
                    // Curved fronts fall back beside the door, so follow them.
                    for (int h = 1; h <= 4; ++h) {
                        k_.put(cu_ + i, h, v + in, std::abs(i) == 2 ? frame : glass);
                    }
                } else if (std::abs(i) < 2) {
                    k_.clear(cu_ + i, 1, v + in, cu_ + i, 3, v + in);
                }
            }
        }
        k_.door(cu_, 1, v, Side::back, "birch");
        k_.spot("tower hall", cu_, 0, v + 2);
    }

    // The highest storey's rectangle moved in by a few blocks; nothing if the stair hut would not fit inside it.
    std::optional<Corridor> top_box(int in) const {
        const int s = inset(p_.floors - 1) + in;
        const Corridor b{s, s, w_ - 1 - s, d_ - 1 - s};
        const bool fits = b.u0 + 1 < stair_u_ && b.u1 > stair_u_ + stair_long_ && b.v0 + 2 < stair_v_ && b.v1 > stair_v_ + 5;
        return fits && p_.outline != Outline::ell && p_.outline != Outline::round ? std::optional(b) : std::nullopt;
    }

    // Walls round the stair hut, with a way in at the front.
    void drum(const Corridor& b, int height) const {
        const Mix window(k_.id(look_.window));
        k_.box(b.u0, top_ + height, b.v0, b.u1, top_ + height, b.v1, look_.band);
        for (int v = b.v0; v <= b.v1; ++v) {
            for (int u = b.u0; u <= b.u1; ++u) {
                const bool side_u = u == b.u0 || u == b.u1, side_v = v == b.v0 || v == b.v1;
                if (!side_u && !side_v) {
                    continue;
                }
                const bool pier = (side_u && side_v) || (side_v ? u - b.u0 : v - b.v0) % 3 == 0;
                for (int h = 1; h < height; ++h) {
                    k_.put(u, top_ + h, v, pier || h == 1 ? look_.wall : window);
                }
                for (const Side s : all_sides) {
                    const int ou = u + du(s), ov = v + dv(s);
                    if (ou < b.u0 || ou > b.u1 || ov < b.v0 || ov > b.v1) {
                        k_.put(ou, top_ + height, ov, k_.stairs(look_.trim, across(s), true));
                    }
                }
            }
        }
        k_.clear(cu_, top_ + 1, b.v0, cu_ + 1, top_ + 3, b.v0);
        for (int u = b.u0 + 3; u < b.u1 - 1; u += 5) {
            k_.put(u, top_ + height, b.v0 + 1, "sea_lantern");
        }
        k_.spot("tower roof", cu_, top_, b.v0 - 1);
    }

    void mast(int u, int h, int v, int tall) const {
        const int most = top_y - 3 - k_.ground();
        for (int i = 0; i < tall && h + i < most; ++i) {
            const bool last = i + 1 == tall || h + i + 1 == most;
            k_.put(u, h + i, v, last ? "redstone_block" : i < tall / 3 ? look_.frame : "iron_bars");
        }
    }

    void crown() {
        const auto box = top_box(2);
        const Crown kind = !box && (p_.crown == Crown::pyramid || p_.crown == Crown::dome || p_.crown == Crown::tiers) ? Crown::parapet : p_.crown;
        switch (kind) {
            case Crown::screen: screen(); break;
            case Crown::spire: spire(); break;
            case Crown::tiers:
            case Crown::pyramid: pyramid(*box, kind == Crown::tiers); break;
            case Crown::dome: dome(*box); break;
            case Crown::tank: {
                const int floor = p_.floors - 1;
                const int u = stair_u_ - 4 > inset(floor) + 2 ? stair_u_ - 4 : cu_, v = d_ - 5 - inset(floor);
                if (within(u - 2, v + 2, floor) && v - 2 > stair_v_ + 4) {
                    water_tank(u, top_, v);
                }
                machines();
                break;
            }
            case Crown::helipad: helipad(); break;
            case Crown::garden: roof_garden(); break;
            case Crown::parapet: machines(); break;
        }
    }

    // The facade carries on past the roof and hides what stands on it.
    void screen() {
        const int floor = p_.floors - 1, tall = 3 + p_.floors / 8, s = inset(floor);
        for (int v = 0; v < d_; ++v) {
            for (int u = 0; u < w_; ++u) {
                const auto out = within(u, v, floor) ? outside_of(u, v, floor) : std::nullopt;
                if (!out) {
                    continue;
                }
                const Bay bay = dv(*out) != 0 ? bay_of(u - s, w_ - 2 * s) : bay_of(v - s, d_ - 2 * s);
                for (int h = 1; h <= tall; ++h) {
                    k_.put(u, top_ + h, v, h == tall ? look_.band : bay.at == 0 ? look_.frame : look_.window);
                }
            }
        }
        machines();
    }

    void spire() {
        int h = top_ + kHutTop;
        for (const int r : {2, 1}) {
            const int tall = r == 2 ? 6 : 5;
            for (int v = -r; v <= r; ++v) {
                for (int u = -r; u <= r; ++u) {
                    const bool corner = std::abs(u) == r && std::abs(v) == r, core = u == 0 && v == 0;
                    for (int i = 1; i <= tall; ++i) {
                        k_.put(cu_ + u, h + i, cv_ + v, i == tall ? look_.band : corner ? look_.frame : core ? "sea_lantern" : look_.window);
                    }
                }
            }
            h += tall;
        }
        mast(cu_, h + 1, cv_, 6 + p_.floors / 3);
        machines();
    }

    void pyramid(Corridor b, bool tiers) {
        drum(b, 6);
        int h = top_ + 7;
        // A stepped crown has two more boxes, each smaller, before the point.
        for (int step = 0; tiers && step < 2 && std::min(b.u1 - b.u0, b.v1 - b.v0) > 8; ++step) {
            b = {b.u0 + 2, b.v0 + 2, b.u1 - 2, b.v1 - 2};
            for (int v = b.v0; v <= b.v1; ++v) {
                for (int u = b.u0; u <= b.u1; ++u) {
                    const bool side_u = u == b.u0 || u == b.u1, side = side_u || v == b.v0 || v == b.v1;
                    const bool pier = (side_u ? v - b.v0 : u - b.u0) % 2 == 0;
                    for (int i = 0; side && i < 3; ++i) {
                        k_.put(u, h + i, v, pier ? look_.frame : look_.panel);
                    }
                    k_.put(u, h + 3, v, look_.band);
                }
            }
            h += 4;
        }
        for (; b.u0 <= b.u1 && b.v0 <= b.v1; ++h, ++b.u0, ++b.v0, --b.u1, --b.v1) {
            for (int v = b.v0; v <= b.v1; ++v) {
                for (int u = b.u0; u <= b.u1; ++u) {
                    if (u == b.u0 || u == b.u1 || v == b.v0 || v == b.v1) {
                        const Side up = v == b.v0 ? Side::back : v == b.v1 ? Side::front : u == b.u0 ? Side::right : Side::left;
                        k_.put(u, h, v, b.u1 == b.u0 || b.v1 == b.v0 ? look_.dome : k_.stairs(look_.roof, up));
                    }
                }
            }
        }
        mast((b.u0 + b.u1) / 2, h, (b.v0 + b.v1) / 2, 4 + p_.floors / 6);
    }

    void dome(const Corridor& b) {
        drum(b, 6);
        constexpr double kTaller = 1.15, kThick = 1.3;
        const double r = std::min(b.u1 - b.u0, b.v1 - b.v0) / 2.0, mu = (b.u0 + b.u1) / 2.0, mv = (b.v0 + b.v1) / 2.0;
        const BlockId skin = k_.id(look_.dome), rib = k_.id(look_.band);
        const int high = static_cast<int>(r * kTaller);
        for (int h = 0; h <= high; ++h) {
            for (int v = b.v0; v <= b.v1; ++v) {
                for (int u = b.u0; u <= b.u1; ++u) {
                    const double ball = std::hypot(u - mu, h / kTaller, v - mv);
                    if (ball <= r + 0.2 && ball > r - kThick) {
                        const double turn = std::atan2(v - mv, u - mu) * 4 / 3.14159265;  // eight ribs
                        k_.put(u, top_ + 7 + h, v, std::abs(turn - std::round(turn)) < 0.07 ? rib : skin);
                    }
                }
            }
        }
        mast(static_cast<int>(mu), top_ + 7 + high, static_cast<int>(mv), 5);
    }

    void helipad() {
        const BlockId edge = k_.id("yellow_concrete"), mark = k_.id("white_concrete"), pad = k_.id("gray_concrete");
        for (int v = -5; v <= 5; ++v) {
            for (int u = -5; u <= 5; ++u) {
                const double far = std::hypot(u, v);
                if (far < 5.5) {
                    const bool letter = (std::abs(u) == 2 && std::abs(v) <= 2) || (v == 0 && std::abs(u) < 2);
                    k_.put(cu_ + u, top_ + kHutTop, cv_ + v, far > 4.5 ? edge : letter ? mark : pad);
                }
            }
        }
        // Up to the pad by a ladder on the back of the stair hut.
        for (int h = 1; h <= kHutTop; ++h) {
            k_.put(cu_, top_ + h, stair_v_ + 5, k_.facing("ladder", Side::back));
        }
        k_.spot("tower helipad", cu_ + 1, top_ + kHutTop, cv_);
        machines();
    }

    void water_tank(int u, int h, int v) const {
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                const double far = std::hypot(a, b);
                if (std::abs(a) == 1 && std::abs(b) == 1) {
                    k_.box(u + a, h + 1, v + b, u + a, h + 3, v + b, "spruce_fence");
                }
                if (far < 2.4) {
                    for (int i = 4; i <= 8; ++i) {
                        k_.put(u + a, h + i, v + b, i == 6 ? "stripped_spruce_wood[axis=y]" : "spruce_planks");
                    }
                    k_.put(u + a, h + 9, v + b, far < 1.5 ? "dark_oak_planks" : "dark_oak_slab[type=bottom]");
                }
            }
        }
        k_.put(u, h + 10, v, "dark_oak_slab[type=bottom]");
    }

    void machines() const {
        const int s = inset(p_.floors - 1);
        const Kit roof_kit = k_.raised(top_).only_on(k_.id("smooth_stone"));
        const auto spread = [&](int n, int salt, int length) { return s + 3 + static_cast<int>(hash_at(seed_, n, salt, 1) % static_cast<std::uint64_t>(std::max(1, length - 2 * s - 7))); };
        for (int n = 0; n < 6; ++n) {
            const int u = spread(n, 1, w_), v = spread(n, 2, d_);
            // Leave the way out of the stairs open.
            if (u < stair_u_ - 2 || u > stair_u_ + stair_long_ || v > stair_v_ + 6) {
                air_conditioning(roof_kit, u, 0, v);
            }
        }
    }

    void roof_garden() const {
        const int floor = p_.floors - 1;
        const BlockId deck = k_.id("birch_planks"), grass = k_.id("grass_block[snowy=false]");
        for (int v = 1; v < d_ - 1; ++v) {
            for (int u = 1; u < w_ - 1; ++u) {
                if (!within(u, v, floor) || rim(u, v, floor) || in_stairs(u, v)) {
                    continue;
                }
                const bool by_stairs = in_stairs(u - 1, v) || in_stairs(u + 1, v) || in_stairs(u, v - 1) || in_stairs(u, v + 1) || in_stairs(u, v + 2);
                if (by_stairs || std::abs(u - cu_) <= 1 || std::abs(v - cv_) <= 1 || u % 7 == 0) {
                    k_.put(u, top_, v, deck);
                    continue;
                }
                static constexpr std::array kPlants{"short_grass", "azalea", "flowering_azalea", "oxeye_daisy", "cornflower", "fern", "azalea_leaves[persistent=true]", "pink_tulip"};
                k_.put(u, top_, v, grass);
                k_.put(u, top_ + 1, v, kPlants[hash_at(seed_, u, 8, v) % kPlants.size()]);
            }
        }
        for (int n = 0; n < 9; ++n) {
            const auto spread = [&](int salt, int length) { return 3 + static_cast<int>(hash_at(seed_, n, salt, 1) % static_cast<std::uint64_t>(std::max(1, length - 6))); };
            const int u = spread(5, w_), v = spread(6, d_);
            if (k_.get(u, top_, v) == grass) {
                k_.put(u, top_ + 1, v, air);
                k_.tree(u, v, n % 2 == 0 ? Tree::cherry : Tree::birch, hash_at(seed_, n, 7, 1), top_);
            }
        }
    }

    Kit k_;
    TowerPlan p_;
    const TowerLook& look_;
    Rng rng_;
    std::uint64_t seed_;
    int w_, d_, cu_, cv_;
    int stair_long_ = 0, stair_u_ = 0, stair_v_ = 0;
    int balcony_phase_ = 0;
    int top_ = 0;
    std::vector<int> levels_, rises_;
    std::vector<int> terrace_floors_;
    interior::Planner planner_;
};

}  // namespace

void build_tower(const Kit& kit, const TowerPlan& plan, const TowerLook& look, Rng rng) { Builder(kit, plan, look, rng).build(); }

}  // namespace metro
