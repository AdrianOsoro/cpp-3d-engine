#include "country/roadside.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "country/bridges.hpp"
#include "country/joints.hpp"

namespace {

constexpr int kGantryEvery = 190;
constexpr int kMarkerEvery = 50;
constexpr int kPhoneEvery = 150;
constexpr double kEdgePost = 13.5;   // just outside a freeway's barrier
constexpr double kShoulder = 15;     // where signs stand
constexpr int kMastEvery = 26;       // of the railway's overhead line
constexpr int kWire = 7;             // its height above the track
constexpr int kPowerEvery = 9;       // tracks need a powered rail this often

class Roadside {
public:
    Roadside(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) : w_(world), atlas_(atlas), height_(height), layers_(layers) {
        portal_ = w_.mix({{"stone_bricks", 5}, {"polished_andesite", 2}, {"andesite", 2}});
    }

    void run() {
        for (const auto& road : layers_.roads) {
            if (road->kind == RoadKind::freeway || road->kind == RoadKind::paved || road->kind == RoadKind::rail) {
                portals(*road);
            }
            if (road->kind == RoadKind::freeway) {
                freeway(*road);
            } else if (road->kind == RoadKind::ramp) {
                ramp(*road);
            } else if (road->kind == RoadKind::rail) {
                overhead_line(*road);
                tracks(*road);
            }
        }
        const int rx = w_.x0() / region_size, rz = w_.z0() / region_size;
        if (const auto junction = atlas_.junction(rx, rz); junction && junction->has_ramps()) {
            interchange(*junction);
        }
        for (const Joint& joint : joints_in(atlas_, rx, rz)) {
            markings(joint);
        }
    }

private:
    struct Place {
        int x, y, z;
    };
    static Place place(const RoadPoint& p, double side, double up) {
        return {static_cast<int>(std::floor(p.x - p.along_z * side)), static_cast<int>(std::floor(p.height + up)), static_cast<int>(std::floor(p.z + p.along_x * side))};
    }
    static RoadPoint along(const RoadPoint& p, double by) {
        RoadPoint q = p;
        q.x += p.along_x * by;
        q.z += p.along_z * by;
        return q;
    }
    void set(const Place& at, BlockId block) { w_.set(at.x, at.y, at.z, block); }
    void set(const Place& at, std::string_view state) { set(at, w_.id(state)); }

    // The ground here, or nothing outside the region.
    int land(const Place& at) const {
        const int x = at.x - w_.x0(), z = at.z - w_.z0();
        return Map<int>::inside(x, z) ? static_cast<int>(height_(x, z)) : bottom_y;
    }
    const RoadCell* minor_at(const Place& at) const {
        const int x = at.x - w_.x0(), z = at.z - w_.z0();
        return Map<int>::inside(x, z) && layers_.minor(x, z).point != nullptr ? &layers_.minor(x, z) : nullptr;
    }
    // Is there room for a post, away from every small road?
    bool clear(const Place& at, float margin) const {
        const RoadCell* cell = minor_at(at);
        return cell == nullptr || cell->out > margin;
    }
    bool bridged_over(const RoadPoint& p) const {
        for (const double by : {-8.0, 0.0, 8.0}) {
            const RoadCell* cell = minor_at(place(along(p, by), 0, 0));
            if (cell != nullptr && cell->out < 4) {
                return true;
            }
        }
        return false;
    }

    void pole(const RoadPoint& p, double side, int top, std::string_view foot, std::string_view rest) {
        Place at = place(p, side, 0);
        const int highest = at.y + top;
        for (at.y = std::min(at.y, land(at) + 1); at.y <= highest; ++at.y) {
            set(at, at.y < highest - top + 2 ? foot : rest);
        }
    }

    // A board across the traffic. `width` blocks from `side` outwards; drivers going `travel` read it.
    void board(const RoadPoint& p, double side, double width, int low, int high, std::string_view face, int travel) {
        const RoadPoint front = along(p, -travel * 0.9);
        for (double s = 0; s <= width; s += 0.5) {
            const double at = side + std::copysign(s, side);
            for (int k = low; k <= high; ++k) {
                set(place(p, at, k), "gray_concrete");
                // One line of white writing on the colour.
                const bool text = s > 0.9 && s < width - 0.9 && k == high - 1 && static_cast<int>(s) % 3 != 0;
                set(place(front, at, k), text ? "white_concrete" : face);
            }
        }
    }

