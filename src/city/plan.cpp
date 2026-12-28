#include "city/plan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>

#include "core/noise.hpp"

namespace {

// A smooth curve through the points, sampled every half block.
std::vector<Point> curve(const std::vector<Point>& points) {
    std::vector<Point> out;
    const auto at = [&](std::ptrdiff_t i) {
        return points[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(i, 0, std::ssize(points) - 1))];
    };
    for (std::ptrdiff_t i = 0; i + 1 < std::ssize(points); ++i) {
        const Point a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        const int pieces = std::max(1, static_cast<int>(std::hypot(c.x - b.x, c.z - b.z) * 2));
        for (int k = 0; k < pieces; ++k) {
            const double t = static_cast<double>(k) / pieces;
            const auto spline = [t](double p0, double p1, double p2, double p3) {
                return 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t +
                              (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
            };
            out.push_back({spline(a.x, b.x, c.x, d.x), spline(a.z, b.z, c.z, d.z)});
        }
    }
    out.push_back(points.back());
    return out;
}

class Planner {
public:
    Planner(const Land& land, std::uint64_t seed) : land_(land), seed_(stream_seed(seed, "plan")) {}

    CityPlan run() {
        natural_ground();
        landmarks();
        city_wall();
        main_roads();
        side_streets();
        settle_ground();
        mills();
        lots();
        more_wheels();
        return std::move(plan_);
    }

private:
    static constexpr double max_slope_per_sample = 0.25;  // half a block of height for each block walked

