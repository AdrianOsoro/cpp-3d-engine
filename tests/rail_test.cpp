// Railways: gentle lines that both sides of a border agree on, stations and an underground that people can walk through,
// and dry tunnels.
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <print>

#include "check.hpp"
#include "country/halt.hpp"
#include "country/region.hpp"
#include "country/sites.hpp"
#include "country/terminus.hpp"
#include "country/trackside.hpp"
#include "metro/subway.hpp"
#include "validate/validate.hpp"

namespace {

constexpr int kReach = 4;

bool same(const Terminus& a, const Terminus& b) {
    return a.x == b.x && a.z == b.z && a.ahead == b.ahead && a.street == b.street && a.look == b.look && a.seed == b.seed && a.depth() == b.depth() && a.covered_from() == b.covered_from();
}

void lines_hold(std::uint64_t seed) {
    const Atlas atlas(seed), other(seed);
    int lines = 0, stations = 0, crossings = 0;
    double steepest = 0, tightest = 1e9;
    for (int z = kReach; z >= -kReach; --z) {
        for (int x = kReach; x >= -kReach; --x) {
            for (const auto& road : atlas.roads(x, z)) {
                if (road->kind != RoadKind::rail) {
                    continue;
                }
                ++lines;
                const auto& points = road->points;
                for (std::size_t i = 1; i < points.size(); ++i) {
                    steepest = std::max(steepest, std::abs(points[i].height - points[i - 1].height) / std::hypot(points[i].x - points[i - 1].x, points[i].z - points[i - 1].z));
                }
                constexpr std::size_t kChord = 12;
                for (std::size_t i = kChord; i < points.size(); ++i) {
                    const RoadPoint &p = points[i - kChord], &q = points[i];
                    const double turn = std::acos(std::clamp(p.along_x * q.along_x + p.along_z * q.along_z, -1.0, 1.0));
                    if (turn > 1e-6) {
                        tightest = std::min(tightest, (q.travelled - p.travelled) / turn);
                    }
                }
                for (const auto& paved : atlas.roads(x, z)) {
                    if (paved->kind == RoadKind::paved) {
                        crossings += static_cast<int>(level_crossings(*road, *paved).size());
                    }
                }
            }
            for (const Terminus& t : termini_near(atlas, x, z)) {
                ++stations;
                // Every region it reaches builds the same one, whichever is asked first.
                int agreeing = 0;
                for (int nz = z - 1; nz <= z + 1; ++nz) {
                    for (int nx = x - 1; nx <= x + 1; ++nx) {
                        agreeing += static_cast<int>(std::ranges::count_if(termini_near(other, nx, nz), [&](const Terminus& o) { return same(o, t); }));
                    }
                }
                CHECK(agreeing >= 1);
                int free = 0;
                for (const StationTrack& track : t.tracks()) {
                    free += track.stands ? 0 : 1;
                    CHECK(track.at(kBuffers) == track.beside);
                    CHECK(std::abs(std::abs(track.at(kThroatEnd)) - kMainTrack) < 1e-9);
                }
                CHECK(free == 2);
                CHECK(std::abs(t.depth()) <= 13);
                for (int u = kBuffers; u <= kPlatformEnd; ++u) {
                    CHECK(t.track(u) == t.track(kBuffers));
                }
            }
        }
    }
    std::println("seed {}: {} lines seen, {} stations, {} level crossings, steepest {:.3f}, tightest curve {:.0f}", seed, lines, stations, crossings, steepest, tightest);
    CHECK(lines > 0 && stations > 0 && crossings > 0);
    CHECK(steepest <= 0.0551);
    CHECK(tightest > 120);
}

struct Region {
    std::unique_ptr<World> world;
    std::unique_ptr<Walker> walker;
};
Region make(const Atlas& atlas, int x, int z, int seed) {
    Region made{std::make_unique<World>(x, z), nullptr};
    generate_region(*made.world, atlas, static_cast<std::uint64_t>(seed));
    made.walker = std::make_unique<Walker>(*made.world);
    return made;
}

// How many of the platforms' columns between two distances can be walked to.
int platform_reached(const Region& region, const Terminus& t, int u0, int u1, int v) {
    int reached = 0;
    const Dir right = turn(t.ahead, 1);
    for (int u = u0; u <= u1; ++u) {
        const int x = t.x + dx(t.ahead) * u + dx(right) * v, z = t.z + dz(t.ahead) * u + dz(right) * v;
        if (region.world->inside(x, sea_level, z) && region.walker->reached(x, t.street + t.depth() + kTrainFloor + 1, z)) {
            ++reached;
        }
    }
    return reached;
}

}  // namespace