    void freeway(const Highway& road) {
        for (std::size_t i = 30; i + 30 < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            const auto n = static_cast<int>(i);
            if (p.carried == Carried::tunnel || bridged_over(p)) {
                continue;
            }
            if (n % kGantryEvery == 60) {
                gantry(p);
            }
            if (p.carried != Carried::ground) {
                continue;
            }
            for (const double side : {-kShoulder, kShoulder}) {
                Place at = place(p, side, 0);
                if (!clear(at, 2)) {
                    continue;
                }
                at.y = land(at) + 1;
                if (n % kMarkerEvery == 0) {
                    set(at, "polished_deepslate_wall");
                    ++at.y;
                    set(at, "blue_concrete");
                    ++at.y;
                    set(at, "white_concrete_slab[type=bottom]");
                } else if (n % kPhoneEvery == 70) {
                    phone(p, side, at);
                }
            }
        }
        const int rx = w_.x0() / region_size, rz = w_.z0() / region_size;
        if (const auto area = atlas_.service_area(rx, rz); area && area->freeway.road.get() == &road) {
            for (const auto& lane : area->lanes) {
                if (lane) {
                    announce(road, *lane, "blue_concrete");
                }
            }
        }
        if (const auto junction = atlas_.junction(rx, rz); junction && junction->has_ramps() && junction->freeway.road.get() == &road) {
            announce(road, *junction->ramps[0], "green_concrete");
            announce(road, *junction->ramps[2], "green_concrete");
        }
    }

    void gantry(const RoadPoint& p) {
        for (const double side : {-kEdgePost, 0.0, kEdgePost}) {
            pole(p, side, 8, "smooth_stone", "light_gray_concrete");
        }
        for (double side = -kEdgePost; side <= kEdgePost; side += 0.5) {
            set(place(p, side, 9), "smooth_stone");
            const Place under = place(p, side, 8);
            w_.set_if_air(under.x, under.y, under.z, w_.id("iron_bars"));
        }
        for (const int travel : {1, -1}) {
            board(along(p, -travel), kKerbSide * travel * 2.0, 4, 7, 10, "green_concrete", travel);
            board(along(p, -travel), kKerbSide * travel * 7.0, 5, 7, 10, "green_concrete", travel);
            for (const double side : {4.0, 9.0}) {
                set(place(along(p, -travel * 3), kKerbSide * travel * side, 10), "sea_lantern");
                set(place(along(p, -travel * 2), kKerbSide * travel * side, 10), "iron_bars");
            }
        }
    }

    // A tall orange post with a handset under a little roof.
    void phone(const RoadPoint& p, double side, Place at) {
        const Place back = place(p, side + std::copysign(1.0, side), 0);
        set({back.x, land(back) + 1, back.z}, "orange_concrete");
        set({at.x, at.y - 1, at.z}, "smooth_stone");
        set({back.x, land(back) + 2, back.z}, "orange_concrete");
        set({back.x, land(back) + 3, back.z}, "orange_concrete_slab[type=bottom]");
        set({back.x, land(back) + 4, back.z}, "lantern[hanging=false]");
        const double nx = -p.along_z * side, nz = p.along_x * side;
        const Dir out = std::abs(nx) > std::abs(nz) ? (nx > 0 ? Dir::east : Dir::west) : (nz > 0 ? Dir::south : Dir::north);
        set({back.x - dx(out), land(back) + 2, back.z - dz(out)}, std::format("stone_button[face=wall,facing={},powered=false]", name_of(opposite(out))));
    }

    // Boards beside the road well before a lane leaves it, and one where it does.
    void announce(const Highway& road, const Highway& lane, std::string_view colour) {
        const int travel = lane.to.road.get() == &road && lane.from.road.get() == &road ? (lane.to.point > lane.from.point ? 1 : -1)
                                                                                      : direction(road, lane);
        for (const int before : {55, 8}) {
            const auto at = static_cast<std::ptrdiff_t>(lane.from.point) - travel * before;
            if (at < 6 || at + 6 >= static_cast<std::ptrdiff_t>(road.points.size())) {
                continue;
            }
            const RoadPoint& p = road.points[static_cast<std::size_t>(at)];
            const Place foot = place(p, kKerbSide * travel * (kShoulder + 1), 0);
            if (p.carried == Carried::tunnel || bridged_over(p) || !clear(foot, 2) || !clear(place(p, kKerbSide * travel * (kShoulder + 5), 0), 2)) {
                continue;
            }
            pole(p, kKerbSide * travel * (kShoulder + 1), 4, "polished_deepslate_wall", "polished_deepslate_wall");
            pole(p, kKerbSide * travel * (kShoulder + 4), 4, "polished_deepslate_wall", "polished_deepslate_wall");
            board(p, kKerbSide * travel * kShoulder, 5, 4, 8, colour, travel);
        }
    }
    static int direction(const Highway& road, const Highway& lane) {
        const RoadPoint& p = road.points[lane.from.point];
        return lane.points.front().along_x * p.along_x + lane.points.front().along_z * p.along_z > 0 ? 1 : -1;
    }

