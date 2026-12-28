// Flinders Street Station with rails at different heights: from the gates one walks to every platform without a jump, nobody
// falls from the walk behind the gates, and trains fit under the hall. Without heights of the rails nothing changes.
//   stations_test [TILES]   uses the heights in TILES instead of its own
#include <array>
#include <cmath>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <print>
#include <set>
#include <string_view>

#include "check.hpp"
#include "real/lanes.hpp"
#include "real/landmarks/landmarks.hpp"
#include "real/lines.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "real/station_ways.hpp"

namespace {

using namespace real;

struct Side {
    Tile tile;
    World world;
    StationWays ways;
};

int column(double v) { return static_cast<int>(std::floor(v)); }

class Walk {
public:
    explicit Walk(std::vector<std::unique_ptr<Side>>& sides) : sides_(sides) {}

    World* at(int x, int z) const {
        for (const auto& s : sides_) {
            if (s->world.inside(x, 0, z)) {
                return &s->world;
            }
        }
        return nullptr;
    }
    bool passes(int x, int y, int z) const {
        const World* w = at(x, z);
        const BlockId b = w->get(x, y, z);
        const std::string_view s = w->state(b);
        return b == air || s.contains("sign") || s.contains("button") || s.contains("short_grass") || s.contains("tripwire");
    }
    // Whether one can stand with one's feet at this height, in half blocks.
    bool stands(int x, int z, int feet) const {
        const World* w = at(x, z);
        const int y = feet % 2 == 0 ? feet / 2 - 1 : (feet - 1) / 2;
        if (w == nullptr || !w->inside(x, y, z) || !w->inside(x, y + 2, z) || passes(x, y, z) || !passes(x, y + 1, z) || !passes(x, y + 2, z)) {
            return false;
        }
        const std::string_view s = w->state(w->get(x, y, z));
        const bool low = (s.contains("_slab[") && s.contains("type=bottom")) || (s.contains("_stairs[") && s.contains("half=bottom"));
        const bool narrow = s.contains("iron_bars") || s.contains("pane") || s.contains("fence") || s.contains("_wall[") || s.contains("chain") || s.contains("lantern");
        return !narrow && low == (feet % 2 != 0);
    }
    std::optional<int> step(int x, int z, int feet) const {
        for (int f = feet + 1; f >= feet - 2; --f) {
            if (stands(x, z, f)) {
                return f;
            }
        }
        return std::nullopt;
    }
    void from(int x, int z, int feet) {
        std::deque<std::array<int, 3>> next;
        const auto go = [&](int px, int pz, int f) {
            if (seen_.insert({px, pz, f}).second) {
                next.push_back({px, pz, f});
            }
        };
        if (stands(x, z, feet)) {
            go(x, z, feet);
        }
        while (!next.empty()) {
            const auto [px, pz, f] = next.front();
            next.pop_front();
            for (const Dir d : all_dirs) {
                const int nx = px + dx(d), nz = pz + dz(d);
                if (at(nx, nz) == nullptr) {
                    continue;
                }
                if (const auto g = step(nx, nz, f)) {
                    go(nx, nz, *g);
                } else if (built::behind_walk(px, pz) <= 0 && built::in_flinders_hall_or_walk(px, pz) && below(px, pz) && f <= 2 * kHallFloor + 4) {
                    // Behind the gates the way ends at a wall or a railing, never at an edge.
                    if (passes(nx, (f + 1) / 2, nz) && passes(nx, (f + 1) / 2 + 1, nz) && ++falls <= 8) {
                        std::println("  an edge at {} {} {} towards {} {}", px, f / 2.0, pz, nx, nz);
                    }
                }
            }
        }
    }
    bool reached(Metres p, double feet, int around = 0) const {
        const int f = static_cast<int>(std::lround(2 * feet));
        for (int a = -around; a <= around; ++a) {
            for (int b = -around; b <= around; ++b) {
                for (int up = -1; up <= 1; ++up) {
                    if (seen_.contains({column(p.x) + a, column(p.z) + b, f + up})) {
                        return true;
                    }
                }
            }
        }
        return false;
    }
    std::size_t size() const { return seen_.size(); }
    int falls = 0;

private:
    bool below(int x, int z) const { return below_flinders_hall(sides_.front()->tile, x, z); }
    std::vector<std::unique_ptr<Side>>& sides_;
    std::set<std::array<int, 3>> seen_;
};

// `surface`: what the wheels run on, the same everywhere; none: as the tile has it.
bool station(const std::filesystem::path& tiles, std::optional<double> surface, bool trains_fit) {
    std::vector<std::unique_ptr<Side>> sides;
    for (const int rx : {-1, 0}) {
        Tile tile = load_tile(tiles, rx, 0);
        for (Way& w : tile.ways) {
            if (surface && w.kind == WayKind::train) {
                w.rail_height.assign(w.points.size(), static_cast<float>(*surface - 1));
            }
        }
        const Span span = span_of(tile);
        auto side = std::make_unique<Side>(Side{std::move(tile), World(rx, 0, span.bottom, span.top), {}});
        build_real_region(side->world, side->tile, load_lines(tiles, rx, 0));
        side->ways = flinders_ways(side->tile);
        sides.push_back(std::move(side));
    }
    Walk walk(sides);
    std::size_t gates = 0, stairs = 0, points = 0, lost = 0, edges = 0;
    const auto here = [&](const Side& s, Metres p) { return s.world.inside(column(p.x), 0, column(p.z)); };
    for (const auto& s : sides) {
        for (const auto& g : s->ways.gates) {
            if (here(*s, g.at)) {
                ++gates;
                walk.from(column(g.at.x), column(g.at.z), static_cast<int>(std::lround(2 * g.feet)));
            }
        }
    }
    for (const auto& s : sides) {
        for (const auto& t : s->ways.stairs) {
            for (const auto& [at, feet] : {std::pair{t.head, t.head_feet}, std::pair{t.foot, t.foot_feet}}) {
                if (here(*s, at)) {
                    ++stairs;
                    if (!walk.reached(at, feet, 1)) {
                        ++lost;
                        std::println("  platform {}: {:.0f} {:.1f} {:.0f} cannot be reached", t.platform, at.x, feet, at.z);
                    }
                }
            }
        }
        for (const auto& e : s->ways.edges) {
            ++edges;
            for (std::size_t i = 0; i < e.points.size(); ++i) {
                if (here(*s, e.points[i])) {
                    ++points;
                    if (!walk.reached(e.points[i], e.feet[i], 1)) {
                        if (++lost < 12) {
                            std::println("  beside track {}: {:.0f} {:.1f} {:.0f} cannot be reached", e.track, e.points[i].x, e.feet[i], e.points[i].z);
                        }
                    }
                }
            }
        }
    }
    double least = 100;
    long under = 0, tight = 0;
    for (const auto& s : sides) {
        const StreetPlan plan(s->tile);
        for (std::size_t w = 0; w < s->tile.ways.size(); ++w) {
            if (s->tile.ways[w].kind != WayKind::train) {
                continue;
            }
            for (float a = 0; a <= plan.length(w); a += 1) {
                for (const float off : {-1.5F, 0.F, 1.5F}) {
                    const Metres p = plan.place(w, a, off);
                    const int x = column(p.x), z = column(p.z);
                    if (!s->world.inside(x, 0, z) || !below_flinders_hall(s->tile, x, z)) {
                        continue;
                    }
                    const double rail = plan.surface(w, a, 0);
                    int y = column(rail - 0.01) + 1;
                    while (y < kHallFloor + 4 && (walk.passes(x, y, z) || s->world.state(s->world.get(x, y, z)).contains("chain") || s->world.state(s->world.get(x, y, z)).contains("iron_bars"))) {
                        ++y;
                    }
                    ++under;
                    least = std::min(least, y - rail);
                    if (y - rail < kUnderHall && ++tight <= 5 && trains_fit) {
                        std::println("  {:.1f} free at {} {} {}: {}", y - rail, x, y, z, s->world.state(s->world.get(x, y, z)));
                    }
                }
            }
        }
    }
    std::println("rails at {}: {} gates, {} ends of stairs, {} edges with {} places, {} out of reach, {} drops; {} columns walked; {} places under the hall, {} with less than {} free, least {:.1f}", surface ? std::format("{:.1f}", *surface) : "their own height", gates, stairs, edges, points, lost, walk.falls,
                 walk.size(), under, tight, kUnderHall, least);
    CHECK(gates >= 20 && stairs >= 10 && points >= 100 && under > 50);
    return lost == 0 && walk.falls == 0 && (!trains_fit || tight == 0);
}

}  // namespace

int main(int count, char** words) {
    const std::filesystem::path tiles = count > 1 ? std::filesystem::path(words[1]) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    if (!has_tile(tiles, -1, 0) || !has_tile(tiles, 0, 0)) {
        std::println("skipped: no tiles");
        return 77;
    }
    const Tile tile = load_tile(tiles, -1, 0);
    const bool made = std::ranges::any_of(tile.ways, [](const Way& w) { return !w.rail_height.empty(); });
    if (made) {
        CHECK(station(tiles, std::nullopt, true));
    } else {
        const StationWays none = flinders_ways(tile);
        CHECK(none.gates.empty() && none.stairs.empty() && none.edges.empty() && !built::PlatformFloors(tile).any());
    }
    if (count == 1) {
        const bool high = station(tiles, 5.5, false);  // far too high for the hall; the platforms follow all the same
        const bool low = station(tiles, 2.5, true), lowest = station(tiles, 2.0, true);
        CHECK(high && low && lowest);
    }
    std::println("stations_test passed");
    return 0;
}
