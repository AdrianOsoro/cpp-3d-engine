#include "country/halt.hpp"

#include <algorithm>
#include <cmath>

#include "country/terminus.hpp"
#include "country/trackside.hpp"

namespace {

constexpr double kFromRoad = 15, kLength = 52, kPathFrom = 5;
constexpr double kDepth = 3;       // foundations reach at least this far down

class Builder {
public:
    Builder(Groundwork& works, const Halt& halt) : g_(works), w_(works.world), halt_(halt) {
        paving_ = w_.mix({{"smooth_stone", 4}, {"stone_bricks", 1}, {"andesite", 1}});
        path_ = w_.mix({{"dirt_path", 3}, {"gravel", 2}, {"coarse_dirt", 1}});
        brick_ = w_.mix({{"bricks", 5}, {"granite", 1}});
        middle_ = (halt.begin + halt.end) / 2;
        const RoadPoint& p = *std::ranges::min_element(halt.rails->points, {}, [&](const RoadPoint& q) { return std::abs(q.travelled - middle_); });
        level_ = static_cast<int>(std::floor(p.height)) + kTrainFloor;
    }

    template <typename Action>
    void each(const Action& action) const {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const RoadCell& cell = g_.roads.rail(x, z);
                if (cell.point == nullptr || cell.road != halt_.rails.get()) {
                    continue;
                }
                const double a = std::abs(cell.side), from_road = (cell.point->travelled - halt_.crossing) * halt_.way;
                if (a >= kHaltEdge - 0.5 && a < kHaltBack + 0.6 && from_road > kPathFrom && from_road < kFromRoad + kLength + 2) {
                    action(w_.x0() + x, w_.z0() + z, cell, a, from_road);
                }
            }
        }
    }

    void build() const {
        each([&](int x, int z, const RoadCell& cell, double a, double from_road) { column(x, z, cell, a, from_road); });
        for (const RoadPoint& p : halt_.rails->points) {
            const double from_road = (p.travelled - halt_.crossing) * halt_.way;
            const auto n = static_cast<int>(std::floor(from_road - kFromRoad));
            if (n < 0 || n >= static_cast<int>(kLength) || n % 13 != 4 || std::floor(from_road) == last_) {
                continue;
            }
            last_ = std::floor(from_road);
            for (const double side : {-10.5, 10.5}) {
                if (std::abs(p.travelled - middle_) > 8) {
                    lamp(p, side);
                }
            }
        }
        for (const double side : {-10.0, 10.0}) {
            const RoadPoint& p = *std::ranges::min_element(halt_.rails->points, {}, [&](const RoadPoint& q) { return std::abs(q.travelled - middle_); });
            const double tx = p.along_z * side, tz = -p.along_x * side;
            const Dir to_track = std::abs(tx) > std::abs(tz) ? (tx > 0 ? Dir::east : Dir::west) : (tz > 0 ? Dir::south : Dir::north);
            const Plot seat(w_, static_cast<int>(std::floor(p.x - p.along_z * std::copysign(11.0, side))), level_, static_cast<int>(std::floor(p.z + p.along_x * std::copysign(11.0, side))), to_track);
            for (int v = -2; v <= 2; ++v) {
                seat.put(0, 1, v, seat.facing("spruce_stairs", Way::back, "half=bottom"));
            }
            seat.put(0, 3, -4, "lantern[hanging=true]");
        }
    }

