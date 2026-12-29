// Is there a tram in sight on the streets that have them? People stand along the real streets of the middle of Melbourne and
// look round every second. Needs the map's tiles.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "real/tile.hpp"

namespace {

struct Street {
    std::string name;
    double fewest;  // share of looks with at least one tram within 128 blocks
};

constexpr double kInSight = 128;
constexpr int kMostBlocked = 6;  // so many there are now; to be lowered as the world gets better

// Places along the street where its tracks lie, some 130 blocks apart.
std::vector<Spot> places_along(const std::string& street, const std::vector<real::Tile>& tiles, const Network& network) {
    std::vector<Spot> out;
    for (const real::Tile& tile : tiles) {
        for (const real::Way& way : tile.ways) {
            if (way.name != street || way.kind == real::WayKind::tram) {
                continue;
            }
            for (const auto& p : way.points) {
                const RegionKey region = region_of(p.x, p.z);
                const bool on_track = network.has(region) && std::ranges::any_of(network.stretches(region), [&](const Stretch& s) {
                    return network.lanes()[static_cast<std::size_t>(s.lane)].way == Way::tram && std::hypot(s.middle.x - p.x, s.middle.z - p.z) < 14;
                });
                if (on_track && std::ranges::none_of(out, [&](const Spot& o) { return std::hypot(o.x - p.x, o.z - p.z) < 130; })) {
                    out.push_back({p.x, 14, p.z});
                }
            }
        }
    }
    return out;
}

// Is there a track at this place on which a tram can come? If something of the built world stands in it, all of that track
// is closed, and so is every track that leads only there. Only the world can mend that.
bool a_tram_can_come(const Spot& at, const Network& network) {
    return std::ranges::any_of(network.stretches(region_of(at.x, at.z)), [&](const Stretch& s) {
        const Lane& l = network.lanes()[static_cast<std::size_t>(s.lane)];
        return l.way == Way::tram && !l.closed && !l.leads_nowhere && std::hypot(s.middle.x - at.x, s.middle.z - at.z) < 14;
    });
}

Answers answers_to(const Orders& orders) {
    Answers answers;
    for (const GroundQuestion& q : orders.questions) {
        answers.grounds.push_back(Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"});
    }
    answers.models.assign(orders.models.size(), true);
    answers.mobs.assign(orders.mobs.size(), true);
    answers.steps.assign(orders.steps.size(), true);
    return answers;
}

}  // namespace

int main() {
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const std::vector<RegionKey> regions{{0, 0}, {0, -1}, {-1, -1}, {-1, 0}};
    const auto roads = std::make_shared<const RealRoads>(tiles);
    if (!std::ranges::all_of(regions, [&](const RegionKey& r) { return roads->has(r); })) {
        constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return kSkipped;
    }
    std::vector<real::Tile> maps;
    for (const RegionKey& r : regions) {
        maps.push_back(real::load_tile(tiles, r.first, r.second));
    }
    Limits few_people;
    few_people.crowding = 10;  // they are not what this is about
    Life life(1, few_people, roads);
    Answers answers;
    const auto step_at = [&](const Spot& at, const std::string& name) {
        answers.viewers = {{name, at, 0, 0}};
        const Orders orders = life.step(answers);
        answers = answers_to(orders);
    };
    for (int waited = 0; !std::ranges::all_of(regions, [&](const RegionKey& r) { return life.network().has(r); }); ++waited) {
        CHECK(waited < 6000);
        step_at({waited % 2 == 0 ? 40.0 : -40.0, 14, waited / 2 % 2 == 0 ? 40.0 : -40.0}, "Waiting");
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    int bunched = 0, trams_seen = 0, blocked = 0;
    bool enough = true;
    for (const Street& street : std::vector<Street>{{"Swanston Street", 0.85}, {"St Kilda Road", 0.8}, {"Flinders Street", 0.75}, {"Collins Street", 0.75}, {"Bourke Street", 0.75}, {"Elizabeth Street", 0.7}}) {
        const std::vector<Spot> places = places_along(street.name, maps, life.network());
        int looks = 0, with = 0, all = 0;
        double worst = 1;
        for (std::size_t n = 0; n < places.size(); ++n) {
            int here = 0, with_here = 0;
            // A track that goes on into a region nobody has planned yet is not used, so wait for the neighbours.
            const auto neighbours_known = [&] {
                for (const double ox : {-200, 0, 200}) {
                    for (const double oz : {-200, 0, 200}) {
                        const RegionKey r = region_of(places[n].x + ox, places[n].z + oz);
                        if (roads->has(r) && !life.network().has(r)) {
                            return false;
                        }
                    }
                }
                return true;
            };
            for (int waited = 0; !neighbours_known(); ++waited) {
                CHECK(waited < 6000);
                step_at(places[n], street.name + std::to_string(n));
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (!a_tram_can_come(places[n], life.network())) {
                ++blocked;
                std::println("    the tracks are blocked at {:.0f} {:.0f} on {}", places[n].x, places[n].z, street.name);
                continue;
            }
            // Half a minute until the street has filled, then four minutes of looking.
            for (int step = 0; step < 2700; ++step) {
                step_at(places[n], street.name + std::to_string(n));
                if (step < 300 || step % 10 != 0) {
                    continue;
                }
                const int trams = life.trams_near(places[n], kInSight);
                ++here;
                with_here += trams > 0 ? 1 : 0;
                all += trams;
                // One right behind another?
                std::vector<Body> bodies;
                for (const Vehicle& v : life.traffic().vehicles()) {
                    if (life.network().lanes()[static_cast<std::size_t>(v.lanes.back())].way == Way::tram) {
                        bodies.push_back(life.traffic().bodies(v).vehicle);
                    }
                }
                for (const Body& a : bodies) {
                    ++trams_seen;
                    bunched += std::ranges::any_of(bodies, [&](const Body& b) {
                        const double dx = b.middle.x - a.middle.x, dz = b.middle.z - a.middle.z, ahead = dx * a.along_x + dz * a.along_z;
                        return ahead > 1 && ahead < 50 && std::abs(dz * a.along_x - dx * a.along_z) < 5 && a.along_x * b.along_x + a.along_z * b.along_z > 0.7;
                    }) ? 1 : 0;
                }
            }
            if (with_here * 2 < here) {
                std::println("    seldom one at {:.0f} {:.0f}: {:.0f}%", places[n].x, places[n].z, 100.0 * with_here / here);
            }
            looks += here;
            with += with_here;
            worst = std::min(worst, static_cast<double>(with_here) / here);
        }
        const double share = looks == 0 ? 0 : static_cast<double>(with) / looks;
        std::println("{}: {} places; a tram within 128 blocks at {:.0f}% of the looks, {:.0f}% at the worst place, {:.1f} on average", street.name, places.size(), share * 100, worst * 100, looks == 0 ? 0 : static_cast<double>(all) / looks);
        enough = enough && share >= street.fewest;
    }
    std::println("{} looks at trams, {:.1f}% of them with another less than 50 blocks ahead", trams_seen, 100.0 * bunched / std::max(1, trams_seen));
    std::println("{} places whose tracks are blocked", blocked);
    CHECK(enough);
    CHECK(blocked <= kMostBlocked);
    CHECK(bunched * 10 < trams_seen);
    std::println("tram_life_test passed");
}