    void natural_ground() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                double h = land_.height(x + 0.5, z + 0.5);
                before_river_(x, z) = static_cast<float>(h);
                const RiverHere river = land_.river(x + 0.5, z + 0.5);
                if (h < sea_level) {
                    plan_.use(x, z) = Use::sea;
                    plan_.water(x, z) = sea_level;
                }
                if (river.distance < river.half_width && z < 441) {
                    const double depth = 2 + 1.6 * (1 - river.distance / river.half_width);
                    plan_.use(x, z) = Use::river;
                    plan_.water(x, z) = river.level;
                    h = river.level - depth;
                } else if (river.distance < river.half_width + 40 && h >= sea_level) {
                    const double out = river.distance - river.half_width;
                    // Steep banks, and never lower than the water.
                    h = std::clamp(h, river.level + 1.3, river.level + 2.3 + 1.7 * out + 0.03 * out * out);
                }
                plan_.height(x, z) = static_cast<float>(h);
            }
        }
    }

    void reserve(const Rect& area, int y, Use use) {
        for (int z = area.z0; z <= area.z1; ++z) {
            for (int x = area.x0; x <= area.x1; ++x) {
                if (Map<int>::inside(x, z) && plan_.use(x, z) != Use::river) {
                    plan_.use(x, z) = use;
                    plan_.height(x, z) = static_cast<float>(y);
                }
            }
        }
    }

    void landmarks() {
        reserve(plan_.castle, plan_.castle_y, Use::landmark);
        plan_.cathedral_y = static_cast<int>(before_river_(150, 236)) + 1;
        reserve({plan_.cathedral.x0 - 4, plan_.cathedral.z0 - 5, plan_.cathedral.x1 + 4, plan_.cathedral.z1 + 3},
                plan_.cathedral_y, Use::landmark);
        reserve({70, 427, 444, 440}, quay_y, Use::quay);
    }

    void city_wall() {
        plan_.wall = curve({{66, 440}, {58, 392}, {55, 335}, {62, 258}, {92, 196}, {142, 158}, {200, 128}});
        const auto east = curve({{311, 120}, {344, 184}, {398, 206}, {443, 262}, {455, 338}, {452, 392}, {446, 440}});
        plan_.wall.insert(plan_.wall.end(), east.begin(), east.end());
        for (std::size_t i = 0; i < plan_.wall.size(); ++i) {
            const Point p = plan_.wall[i];
            for (int z = static_cast<int>(p.z) - 14; z <= static_cast<int>(p.z) + 14; ++z) {
                for (int x = static_cast<int>(p.x) - 14; x <= static_cast<int>(p.x) + 14; ++x) {
                    if (Map<int>::inside(x, z)) {
                        const auto d = static_cast<float>(std::hypot(x + 0.5 - p.x, z + 0.5 - p.z));
                        plan_.wall_distance(x, z) = std::min(plan_.wall_distance(x, z), d);
                    }
                }
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (plan_.wall_distance(x, z) < 2.8f && plan_.use(x, z) == Use::open) {
                    plan_.use(x, z) = Use::wall;
                }
            }
        }
        // Inside: between the two halves, and south of the wall at that x.
        for (int x = 0; x < region_size; ++x) {
            double north = 1e9;
            for (std::size_t i = 0; i < plan_.wall.size(); ++i) {
                if (std::abs(plan_.wall[i].x - (x + 0.5)) < 0.8) {
                    north = std::min(north, plan_.wall[i].z);
                }
            }
            if (x > 200 && x < 311) {
                north = 148;
            }
            north_limit_[static_cast<std::size_t>(x)] = north;
        }
    }

    bool within_walls(int x, int z) const {
        return Map<int>::inside(x, z) && z > north_limit_[static_cast<std::size_t>(x)] + 5 && z < 441 &&
               plan_.wall_distance(x, z) > 5;
    }

    void add_road(const std::vector<Point>& line, int width, Use use, bool may_bridge) {
        Road road;
        road.width = width;
        road.use = use;
        std::vector<bool> fixed;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const Point p = line[i];
            const Point before = line[i > 3 ? i - 3 : 0];
            const Point after = line[std::min(i + 3, line.size() - 1)];
            const double length = std::max(1e-6, std::hypot(after.x - before.x, after.z - before.z));
            const int x = static_cast<int>(p.x);
            const int z = static_cast<int>(p.z);
            double h = 0;
            int count = 0;
            for (int dz = -4; dz <= 4; dz += 2) {
                for (int dx = -4; dx <= 4; dx += 2) {
                    if (Map<int>::inside(x + dx, z + dz)) {
                        h += before_river_(x + dx, z + dz);
                        ++count;
                    }
                }
            }
            if (count == 0) {
                return;
            }
            const bool known = is_road(plan_.use(x, z));
            fixed.push_back(known);
            road.samples.push_back({p.x, p.z, known ? plan_.height(x, z) : h / count,
                                    (after.x - before.x) / length, (after.z - before.z) / length});
        }
        settle(road, fixed);
        paint(road, may_bridge);
        plan_.roads.push_back(std::move(road));
    }

    // Smooths the road's height and keeps it walkable, without moving the points where it meets other roads.
    static void settle(Road& road, const std::vector<bool>& fixed) {
        auto& s = road.samples;
        for (int round = 0; round < 40; ++round) {
            for (std::size_t i = 1; i + 1 < s.size(); ++i) {
                if (!fixed[i]) {
                    s[i].height = 0.5 * s[i].height + 0.25 * (s[i - 1].height + s[i + 1].height);
                }
            }
        }
        for (int round = 0; round < 60; ++round) {
            bool changed = false;
            const auto limit = [&](std::size_t i, std::size_t from) {
                if (fixed[i]) {
                    return;
                }
                const double h = std::clamp(s[i].height, s[from].height - max_slope_per_sample, s[from].height + max_slope_per_sample);
                changed |= h != s[i].height;
                s[i].height = h;
            };
            for (std::size_t i = 1; i < s.size(); ++i) {
                limit(i, i - 1);
            }
            for (std::size_t i = s.size() - 1; i-- > 0;) {
                limit(i, i + 1);
            }
            if (!changed) {
                break;
            }
        }
    }

    void paint(const Road& road, bool may_bridge) {
        const double half = road.width / 2.0;
        Map<float> nearest(1e6f);
        for (const RoadSample& s : road.samples) {
            const int reach = road.width / 2 + 1;
            for (int z = static_cast<int>(s.z) - reach; z <= static_cast<int>(s.z) + reach; ++z) {
                for (int x = static_cast<int>(s.x) - reach; x <= static_cast<int>(s.x) + reach; ++x) {
                    if (!Map<int>::inside(x, z)) {
                        continue;
                    }
                    const auto d = static_cast<float>(std::hypot(x + 0.5 - s.x, z + 0.5 - s.z));
                    if (d > half || d >= nearest(x, z)) {
                        continue;
                    }
                    const Use use = plan_.use(x, z);
                    if (use == Use::river || use == Use::sea) {
                        if (may_bridge) {
                            nearest(x, z) = d;
                            plan_.deck(x, z) = static_cast<float>(s.height);
                        }
                    } else if (use == Use::open || use == Use::wall || (nearest(x, z) < 1e5f)) {
                        nearest(x, z) = d;
                        plan_.use(x, z) = road.use;
                        plan_.height(x, z) = static_cast<float>(s.height);
                    }
                }
            }
        }
    }

    void plaza(Point centre, double radius_x, double radius_z, double y) {
        for (int z = static_cast<int>(centre.z - radius_z); z <= static_cast<int>(centre.z + radius_z); ++z) {
            for (int x = static_cast<int>(centre.x - radius_x); x <= static_cast<int>(centre.x + radius_x); ++x) {
                const double u = (x + 0.5 - centre.x) / radius_x;
                const double v = (z + 0.5 - centre.z) / radius_z;
                if (u * u + v * v < 1 + 0.12 * (noise2(seed_ ^ 9, x / 9.0, z / 9.0) - 0.5) &&
                    plan_.use(x, z) != Use::river && plan_.use(x, z) != Use::landmark) {
                    plan_.use(x, z) = Use::plaza;
                    plan_.height(x, z) = static_cast<float>(y);
                }
            }
        }
    }

    double natural(double x, double z) const { return before_river_(static_cast<int>(x), static_cast<int>(z)); }

    void main_roads() {
        const Point m = plan_.market;
        plaza(m, 31, 27, std::floor(natural(m.x, m.z + 4)));
        // The cathedral square, reached from the church by a broad stair.
        const int square_y = static_cast<int>(natural(150, 284));
        plaza({150, 287}, 27, 17, square_y);
        for (int z = plan_.cathedral.z1 + 4; z < 276; ++z) {
            for (int x = 133; x <= 167; ++x) {
                plan_.use(x, z) = Use::plaza;
                plan_.height(x, z) = static_cast<float>(std::max<double>(square_y, plan_.cathedral_y - 0.75 * (z - plan_.cathedral.z1 - 3)));
            }
        }
        const auto main = [&](std::vector<Point> points, int width, bool bridge = false) {
            add_road(curve(points), width, Use::main_road, bridge);
        };
        main({{m.x, m.z}, {246, 350}, {236, 385}, {243, 415}, {240, 434}}, 9);                       // to the harbour
        main({{m.x, m.z}, {212, 312}, {186, 296}, {150, 288}}, 8);                                   // to the cathedral
        main({{m.x, m.z}, {286, 316}, {324, 318}, {366, 312}, {410, 322}, {453, 324}, {505, 330}}, 9, true);  // east gate
        plan_.gates.push_back(static_cast<int>(plan_.roads.size()) - 1);
        main({{m.x, m.z}, {204, 334}, {160, 330}, {110, 338}, {56, 332}, {6, 338}}, 8);              // west gate
        plan_.gates.push_back(static_cast<int>(plan_.roads.size()) - 1);
        // Up to the castle: across the slope, then back and forth up the rock.
        main({{m.x, m.z}, {240, 290}, {228, 258}, {238, 226}, {276, 206}, {300, 190}, {286, 174}, {240, 172}, {206, 176},
              {184, 158}, {188, 120}, {198, 90}, {206, 88}}, 7);
        main({{110, 338}, {96, 372}, {100, 404}, {150, 411}, {198, 404}, {240, 409}, {290, 412}, {324, 409}, {372, 411},
              {412, 402}, {426, 366}, {418, 322}}, 7, true);                                          // round the lower town
    }

    void side_streets() {
        Rng rng(stream_seed(seed_, "streets"));
        const auto wander = [&](double value, int line, double amount) {
            return amount * 2 * (noise2(seed_ ^ 0x31, value / 42, line * 5.3) - 0.5);
        };
        // The footbridge and a third crossing come first, then streets along the slope, then the ones that climb it.
        add_road(curve({{278, 262}, {306, 256}, {331, 254}, {356, 258}, {388, 262}}), 3, Use::alley, true);
        add_road(curve({{246, 366}, {284, 362}, {323, 364}, {362, 360}, {422, 352}}), 5, Use::street, true);
        int line = 0;
        for (const double base : {384.0, 352.0, 296.0, 268.0, 236.0, 206.0}) {
            ++line;
            std::vector<Point> points;
            for (double x = 60; x <= 452; x += 14) {
                points.push_back({x, base + wander(x, line, 15)});
            }
            add_where_free(curve(points), line % 3 == 0 ? 4 : 5, Use::street);
        }
        for (const double base : {82.0, 112.0, 186.0, 214.0, 268.0, 298.0, 350.0, 384.0, 420.0}) {
            ++line;
            std::vector<Point> points;
            for (double z = 170; z <= 432; z += 14) {
                points.push_back({base + wander(z, line, 13), z});
            }
            add_where_free(curve(points), rng.chance(0.4) ? 4 : 3, rng.chance(0.5) ? Use::street : Use::alley);
        }
    }

    void add_where_free(const std::vector<Point>& line, int width, Use use) {
        std::vector<Point> part;
        const auto flush = [&] {
            if (part.size() > 44) {
                add_road(part, width, use, false);
            }
            part.clear();
        };
        int parallel = 0;  // samples spent inside another road; crossing is fine, running along it is not
        for (const Point p : line) {
            const int x = static_cast<int>(p.x);
            const int z = static_cast<int>(p.z);
            const Use here = Map<int>::inside(x, z) ? plan_.use(x, z) : Use::sea;
            const bool free = within_walls(x, z) && (here == Use::open || is_road(here)) && here != Use::quay &&
                              land_.river(p.x, p.z).distance > 13;
            parallel = is_road(here) ? parallel + 1 : 0;
            if (!free || parallel > 30) {
                flush();
                continue;
            }
            part.push_back(p);
        }
        flush();
    }

    // Lets the ground meet every road, river and landmark at a slope instead of a cliff.
    void settle_ground() {
        struct Step {
            int x, z, distance;
        };
        std::queue<Step> queue;
        Map<float> low(-1e6f), high(1e6f);
        Map<bool_> seen;
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (is_road(plan_.use(x, z))) {
                    queue.push({x, z, 0});
                    seen(x, z).value = true;
                    low(x, z) = high(x, z) = plan_.height(x, z);
                }
            }
        }
        while (!queue.empty()) {
            const Step at = queue.front();
            queue.pop();
            if (at.distance >= 14) {
                continue;
            }
            for (const Dir d : all_dirs) {
                const int x = at.x + dx(d);
                const int z = at.z + dz(d);
                if (!Map<int>::inside(x, z) || seen(x, z).value || plan_.use(x, z) != Use::open) {
                    continue;
                }
                seen(x, z).value = true;
                low(x, z) = low(at.x, at.z) - 0.7f;
                high(x, z) = high(at.x, at.z) + 0.8f;
                plan_.height(x, z) = std::clamp(plan_.height(x, z), low(x, z), high(x, z));
                queue.push({x, z, at.distance + 1});
            }
        }
    }

    // Mills take their places on the river bank before the other houses, each with a road close to its door.
    void mills() {
        for (const int size : {9, 8, 7}) {
            mills_of(size, size);
        }
    }

    // Workshops that happen to stand by the water put a wheel in it too.
    void more_wheels() {
        for (const Lot& lot : plan_.lots) {
            const int z = (lot.z0 + lot.z1) / 2;
            for (const Dir river : {Dir::east, Dir::west}) {
                const int edge = river == Dir::east ? lot.x1 : lot.x0;
                int gap = 0;
                while (gap < 7 && plan_.use(edge + dx(river) * (gap + 1), z) != Use::river) {
                    gap += plan_.use(edge + dx(river) * (gap + 1), z) == Use::open ? 1 : 99;
                }
                const int x = edge + dx(river) * gap;
                if (gap > 6 || std::ranges::any_of(plan_.mills, [&](const Mill& m) { return std::abs(m.z - z) < 30; })) {
                    continue;
                }
                bool stream = true;
                for (int b = -4; b <= 4; ++b) {
                    for (int k = 3; k <= 4; ++k) {
                        stream &= plan_.use(x + dx(river) * k, z + b) == Use::river && plan_.deck(x + dx(river) * k, z + b) == 0;
                    }
                }
                const int water = plan_.water(x + dx(river) * 3, z);
                if (stream && lot.y >= water && lot.y <= water + 8) {
                    plan_.mills.push_back({x, z, lot.y, water, 0, gap, river});
                }
            }
        }
    }

    void mills_of(int width, int depth) {
        for (int z = 190; z < 420 && plan_.mills.size() < 3; ++z) {
            for (const int side : {-1, 1}) {
                // From the middle of the river out to its bank.
                int x = 0;
                for (int c = 250; c < 420 && x == 0; ++c) {
                    if (plan_.use(c, z) == Use::river) {
                        x = c;
                    }
                }
                while (x > 0 && x < region_size - 1 && plan_.use(x, z) == Use::river) {
                    x += side;
                }
                if (x == 0) {
                    continue;
                }
                // The bank curves; the house stands clear of the water along its whole length.
                for (int b = -width / 2; b <= width / 2; ++b) {
                    while (x > 6 && x < region_size - 6 && (plan_.use(x, z + b) == Use::river)) {
                        x += side;
                    }
                }
                const int near = x, far = x + side * (depth - 1);
                const Rect r{std::min(near, far), z - width / 2, std::max(near, far), z + width / 2};
                const int water = plan_.water(near - side * 3, z);
                const bool apart = std::ranges::all_of(plan_.mills, [&](const Mill& m) { return std::abs(m.z - z) > 45; });
                bool stream = water != 0;
                for (int b = -4; b <= 4; ++b) {
                    for (int k = 3; k <= 4; ++k) {
                        stream &= plan_.use(near - side * k, z + b) == Use::river && plan_.deck(near - side * k, z + b) == 0;
                    }
                }
                if (!apart || !stream || !fits(r)) {
                    continue;
                }
                double road = 0;
                for (int k = 1; k <= 7 && road == 0; ++k) {
                    if (is_road(plan_.use(far + side * k, z))) {
                        road = plan_.height(far + side * k, z);
                    }
                }
                const int y = static_cast<int>(road);
                if (road == 0 || y < water + 1 || y > water + 7) {
                    continue;
                }
                const Dir front = side > 0 ? Dir::east : Dir::west;
                claim(r, y, front, District::crafts);
                plan_.mills.push_back({near, z, y, water, depth, 0, opposite(front)});
            }
        }
    }

    void lots() {
        Rng rng(stream_seed(seed_, "lots"));
        // Big lots first along every road, then smaller ones in what is left.
        for (int size = 0; size < 3; ++size) {
            for (const Road& road : plan_.roads) {
                for (std::size_t i = 6; i + 6 < road.samples.size(); i += 2) {
                    for (const int side : {-1, 1}) {
                        try_lot(road, road.samples[i], side, size, rng);
                    }
                }
            }
        }
        // The market's own rim.
        Road rim;
        rim.width = 0;
        for (int size = 0; size < 3; ++size) {
            for (double angle = 0; angle < 6.283; angle += 0.03) {
                const double c = std::cos(angle), s = std::sin(angle);
                const Point m = plan_.market;
                try_lot(rim, {m.x + c * 28, m.z + s * 24, plan_.height(static_cast<int>(m.x), static_cast<int>(m.z)), s, -c}, 1, size, rng);
            }
        }
    }

    void try_lot(const Road& road, const RoadSample& s, int side, int size, Rng& rng) {
        const double nx = -s.along_z * side;
        const double nz = s.along_x * side;
        // Buildings line up with the grid of blocks, so they take the nearest straight direction.
        const Dir inward = std::abs(nx) > std::abs(nz) ? (nx > 0 ? Dir::east : Dir::west) : (nz > 0 ? Dir::south : Dir::north);
        const int cx = static_cast<int>(s.x + nx * (road.width / 2.0));
        const int cz = static_cast<int>(s.z + nz * (road.width / 2.0));
        const District district = district_at(plan_, cx + dx(inward) * 8, cz + dz(inward) * 8);
        if (district == District::castle) {
            return;
        }
        int width = 0;
        int depth = 0;
        switch (district) {
            case District::nobles:
            case District::cathedral:
                width = size == 0 ? rng.pick(15, 21) : size == 1 ? rng.pick(11, 13) : rng.pick(8, 10);
                depth = size == 0 ? rng.pick(13, 17) : size == 1 ? rng.pick(10, 13) : rng.pick(8, 10);
                break;
            case District::docks:
                width = size == 0 ? rng.pick(13, 17) : size == 1 ? rng.pick(9, 12) : rng.pick(8, 9);
                depth = size == 0 ? rng.pick(15, 20) : size == 1 ? rng.pick(9, 13) : rng.pick(8, 10);
                break;
            case District::slums:
                width = size == 0 ? rng.pick(9, 11) : rng.pick(7, 8);
                depth = size == 0 ? rng.pick(9, 11) : rng.pick(7, 9);
                break;
            default:
                width = size == 0 ? rng.pick(10, 14) : size == 1 ? rng.pick(8, 10) : rng.pick(7, 8);
                depth = size == 0 ? rng.pick(11, 15) : size == 1 ? rng.pick(9, 12) : rng.pick(8, 9);
        }
        for (int gap = 0; gap <= 4; ++gap) {
            const int px = cx + dx(inward) * gap;
            const int pz = cz + dz(inward) * gap;
            Rect r{};
            switch (inward) {
                case Dir::south: r = {px - width / 2, pz, px - width / 2 + width - 1, pz + depth - 1}; break;
                case Dir::north: r = {px - width / 2, pz - depth + 1, px - width / 2 + width - 1, pz}; break;
                case Dir::east: r = {px, pz - width / 2, px + depth - 1, pz - width / 2 + width - 1}; break;
                case Dir::west: r = {px - depth + 1, pz - width / 2, px, pz - width / 2 + width - 1}; break;
            }
            if (fits(r)) {
                claim(r, static_cast<int>(s.height), opposite(inward), district);
                return;
            }
        }
    }

    bool fits(const Rect& r) const {
        double low = 1e9;
        double high = -1e9;
        for (int z = r.z0; z <= r.z1; ++z) {
            for (int x = r.x0; x <= r.x1; ++x) {
                if (!within_walls(x, z) || plan_.use(x, z) != Use::open) {
                    return false;
                }
                low = std::min<double>(low, plan_.height(x, z));
                high = std::max<double>(high, plan_.height(x, z));
            }
        }
        return high - low < 9;
    }

    void claim(const Rect& r, int y, Dir front, District district) {
        for (int z = r.z0; z <= r.z1; ++z) {
            for (int x = r.x0; x <= r.x1; ++x) {
                plan_.use(x, z) = Use::lot;
                plan_.height(x, z) = static_cast<float>(y);
            }
        }
        // Pave the strip between the front wall and the street.
        for (int z = r.z0; z <= r.z1; ++z) {
            for (int x = r.x0; x <= r.x1; ++x) {
                const bool at_front = (front == Dir::north && z == r.z0) || (front == Dir::south && z == r.z1) ||
                                      (front == Dir::west && x == r.x0) || (front == Dir::east && x == r.x1);
                if (!at_front) {
                    continue;
                }
                int reach = 1;
                while (reach <= 7 && Map<int>::inside(x + dx(front) * reach, z + dz(front) * reach) &&
                       plan_.use(x + dx(front) * reach, z + dz(front) * reach) == Use::open) {
                    ++reach;
                }
                const int ex = x + dx(front) * reach;
                const int ez = z + dz(front) * reach;
                if (reach > 7 || !Map<int>::inside(ex, ez) || !is_road(plan_.use(ex, ez))) {
                    continue;
                }
                for (int k = 1; k < reach; ++k) {
                    plan_.use(x + dx(front) * k, z + dz(front) * k) = Use::apron;
                    plan_.height(x + dx(front) * k, z + dz(front) * k) = static_cast<float>(
                        lerp(y, plan_.height(ex, ez), static_cast<double>(k) / reach));
                }
            }
        }
        plan_.lots.push_back({r.x0, r.z0, r.x1, r.z1, y, front, district});
    }

    // std::vector<bool> has no real references, which Map needs.
    struct bool_ {
        bool value = false;
    };

    const Land& land_;
    std::uint64_t seed_;
    CityPlan plan_;
    Map<float> before_river_;
    std::array<double, region_size> north_limit_{};
};

}  // namespace

CityPlan plan_city(const Land& land, std::uint64_t seed) { return Planner(land, seed).run(); }

District district_at(const CityPlan& plan, int x, int z) {
    if (z < 172 && x > 176 && x < 330) {
        return District::castle;
    }
    if (z > 392) {
        return District::docks;
    }
    if (Map<int>::inside(x, z) && plan.wall_distance(x, z) < 13.5f) {
        return District::slums;
    }
    if (x < 108 && z > 300) {
        return District::slums;
    }
    if (x < 205 && z < 312) {
        return District::cathedral;
    }
    if (z < 288 && x < 306) {
        return District::nobles;
    }
    if (x > 290) {
        return District::crafts;
    }
    return District::market;
}