    void ramp(const Highway& road) {
        // Lamps along the outer side, and a line to stop at where it meets another road.
        for (std::size_t i = 12; i < road.points.size(); i += 22) {
            const RoadPoint& p = road.points[i];
            const Place at = place(p, kKerbSide * 4.5, 0);
            if (p.carried == Carried::ground && clear(at, 0.2f)) {
                street_lamp(p, kKerbSide * 4.5);
            }
        }
        if (road.to.road->kind != RoadKind::paved || road.points.size() < 12) {
            return;
        }
        const RoadPoint& stop = road.points[road.points.size() - 8];
        for (double side = -1.9; side <= 1.9; side += 0.5) {
            set(place(stop, side, 0), "white_concrete");
        }
        const Place sign = place(stop, kKerbSide * 4.6, 0);
        if (clear(sign, 0)) {
            pole(stop, kKerbSide * 4.6, 2, "polished_deepslate_wall", "polished_deepslate_wall");
            set(place(stop, kKerbSide * 4.6, 3), "red_concrete");
            set(place(stop, kKerbSide * 4.6, 4), "white_concrete_slab[type=bottom]");
        }
    }

    // Its arm hangs over the road, on the side towards the middle.
    void street_lamp(const RoadPoint& p, double side) {
        pole(p, side, 6, "polished_deepslate_wall", "iron_bars");
        set(place(p, side, 7), "smooth_stone_slab[type=bottom]");
        for (const double in : {1.0, 2.0}) {
            set(place(p, side - std::copysign(in, side), 7), "smooth_stone_slab[type=bottom]");
        }
        set(place(p, side - std::copysign(2.0, side), 6), "sea_lantern");
    }

    // Broken lines and signs where traffic gives way, and a lamp over the junction. Ramps have their own; see above.
    void markings(const Joint& joint) {
        for (const JointArm& arm : joint.arms) {
            const auto last = static_cast<std::ptrdiff_t>(arm.road->points.size()) - 1;
            const std::ptrdiff_t at = static_cast<std::ptrdiff_t>(arm.point) + arm.way * static_cast<std::ptrdiff_t>(arm.stop);
            if (arm.road->kind != RoadKind::paved || at < 1 || at > last - 1) {
                continue;
            }
            const RoadPoint& p = arm.road->points[static_cast<std::size_t>(at)];
            const double kerb = kKerbSide * -arm.way;  // on the left of those who arrive, who drive against `way`
            if (arm.gives_way) {
                for (double out = 0.6; out < arm.half; out += 0.4) {
                    const Place spot = place(p, kerb * out, 0);
                    const RoadCell* cell = minor_at(spot);
                    if (static_cast<int>(out / 0.8) % 2 == 0 && cell != nullptr && cell->road == arm.road.get() && cell->out <= -1) {
                        set(spot, "white_concrete");
                    }
                }
            }
            const Place post = place(p, kerb * (half_width_of(RoadKind::paved) + 1.2), 0);
            if (p.carried != Carried::ground || !clear(post, 0.2f) || std::abs(land(post) - post.y) > 2) {
                continue;
            }
            if (arm.gives_way) {
                pole(p, kerb * (half_width_of(RoadKind::paved) + 1.2), 2, "polished_deepslate_wall", "polished_deepslate_wall");
                set(place(p, kerb * (half_width_of(RoadKind::paved) + 1.2), 3), "white_concrete");
                set(place(p, kerb * (half_width_of(RoadKind::paved) + 1.2), 4), "red_concrete");
            } else if (joint.kind != JointKind::roundabout) {
                street_lamp(p, kerb * (half_width_of(RoadKind::paved) + 1.2));
            }
        }
    }

