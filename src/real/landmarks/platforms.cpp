// The platforms of Flinders Street Station at the height of the trains' doors: the station is built with one floor, and
// here that floor follows the rails, with ramps in steps of half a block up to the gates and to the building beside it.
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "real/landmarks/landmarks.hpp"
#include "real/lanes.hpp"
#include "real/station_ways.hpp"

namespace real::built {

namespace {

constexpr int kHallFeet = 2 * (kHallFloor + 1);  // in half blocks, like all heights here
constexpr double kGateFeet = kHallFloor + 1.5;    // in the way through lies half a step
constexpr double kGateLine = 7.5;                // the walk and the gates, across
constexpr double kNearGates = 3;                 // of that, beside the gates
constexpr int kDoors = 2;                        // of a train, over its rails
constexpr double kTrackSide = 2.0;               // nothing of a platform is nearer to a track's middle
constexpr int kReach = 17;                       // blocks from a track within which the floor follows it
constexpr double kLevel = 5;                     // so far from a track's middle a platform is level across

struct Near {
    float away = 1000;
    int rail = 0;
    std::int64_t track = 0;
};

// The part that stands on the ground carries the platforms.
std::optional<Shape> ground_floor(const Tile& tile) {
    std::optional<Shape> best;
    constexpr float kUpstairs = 3;
    for (const Building& b : tile.buildings) {
        if (is_flinders(b) && b.from < kUpstairs) {
            Shape s = shape_of(b.outline);
            if (!best || s.area > best->area) {
                best = std::move(s);
            }
        }
    }
    return best;
}

}  // namespace

struct PlatformFloors::Plan {
    const Tile& tile;
    Shape shape;
    StreetPlan streets;
    std::vector<Near> near;  // for each column of the shape's box

    Plan(const Tile& t, Shape s) : tile(t), shape(std::move(s)), streets(t), near(shape.cells.size()) {
        for (std::size_t w = 0; w < tile.ways.size(); ++w) {
            const Way& way = tile.ways[w];
            if (way.kind != WayKind::train) {
                continue;
            }
            const auto length = static_cast<int>(streets.length(w));
            for (int metre = 0; metre <= length; ++metre) {
                const auto along = static_cast<float>(metre);
                const Metres p = streets.place(w, along, 0);
                const int cx = static_cast<int>(std::floor(p.x)), cz = static_cast<int>(std::floor(p.z));
                if (cx < shape.x0 - kReach || cz < shape.z0 - kReach || cx > shape.x0 + shape.w + kReach || cz > shape.z0 + shape.d + kReach) {
                    continue;
                }
                const int rail = static_cast<int>(std::lround(2 * streets.surface(w, along, 0)));
                for (int z = std::max(cz - kReach, shape.z0); z <= std::min(cz + kReach, shape.z0 + shape.d - 1); ++z) {
                    for (int x = std::max(cx - kReach, shape.x0); x <= std::min(cx + kReach, shape.x0 + shape.w - 1); ++x) {
                        Near& n = near[shape.at(x, z)];
                        const auto away = static_cast<float>(std::hypot(x + 0.5 - p.x, z + 0.5 - p.z));
                        if (std::pair{away, way.id} < std::pair{n.away, n.track}) {
                            n = {away, rail, way.id};
                        }
                    }
                }
            }
        }
    }

    bool stands(int x, int z) const { return shape.cell(x, z) != Cell::outside; }