int main() {
    for (const std::uint64_t seed : {1, 2, 3}) {
        lines_hold(seed);
    }
    constexpr int kSeed = 1;
    const Atlas atlas(kSeed);

    // The next city from where players start.
    {
        const Region city = make(atlas, 2, 0, kSeed);
        const auto termini = termini_near(atlas, 2, 0);
        CHECK(!termini.empty());
        std::optional<Terminus> home;
        for (const Terminus& t : termini) {
            if (city.world->inside(t.x, t.street, t.z)) {
                home = t;
            }
        }
        CHECK(home.has_value());
        city.walker->explore_from(home->x, home->street + 1, home->z);
        for (const Terminus& t : termini) {
            if (!city.world->inside(t.x, t.street, t.z)) {
                continue;
            }
            for (const int v : {-20, -10, 10, 20}) {
                const int reached = platform_reached(city, t, kBuffers, kStationInCity - 1, v);
                std::println("station {} {}: platform {} reached at {} places", t.x, t.z, v, reached);
                CHECK(reached >= 8);
            }
        }
        const CitySite site = *atlas.city(2, 0);
        const auto& states = city.world->palette().states();
        for (const metro::SubwayLine& line : metro::subway_lines(site)) {
            const Dir right = turn(line.heading, 1);
            for (const int stop : line.stops) {
                int reached = 0;
                for (int u = stop - 20; u <= stop + 20; ++u) {
                    for (const int v : {-9, 9}) {
                        const int x = static_cast<int>(std::floor(line.x)) + dx(line.heading) * u + dx(right) * v, z = static_cast<int>(std::floor(line.z)) + dz(line.heading) * u + dz(right) * v;
                        reached += city.world->inside(x, line.track, z) && city.walker->reached(x, line.track + kTrainFloor + 1, z) ? 1 : 0;
                    }
                }
                std::println("underground, stop at {}: {} places reached", stop, reached);
                CHECK(reached > 30);
            }
            for (int u = line.from; u <= line.to; ++u) {
                for (int v = -5; v <= 5; ++v) {
                    for (int h = 1; h <= 7; ++h) {
                        const int x = static_cast<int>(std::floor(line.x)) + dx(line.heading) * u + dx(right) * v, z = static_cast<int>(std::floor(line.z)) + dz(line.heading) * u + dz(right) * v;
                        const std::string& name = states[city.world->get(x, line.track + h, z)];
                        CHECK(!name.starts_with("minecraft:water") && !name.starts_with("water") && !name.contains("lava"));
                    }
                }
            }
        }
    }
    // The capital's own station, out in the country, and all of its platforms and a train.
    {
        const Region country = make(atlas, 1, 0, kSeed);
        bool found = false;
        for (const Terminus& t : termini_near(atlas, 1, 0)) {
            if (t.look != Character::old_town) {
                continue;
            }
            found = true;
            country.walker->explore_from(t.x, t.street + 1, t.z);
            for (const int v : {-20, -10, 10, 20}) {
                const int reached = platform_reached(country, t, kBuffers, kPlatformEnd, v);
                std::println("capital station: platform {} reached at {} places", v, reached);
                CHECK(reached >= 40);
            }
            for (const StationTrack& track : t.tracks()) {
                if (track.stands) {
                    const int inside = platform_reached(country, t, kBuffers + 2, kPlatformEnd, static_cast<int>(track.beside));
                    std::println("train at {}: {} places reached inside", track.beside, inside);
                    CHECK(inside > 20);
                }
            }
            const CapitalGate gate = atlas.capital_gate(true);
            // The lane between the two rows of its car park.
            bool parking = false;
            for (int off = -4; off <= 4; ++off) {
                parking = parking || country.walker->reached(region_size + 55, static_cast<int>(gate.height) + 1, static_cast<int>(gate.z) + 25 + off);
            }
            std::println("the capital's car park can be reached from it: {}", parking);
            CHECK(parking);
        }
        CHECK(found);
    }
    // Two country halts and a goods yard, from the road.
    int halts = 0, yards = 0;
    for (int z = -kReach; z <= kReach && (halts < 2 || yards < 1); ++z) {
        for (int x = -kReach; x <= kReach && (halts < 2 || yards < 1); ++x) {
            const auto halt = halt_in(atlas, x, z);
            const auto sites = sites_in(atlas, x, z);
            const auto yard = std::ranges::find(sites, SiteKind::rail_yard, &Site::kind);
            if ((!halt || halts >= 2) && (yard == sites.end() || yards >= 1)) {
                continue;
            }
            const Region region = make(atlas, x, z, kSeed);
            if (halt) {
                ++halts;
                const auto& points = halt->rails->points;
                const auto at = [&](double travelled) { return *std::ranges::min_element(points, {}, [&](const RoadPoint& p) { return std::abs(p.travelled - travelled); }); };
                const RoadPoint start = at(halt->crossing);
                region.walker->explore_from(static_cast<int>(std::floor(start.x)), static_cast<int>(std::floor(start.height)) + 1, static_cast<int>(std::floor(start.z)));
                int left = 0, right = 0;
                for (double t = halt->begin + 1; t < halt->end - 1; ++t) {
                    const RoadPoint p = at(t);
                    for (const double side : {-9.0, 9.0}) {
                        const int px = static_cast<int>(std::floor(p.x - p.along_z * side)), pz = static_cast<int>(std::floor(p.z + p.along_x * side));
                        (side < 0 ? left : right) += region.walker->reached(px, static_cast<int>(std::floor(p.height)) + kTrainFloor + 1, pz) ? 1 : 0;
                    }
                }
                std::println("halt in {},{} by {:.0f} {:.0f}: {} and {} places reached on its platforms", x, z, start.x, start.z, left, right);
                CHECK(left > 30 && right > 30);
            }
            if (yard != sites.end()) {
                ++yards;
                std::println("yard in {},{} at {} {} to {} {}, height {}", x, z, yard->x0, yard->z0, yard->x1, yard->z1, yard->ground);
                // In at the gate, and from there nearly everywhere.
                const int gx = yard->front == Dir::west ? yard->x0 : yard->front == Dir::east ? yard->x1 : (yard->x0 + yard->x1) / 2;
                const int gz = yard->front == Dir::north ? yard->z0 : yard->front == Dir::south ? yard->z1 : (yard->z0 + yard->z1) / 2;
                region.walker->explore_from(gx, yard->ground + 1, gz);
                int open = 0, upstairs = 0;
                for (int pz = yard->z0; pz <= yard->z1; ++pz) {
                    for (int px = yard->x0; px <= yard->x1; ++px) {
                        open += region.walker->reached(px, yard->ground + 1, pz) ? 1 : 0;
                        upstairs += region.walker->reached(px, yard->ground + 5, pz) ? 1 : 0;
                    }
                }
                std::println("yard: {} places on the ground, {} up in the signal box and on stairs", open, upstairs);
                CHECK(open > yard->width() * yard->depth() / 2 && upstairs > 15);
            }
        }
    }
    CHECK(halts >= 1 && yards >= 1);
}