    void interchange(const Interchange& junction) {
        const Highway& paved = *junction.paved.road;
        const RoadPoint& middle = junction.freeway.road->points[junction.freeway.point];
        for (std::size_t i = 0; i < paved.points.size(); ++i) {
            const RoadPoint& p = paved.points[i];
            const double away = std::hypot(p.x - middle.x, p.z - middle.z);
            if (away > 62 || away < 19 || i % 16 != 0) {
                continue;
            }
            for (const double side : {-5.6, 5.6}) {
                if (clear(place(p, side, 0), 0.1f) && p.carried == Carried::ground) {
                    street_lamp(p, side);
                }
            }
        }
        // Signs on the paved road before each pair of ramps.
        for (const int way : {-1, 1}) {
            const auto at = static_cast<std::ptrdiff_t>(junction.paved.point) + way * 46;
            if (at < 2 || at + 2 >= static_cast<std::ptrdiff_t>(paved.points.size())) {
                continue;
            }
            const RoadPoint& p = paved.points[static_cast<std::size_t>(at)];
            const double side = kKerbSide * -way * 7.0;
            if (p.carried == Carried::ground && clear(place(p, side, 0), 0.5f)) {
                pole(p, side, 2, "polished_deepslate_wall", "polished_deepslate_wall");
                pole(p, side + std::copysign(3.0, side), 2, "polished_deepslate_wall", "polished_deepslate_wall");
                board(p, side, 4, 3, 6, "green_concrete", -way);
            }
        }
        // Under the bridge it is dark, so lamps hang from the deck.
        if (!junction.over) {
            for (const double along_paved : {-9.0, 0.0, 9.0}) {
                for (const double off : {-3.5, 3.5}) {
                    const Place at{static_cast<int>(std::floor(middle.x - middle.along_z * along_paved + middle.along_x * off)), static_cast<int>(middle.height) - kDeck,
                                   static_cast<int>(std::floor(middle.z + middle.along_x * along_paved + middle.along_z * off))};
                    set(at, "sea_lantern");
                }
            }
        }
    }

    // A dressed stone front where a road enters a hill, with lights over it.
    void portals(const Highway& road) {
        const double half = half_width_of(road.kind);
        for (std::size_t i = 1; i + 1 < road.points.size(); ++i) {
            if (road.points[i].carried != Carried::tunnel) {
                continue;
            }
            for (const int out : {-1, 1}) {
                const auto beyond = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(i) + out);
                if (road.points[beyond].carried == Carried::tunnel) {
                    continue;
                }
                portal(road.points[i], half, out);
            }
        }
    }

    void portal(const RoadPoint& p, double half, int out) {
        constexpr int kThick = 3, kWing = 7;
        for (int depth = 0; depth < kThick * 2; ++depth) {
            const RoadPoint q = along(p, out * (0.9 - depth * 0.5));
            for (double side = -half - kWing; side <= half + kWing; side += 0.5) {
                const double a = std::abs(side), over = a - half;  // beyond the opening
                const int top = over <= 0.5 ? kTunnelHeight + 4 : kTunnelHeight + 4 - static_cast<int>(over * 0.7);
                for (int k = -2; k <= top; ++k) {
                    const bool open = a < half - 1 && k >= 0 && k < kTunnelHeight - (a > half - 3 ? 1 : 0);
                    if (open) {
                        continue;
                    }
                    const Place at = place(q, side, k);
                    if (k == top && depth < 3) {
                        set(at, "smooth_stone");
                    } else if (depth == 0 && over > -1 && over < 0.6 && k >= 0) {
                        set(at, "polished_deepslate");  // pilasters
                    } else if (depth == 0 && k == kTunnelHeight + 1 && a < half) {
                        set(at, static_cast<int>(a) % 4 == 2 ? "sea_lantern" : "chiseled_stone_bricks");
                    } else {
                        set(at, portal_.at(at.x, at.y, at.z));
                    }
                }
            }
        }
    }