private:
    void column(int x, int z, const RoadCell& cell, double a, double from_road) const {
        const int rails = static_cast<int>(std::floor(cell.point->height)), land = g_.ground(x, z);
        const bool half = cell.point->height - rails >= 0.5;
        const double u = from_road - kFromRoad;
        const int top = u >= 0 ? rails + kTrainFloor : u >= -2 ? rails + 1 : rails;
        for (int y = top + 1; y <= std::max(top + 7, land + 1) && a > 8.6; ++y) {
            w_.set(x, y, z, air);
        }
        if (u < -2) {
            if (a > 8.6 && a < 11.2) {
                for (int y = std::min(land, top - 1); y < top; ++y) {
                    w_.set(x, y, z, w_.id("dirt"));
                }
                w_.set(x, top, z, path_.at(x, top, z));
            }
            return;
        }
        const bool front = a < kHaltEdge + 0.5, back = a > kHaltBack - 0.4, end = u < 0 || u > kLength;
        for (int y = std::min(land - 1, top - static_cast<int>(kDepth)); y < top; ++y) {
            w_.set(x, y, z, front || back || end ? brick_.at(x, y, z) : w_.id("stone"));
        }
        if (u < 0) {
            // Two low steps up from the path.
            w_.set(x, top, z, w_.id("stone_bricks"));
            if (u >= -1) {
                w_.set(x, top + 1, z, w_.id("stone_brick_slab[type=bottom]"));
            }
            return;
        }
        w_.set(x, top, z, front ? w_.id("smooth_quartz") : a < kHaltEdge + 1.5 ? w_.id("yellow_concrete") : paving_.at(x, top, z));
        const double from_middle = std::abs(cell.point->travelled - middle_);
        if (half && from_middle > 6.5) {
            w_.set(x, top + 1, z, w_.id(front ? "smooth_quartz_slab[type=bottom]" : "smooth_stone_slab[type=bottom]"));
        }
        shelter(x, z, a, from_middle, back);
        if (back && from_middle > 6.5) {
            w_.set(x, top + 1, z, w_.id("spruce_planks"));
            w_.set(x, top + 2, z, w_.id("spruce_fence"));
        }
    }

    // Brick to sit against, glass above, and a roof that reaches out over the platform.
    void shelter(int x, int z, double a, double from_middle, bool back) const {
        if (from_middle > 6.5) {
            return;
        }
        const bool end = from_middle > 5.5;
        if (a > 9.5) {
            for (int h = 1; h <= 3; ++h) {
                if (back || (end && a > 10.4)) {
                    w_.set(x, level_ + h, z, h == 1 ? brick_.at(x, level_ + h, z) : w_.id(back && static_cast<int>(from_middle) % 3 == 2 ? "stripped_spruce_wood" : "glass"));
                }
            }
        }
        if (a > 8.6) {
            w_.set(x, level_ + 4, z, w_.id(a > 9.5 ? "stripped_spruce_wood" : "spruce_slab[type=top]"));
            w_.set(x, level_ + 5, z, w_.id("deepslate_tile_slab[type=bottom]"));
        }
    }

    void lamp(const RoadPoint& p, double side) const {
        const int x = static_cast<int>(std::floor(p.x - p.along_z * side)), z = static_cast<int>(std::floor(p.z + p.along_x * side));
        const int y = static_cast<int>(std::floor(p.height)) + kTrainFloor + 1;
        for (int k = 0; k < 4; ++k) {
            w_.set(x, y + k, z, w_.id("polished_deepslate_wall"));
        }
        w_.set(x, y + 4, z, w_.id("sea_lantern"));
        w_.set(x, y + 5, z, w_.id("smooth_stone_slab[type=bottom]"));
    }

    Groundwork& g_;
    World& w_;
    Halt halt_;
    Mix paving_, path_, brick_;
    double middle_ = 0;
    int level_ = 0;
    mutable double last_ = -1;
};

}  // namespace

std::optional<Halt> halt_in(const Atlas& atlas, int region_x, int region_z) {
    if (!atlas.village(region_x, region_z)) {
        return std::nullopt;
    }
    const auto roads = atlas.roads(region_x, region_z);
    for (const auto& rails : roads) {
        if (rails->kind != RoadKind::rail) {
            continue;
        }
        for (const auto& road : roads) {
            if (road->kind != RoadKind::paved) {
                continue;
            }
            for (const LevelCrossing& crossing : level_crossings(*rails, *road)) {
                const double at = rails->points[crossing.rail_point].travelled;
                if (std::floor(crossing.x / region_size) != region_x || std::floor(crossing.z / region_size) != region_z) {
                    continue;
                }
                for (const int way : {1, -1}) {
                    const double a = at + way * kPathFrom, b = at + way * (kFromRoad + kLength + 3), begin = at + way * kFromRoad, end = begin + way * kLength;
                    const bool fits = std::ranges::all_of(rails->points, [&](const RoadPoint& p) {
                        return p.travelled < std::min(a, b) || p.travelled > std::max(a, b) || (p.carried == Carried::ground && !in_terminus(*rails, p.travelled) && std::abs(p.slope) < 0.05);
                    });
                    if (fits && std::min(a, b) > 0 && std::max(a, b) < rails->points.back().travelled) {
                        return Halt{rails, at, way, std::min(begin, end), std::max(begin, end)};
                    }
                }
            }
        }
    }
    return std::nullopt;
}

void plan_halt(Groundwork& works) {
    const auto halt = halt_in(works.atlas, works.region_x(), works.region_z());
    if (!halt) {
        return;
    }
    const auto builder = std::make_shared<Builder>(works, *halt);
    builder->each([&](int x, int z, const RoadCell&, double, double) { works.used(x - works.world.x0(), z - works.world.z0()) = 1; });
    works.later.push_back([builder] { builder->build(); });
}