    int feet(int x, int z) const {
        const double past = behind_walk(x, z);
        if (!stands(x, z) || past <= 0) {
            return kLeave;
        }
        const Near& n = near[shape.at(x, z)];
        if (n.away > kReach || n.away < kTrackSide) {
            return kLeave;
        }
        const int low = n.rail + kDoors, drop = std::abs(kHallFeet - low);
        // Half a block for each block: from the gates' walk, and from the building along the first platform.
        const int climbed = static_cast<int>(std::floor(std::min(past, kLevel + drop - static_cast<double>(n.away))));
        if (climbed <= 0) {
            return kLeave;
        }
        return low < kHallFeet ? std::max(low, kHallFeet - climbed) : std::min(low, kHallFeet + climbed);
    }
};

PlatformFloors::PlatformFloors(const Tile& tile) {
    if (std::ranges::none_of(tile.ways, [](const Way& w) { return !w.rail_height.empty(); })) {
        return;
    }
    if (auto shape = ground_floor(tile)) {
        plan_ = std::make_unique<Plan>(tile, std::move(*shape));
    }
}
PlatformFloors::~PlatformFloors() = default;

int PlatformFloors::feet(int x, int z) const { return any() ? plan_->feet(x, z) : kLeave; }

bool PlatformFloors::under_hall(int x, int z) const { return any() && plan_->stands(x, z) && behind_walk(x, z) <= 0; }

int PlatformFloors::rail_below(int x, int z) const {
    if (!under_hall(x, z)) {
        return kLeave;
    }
    const Near& n = plan_->near[plan_->shape.at(x, z)];
    constexpr double kTouched = 0.3;  // columns that a track only just meets
    return n.away < kTrackSide + kTouched ? n.rail : kLeave;
}

bool PlatformFloors::railing(int x, int z) const {
    const double past = behind_walk(x, z);
    if (!any() || past > 0 || past < -kGateLine || !plan_->stands(x, z)) {
        return false;
    }
    for (const Dir d : all_dirs) {
        const int nx = x + dx(d), nz = z + dz(d);
        const bool track = plan_->stands(nx, nz) && behind_walk(nx, nz) > 0 && plan_->near[plan_->shape.at(nx, nz)].away < kTrackSide;
        if (track || (!plan_->stands(nx, nz) && ground_y(plan_->tile, nx, nz) < kHallFloor)) {
            return true;
        }
    }
    return false;
}

StationWays PlatformFloors::ways() const {
    StationWays all;
    if (!any()) {
        return all;
    }
    const auto column = [](double v) { return static_cast<int>(std::floor(v)); };
    const auto known = [&](Metres p) { return plan_->stands(column(p.x), column(p.z)); };
    const auto feet_at = [&](Metres p) {
        const int f = plan_->feet(column(p.x), column(p.z));
        return f == kLeave ? kHallFeet : f;
    };
    for (const GatePlace& g : gate_places()) {
        if (known(g.at)) {
            all.gates.push_back({g.at, g.to, kGateFeet, g.width});
        }
    }
    // Across the platforms where they begin: every run of floor between two tracks is one of them.
    constexpr double kStep = 0.5, kNarrow = 3, kFarthest = 24, kAcross = 12;
    int platform = 0;
    double from = 0;
    bool in = false;
    for (double v = kWalkFrom; v <= kWalkTo + kStep; v += kStep) {
        const Metres at = beyond_walk(kAcross, v);
        const bool floor = v <= kWalkTo && known(at) && plan_->near[plan_->shape.at(column(at.x), column(at.z))].away >= kTrackSide;
        if (floor && !in) {
            from = v;
        }
        if (!floor && in && v - from >= kNarrow) {
            const double middle = (from + v - kStep) / 2;
            StationWays::Stairs s;
            s.head = beyond_walk(-1, middle);
            s.head_feet = kHallFeet / 2.0;
            double down = 0;
            int before = kHallFeet;
            for (double u = kStep; u < kFarthest; u += kStep) {
                if (const int f = feet_at(beyond_walk(u, middle)); f != before) {
                    before = f;
                    down = u;
                }
            }
            s.foot = beyond_walk(down + 1, middle);
            s.foot_feet = feet_at(s.foot) / 2.0;
            s.width = v - from;
            s.platform = platform++;
            all.stairs.push_back(s);
        }
        in = floor;
    }
    // Along each track, a point every few blocks where people stand beside it.
    constexpr float kEvery = 4;
    constexpr double kWait = 3.2;
    for (std::size_t w = 0; w < plan_->tile.ways.size(); ++w) {
        const Way& way = plan_->tile.ways[w];
        if (way.kind != WayKind::train) {
            continue;
        }
        for (const int side : {-1, 1}) {
            StationWays::Edge e{way.id, side, {}, {}};
            const auto done = [&] {
                if (e.points.size() > 1) {
                    all.edges.push_back(e);
                }
                e.points.clear(), e.feet.clear();
            };
            for (float s = 0; s <= plan_->streets.length(w); s += kEvery) {
                const Metres p = plan_->streets.place(w, s, static_cast<float>(side * kWait));
                const int f = plan_->feet(column(p.x), column(p.z));
                if (f == kLeave || std::abs(f - 2 * plan_->streets.surface(w, s, 0) - kDoors) > 1.01) {
                    done();  // no floor, or still on the ramp
                    continue;
                }
                e.points.push_back(p);
                e.feet.push_back(f / 2.0);
            }
            done();
        }
    }
    return all;
}

void lay_platforms(World& world, const PlatformFloors& floors) {
    const BlockId floor = world.id("polished_diorite"), half = world.id(slab("polished_diorite")), under = world.id("bricks"), bars = world.id("iron_bars"), step = world.id(slab("smooth_stone"));
    constexpr int kThings = 3, kPillar = 4, kBase = 3;
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            const int feet = floors.feet(x, z);
            const auto was = [&](int h) { return world.get(x, kHallFloor + h, z); };
            // The base of the hall does not fill the tunnels.
            if (const int rail = floors.rail_below(x, z); rail != PlatformFloors::kLeave) {
                for (int y = (rail + 1) / 2; y < kHallFloor; ++y) {
                    world.set(x, y, z, air);
                }
            }
            // The walk is for walking: nobody sits, or climbs a bench, beside its railing.
            if (floors.under_hall(x, z) && behind_walk(x, z) > kNearGates - kGateLine && world.state(was(1)).contains("spruce_stairs")) {
                world.set(x, kHallFloor + 1, z, air);
            }
            if (const BlockId there = world.get(x, kHallFloor + 1, z); floors.railing(x, z) && (there == air || there == step || there == bars)) {
                world.set(x, kHallFloor + 1, z, bars);
                // Beside a gate people stand half a block higher.
                if (behind_walk(x, z) < kNearGates - kGateLine) {
                    world.set_if_air(x, kHallFloor + 2, z, bars);
                }
            }
            if (feet == PlatformFloors::kLeave || feet == kHallFeet) {
                continue;
            }
            const int top = (feet + 1) / 2 - 1;
            const bool pillar = was(1) != air && was(1) == was(2) && was(2) == was(3) && was(3) == was(kPillar);
            std::vector<BlockId> things;
            for (int h = 1; h <= kThings && was(h) != air && !pillar; ++h) {
                things.push_back(was(h));
            }
            const BlockId post = was(1);
            // The brick base goes down past the bed of the track beside it.
            for (int y = std::min(top, kHallFloor) - kBase; y < top; ++y) {
                world.set(x, y, z, under);
            }
            for (int y = top; y <= kHallFloor + static_cast<int>(things.size()); ++y) {
                world.set(x, y, z, pillar ? post : air);
            }
            if (!pillar) {
                world.set(x, top, z, feet % 2 != 0 && things.empty() ? half : floor);
                for (std::size_t n = 0; n < things.size(); ++n) {
                    world.set(x, top + 1 + static_cast<int>(n), z, things[n]);
                }
            }
        }
    }
}

}  // namespace real::built

namespace real {

StationWays flinders_ways(const Tile& tile) { return built::PlatformFloors(tile).ways(); }

bool below_flinders_hall(const Tile& tile, int x, int z) {
    return built::behind_walk(x, z) <= 0 && built::in_flinders_hall_or_walk(x, z) && std::ranges::any_of(tile.buildings, [&](const Building& b) { return built::is_flinders(b) && b.from < 3 && built::holds(b.outline, x + 0.5, z + 0.5); });
}

}  // namespace real