    // Two tracks of real rails, which carts can run on, over sleepers in the ballast.
    void tracks(const Highway& road) {
        const bool east = std::abs(road.points[0].along_x) > 0.5;
        const std::string flat = east ? "east_west" : "north_south", forwards = east ? "ascending_east" : "ascending_south", backwards = east ? "ascending_west" : "ascending_north";
        const BlockId sleeper = w_.id("stripped_dark_oak_wood"), power = w_.id("redstone_block");
        const auto last = road.points.size() - 1;
        int column = -1000000;
        for (std::size_t i = 0; i <= last; ++i) {
            const RoadPoint& p = road.points[i];
            const Place middle = place(p, 0, 0);
            const int here = east ? middle.x : middle.z;
            if (here == column) {
                continue;  // one rail for each block, though points can be closer together
            }
            column = here;
            const auto level = [&](int step) {
                for (std::size_t k = i; step > 0 ? k <= last : true; k = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(k) + step)) {
                    const Place at = place(road.points[k], 0, 0);
                    if ((east ? at.x : at.z) != here) {
                        return at.y;
                    }
                    if (k == 0) {
                        break;
                    }
                }
                return middle.y;
            };
            const int next = level(1), before = level(-1);
            const std::string& shape = next > middle.y ? forwards : before > middle.y ? backwards : flat;
            const bool crossing = [&] {
                const RoadCell* cell = minor_at(middle);
                return cell != nullptr && cell->out <= 0;
            }();
            for (const int track : {-2, 2}) {
                const Place at = place(p, track, 0);
                const bool powered = here % kPowerEvery == 0;
                for (int s = -1; s <= 1; ++s) {
                    const Place under = place(p, track + s, 0);
                    if (crossing) {
                        set(under, "spruce_planks");
                    } else if (here % 2 == 0) {
                        set(under, sleeper);
                    }
                }
                if (powered) {
                    set(at, power);
                }
                w_.set(at.x, at.y + 1, at.z, w_.id(powered ? std::format("powered_rail[powered=true,shape={},waterlogged=false]", shape) : std::format("rail[shape={},waterlogged=false]", shape)));
            }
        }
        level_crossing(road);
    }

    // Striped barriers, lights and a white cross on both sides of a road over the rails.
    void level_crossing(const Highway& rails) {
        for (const auto& road : layers_.roads) {
            if (road->kind != RoadKind::paved) {
                continue;
            }
            for (std::size_t i = 1; i < road->points.size(); ++i) {
                const RoadPoint& p = road->points[i];
                const RoadPoint& r = rails.points[0];
                const double off = (p.x - r.x) * -r.along_z + (p.z - r.z) * r.along_x, along_rails = (p.x - r.x) * r.along_x + (p.z - r.z) * r.along_z;
                constexpr double kStop = 7;
                const RoadPoint& q = road->points[i - 1];
                const double before = (q.x - r.x) * -r.along_z + (q.z - r.z) * r.along_x;
                if (along_rails < 0 || along_rails > region_size || (std::abs(off) < kStop) == (std::abs(before) < kStop)) {
                    continue;
                }
                const int travel = std::abs(off) < kStop ? 1 : -1;  // which way approaching traffic goes
                for (const int side : {-1, 1}) {
                    pole(p, side * 5.6, 2, "smooth_stone", "red_concrete");
                    set(place(p, side * 5.6, 3), "white_concrete");
                    set(place(p, side * 5.6, 4), "redstone_lamp[lit=false]");
                }
                // The barrier of the side that traffic arrives on, raised.
                for (int k = 1; k <= 5; ++k) {
                    const Place arm = place(p, kKerbSide * travel * (5.6 - 0.35 * k), 4 + k);
                    set(arm, k % 2 == 0 ? "white_concrete" : "red_concrete");
                }
                for (double side = 0.5; side <= 3.6; side += 0.5) {
                    set(place(p, kKerbSide * travel * side, 0), "white_concrete");
                }
            }
        }
    }

    // Masts on both sides carry a wire over each track.
    void overhead_line(const Highway& road) {
        const bool east = std::abs(road.points[0].along_x) > 0.5;
        const BlockId wire = w_.id(east ? "iron_chain[axis=x]" : "iron_chain[axis=z]"), hanger = w_.id("iron_bars");
        for (std::size_t i = 0; i < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            if (p.carried == Carried::tunnel) {
                continue;
            }
            for (const int track : {-2, 2}) {
                set(place(p, track, kWire), wire);
            }
            if (i % kMastEvery != kMastEvery / 2 || !clear(place(p, 0, 0), 4)) {
                continue;
            }
            for (const double side : {-5.5, 5.5}) {
                pole(p, side, kWire + 1, "smooth_stone", "light_gray_concrete");
            }
            for (double side = -5.5; side <= 5.5; side += 0.5) {
                set(place(p, side, kWire + 2), "smooth_stone_slab[type=bottom]");
            }
            for (const int track : {-2, 2}) {
                set(place(p, track, kWire + 1), hanger);
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Map<float>& height_;
    const RoadLayers& layers_;
    Mix portal_;
};

}  // namespace

void build_roadside(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) { Roadside(world, atlas, height, layers).run(); }
