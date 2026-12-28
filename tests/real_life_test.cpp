// Traffic on the streets of the real map: on the left, in no wall, never two in one place, and nobody stuck for ever.
// Needs the map's tiles, in data/tiles or the folder TILES; without them there is nothing to check.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <print>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/network.hpp"
#include "life/real_roads.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "real/lanes.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

double seconds_since(std::chrono::steady_clock::time_point start) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }

// Whoever drives along a way has its middle on the right, unless all of it goes one way; then the direction must be right.
void lanes_keep_left(const real::Tile& tile, const RoadPlan& plan) {
    const real::StreetPlan streets(tile);
    int checked = 0, wrong = 0;
    for (const RoadPlan::Piece& piece : plan.pieces) {
        const Path& path = piece.lane.path;
        const Pose p = path.at(path.length() / 2);
        double nearest = 1e9;
        bool right = false;
        for (std::size_t w = 0; w < tile.ways.size(); ++w) {
            const real::Way& way = tile.ways[w];
            if (way.kind > real::WayKind::residential) {
                continue;
            }
            for (float s = 0.5F; s < streets.length(w); s += 1) {
                const auto at = streets.place(w, s, 0), next = streets.place(w, s + 0.5F, 0), before = streets.place(w, s - 0.5F, 0);
                const double along = ((next.x - before.x) * p.along_x + (next.z - before.z) * p.along_z) / std::max(1e-6, std::hypot(next.x - before.x, next.z - before.z));
                const double away = std::hypot(at.x - p.at.x, at.z - p.at.z);
                if (away >= nearest || std::abs(along) < 0.98 || std::abs(streets.surface(w, s, 0) - p.at.y) > 2) {
                    continue;
                }
                nearest = away;
                const double to_right = -(at.x - p.at.x) * p.along_z + (at.z - p.at.z) * p.along_x;
                right = way.one_way ? along > 0 : to_right > 0 || way.lanes != way.lanes_back;
            }
        }
        if (nearest < 12) {
            ++checked;
            if (!right && ++wrong <= 5) {
                std::println("    on the wrong side at {:.0f} {:.0f}", p.at.x, p.at.z);
            }
        }
    }
    std::println("  {} pieces of lane beside a way, {} on the wrong side", checked, wrong);
    CHECK(checked > 0 && wrong == 0);
}

// All about a vehicle, for looking into what went wrong.
void tell(const Traffic& traffic, const Network& network, const Vehicle& v) {
    const auto lane = [&](int id) -> const Lane& { return network.lanes()[static_cast<std::size_t>(id)]; };
    const Lane& l = lane(v.lanes.back());
    const Body b = traffic.bodies(v).vehicle;
    std::print("      {} {:.1f} long at {:.1f} {:.1f} {:.1f} heading {:.2f} {:.2f}, speed {:.1f}, waited {:.0f}, may cross {}; {:.1f} along {} {} to {:.1f}", v.id, b.length, b.middle.x, b.middle.y, b.middle.z, b.along_x, b.along_z, v.speed, v.patience, v.may_cross, v.front,
               l.is_turn() ? "turn" : "lane", v.lanes.back(), l.end);
    if (!l.is_turn() && v.next_turn >= 0) {
        const Lane& t = lane(v.next_turn);
        std::print(", then turn {} of junction {} (bend {:.0f}, length {:.0f}, rank {}, signal {}) onto lane {}", v.next_turn, t.junction, t.bend, t.end, t.rank, t.north_south, t.to);
    } else if (l.is_turn()) {
        std::print(" of junction {} onto lane {}", l.junction, l.to);
    }
    if (l.turns.empty() && !l.is_turn()) {
        std::print("; nowhere {}, goes on in {} {}, reached from", l.leads_nowhere, l.hands_to ? l.hands_to->first : 99, l.hands_to ? l.hands_to->second : 99);
        for (const Lane& before : network.lanes()) {
            if (before.is_turn() && before.to == v.lanes.back()) {
                std::print(" lane {} with turns", before.from);
                for (const int t : lane(before.from).turns) {
                    std::print(" {} to {}{} radius {:.1f}", t, lane(t).to, lane(lane(t).to).leads_nowhere ? " (nowhere)" : "", lane(t).radius);
                }
            }
        }
    }
    std::print("; on");
    for (const int id : v.lanes) {
        const Lane& on = lane(id);
        std::print(" {}{}", on.is_turn() ? "turn " : "lane ", id);
        if (on.is_turn()) {
            const Junction& j = network.junctions()[static_cast<std::size_t>(on.junction)];
            std::print(" ({} to {}, junction {}{} beside {})", on.from, on.to, on.junction, j.flows ? " that flows" : "", j.near);
        }
    }
    std::println("");
}

struct Drive {
    int vehicles = 0, touching = 0, in_blocks = 0, stuck = 0, regions_crossed = 0;
    double longest_wait = 0, blocks_driven = 0, longest_step = 0;
    std::uint64_t mark = 0;  // of where everyone was, to compare two runs
};

Drive drive(const Network& network, const std::vector<RegionKey>& regions, const std::map<RegionKey, std::unique_ptr<World>>& worlds, std::uint64_t seed, int wanted, int seconds) {
    const Fleet fleet = make_fleet();
    Traffic traffic(network, fleet, seed);
    Rng rng(seed);
    ThingId id = 1;
    Drive out;
    std::vector<Stretch> all;
    for (const RegionKey& r : regions) {
        all.insert(all.end(), network.stretches(r).begin(), network.stretches(r).end());
    }
    for (int tries = 0; tries < wanted * 20 && static_cast<int>(traffic.vehicles().size()) < wanted; ++tries) {
        const Stretch& s = all[static_cast<std::size_t>(rng.pick(0, static_cast<int>(all.size()) - 1))];
        const auto kind = static_cast<std::size_t>(rng.pick(0, static_cast<int>(fleet.kinds.size()) - 1));
        if (fleet.kinds[kind].uses(network.lanes()[static_cast<std::size_t>(s.lane)].way)) {
            id += traffic.place(s.lane, s.to, static_cast<int>(kind), id) ? 1 : 0;
        }
    }
    out.vehicles = static_cast<int>(traffic.vehicles().size());
    std::map<ThingId, Spot> last;
    for (int step = 0; step < seconds * 10; ++step) {
        traffic.step(step * 0.1, 0.1, {});
        for (std::size_t i = traffic.vehicles().size(); i-- > 0;) {
            const Vehicle& v = traffic.vehicles()[i];
            const Lane& lane = network.lanes()[static_cast<std::size_t>(v.lanes.back())];
            const Spot at = traffic.bodies(v).vehicle.middle;
            const bool leaves = lane.hands_to && !std::ranges::contains(regions, *lane.hands_to);
            if (!lane.is_turn() && lane.turns.empty() && leaves && lane.end - v.front < 3) {
                traffic.remove(i);  // into a region that is not part of this
                continue;
            }
            if (const auto old = last.find(v.id); old != last.end()) {
                const double moved = std::hypot(at.x - old->second.x, at.z - old->second.z);
                out.longest_step = std::max(out.longest_step, moved);
                out.blocks_driven += moved;
                out.regions_crossed += region_of(at.x, at.z) != region_of(old->second.x, old->second.z) ? 1 : 0;
            }
            last[v.id] = at;
            if (v.patience > out.longest_wait) {
                out.longest_wait = v.patience;
                if (v.patience > 239.95 && v.patience < 240.05) {
                    ++out.stuck;
                    std::println("    {} waits at {:.0f} {:.0f} {:.0f}, lane {} of way {}, {:.1f} before its end, next {}, turns {}", fleet.kinds[static_cast<std::size_t>(v.kind)].name, at.x, at.y, at.z, v.lanes.back(), static_cast<int>(lane.way),
                                 lane.end - v.front, v.next_turn, lane.turns.size());
                    for (const Vehicle& other : traffic.vehicles()) {
                        const Spot there = traffic.bodies(other).vehicle.middle;
                        if (std::hypot(there.x - at.x, there.z - at.z) < 50) {
                            tell(traffic, network, other);
                        }
                    }
                }
            }
            const Path& path = lane.path;
            if (const auto world = worlds.find(region_of(at.x, at.z)); world != worlds.end() && step % 5 == 0 && first_block(*world->second, path, v.front, v.front, 0.8)) {
                if (++out.in_blocks <= 3) {
                    const Spot nose = path.at(v.front).at;
                    std::println("    in a block at {:.1f} {:.1f} {:.1f}, {:.2f} of {:.2f} along a {}", nose.x, nose.y, nose.z, v.front, lane.end, lane.is_turn() ? "turn" : "lane");
                }
            }
            out.mark = out.mark * 1099511628211U + static_cast<std::uint64_t>(std::llround(at.x * 1000)) * 31U + static_cast<std::uint64_t>(std::llround(at.z * 1000));
        }
        if (step % 5 == 0) {
            const auto& list = traffic.vehicles();
            for (std::size_t a = 0; a < list.size(); ++a) {
                for (std::size_t b = a + 1; b < list.size(); ++b) {
                    const Body one = traffic.bodies(list[a]).vehicle, two = traffic.bodies(list[b]).vehicle;
                    if (touch(one, two) && ++out.touching <= 6) {
                        std::println("    step {}: {} ({} on {}, {:.1f}) and {} ({} on {}, {:.1f}) touch at {:.0f} {:.0f} {:.0f}", step, list[a].id, fleet.kinds[static_cast<std::size_t>(list[a].kind)].name, list[a].lanes.back(), list[a].front, list[b].id,
                                     fleet.kinds[static_cast<std::size_t>(list[b].kind)].name, list[b].lanes.back(), list[b].front, one.middle.x, one.middle.y, one.middle.z);
                        tell(traffic, network, list[a]);
                        tell(traffic, network, list[b]);
                    }
                }
            }
        }
    }
    return out;
}

// The whole simulation round somebody who walks across the borders of regions, with the finished blocks as the ground.
void live_among(const std::shared_ptr<const RealRoads>& roads, const std::map<RegionKey, std::unique_ptr<World>>& worlds) {
    Limits limits;
    Life life(1, limits, roads);
    Answers answers;
    std::map<ThingId, Spot> things;
    std::size_t most = 0, spawned = 0;
    double longest = 0, slowest = 0;
    int off_the_road = 0;
    for (int step = 0; step < 3000; ++step) {
        const double x = 60 - step * 0.05;  // from one region into the next
        answers.viewers = {{"Walker", {x, 16, -60}, 0, 0}};
        const auto start = std::chrono::steady_clock::now();
        const Orders orders = life.step(answers);
        slowest = std::max(slowest, seconds_since(start));
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            const auto world = worlds.find(region_of(q.x, q.z));
            const auto top = world == worlds.end() ? std::nullopt : surface_near(*world->second, q.x + 0.5, q.y, q.z + 0.5, q.reach);
            answers.grounds.push_back(top ? Ground{GroundKind::ground, static_cast<float>(*top), 0, true, "gray_concrete"} : Ground{});
        }
        for (const ThingId id : orders.remove) {
            CHECK(things.erase(id) == 1);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(things.emplace(m.id, m.at).second);
            answers.models.push_back(true);
            ++spawned;
        }
        for (const SpawnMob& m : orders.mobs) {
            CHECK(things.emplace(m.id, m.at).second);
            answers.mobs.push_back(true);
        }
        for (const Step& s : orders.steps) {
            Spot& before = things.at(s.id);
            longest = std::max(longest, std::hypot(before.x - s.to.x, before.z - s.to.z));
            before = s.to;
            answers.steps.push_back(true);
        }
        CHECK(orders.walks.empty());
        const Traffic& traffic = life.traffic();
        most = std::max(most, traffic.vehicles().size());
        for (const Vehicle& v : traffic.vehicles()) {
            const Spot at = traffic.bodies(v).vehicle.middle;
            const auto world = worlds.find(region_of(at.x, at.z));
            off_the_road += world != worlds.end() && !surface_near(*world->second, at.x, at.y, at.z, 1.6) ? 1 : 0;
        }
        if (step < 200) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));  // regions are planned in the background
        }
    }
    std::println("round a walker: {}; at most {} vehicles, {} came; longest step {:.2f}, slowest step of the simulation {:.0f} ms, {} times off the road", life.summary(), most, spawned, longest, slowest * 1000, off_the_road);
    CHECK(most >= 15 && spawned > most);
    CHECK(longest < 3);
    CHECK(off_the_road == 0);
}

}  // namespace

int main() {
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const auto roads = std::make_shared<const RealRoads>(tiles);
    const std::vector<RegionKey> regions{{0, 0}, {0, -1}, {-1, -1}, {-1, 0}};
    if (!std::ranges::all_of(regions, [&](const RegionKey& r) { return roads->has(r); })) {
        std::println("no true tiles here: nothing was checked");
        return 0;
    }
    std::map<RegionKey, std::unique_ptr<World>> worlds;
    int kept = 0, left_out = 0;
    for (const RegionKey& r : regions) {
        const auto start = std::chrono::steady_clock::now();
        const real::Tile tile = real::load_tile(tiles, r.first, r.second);
        const RoadPlan bare = plan_roads(tile, nullptr);
        const double planned = seconds_since(start);
        const real::Span span = real::span_of(tile);
        auto world = std::make_unique<World>(tile.region_x, tile.region_z, span.bottom, span.top);
        real::build_real_region(*world, tile);
        const RoadPlan plan = plan_roads(tile, world.get());
        std::size_t turns = 0;
        for (const auto& m : plan.meetings) {
            turns += m.turns.size();
        }
        std::println("region {} {}: {} pieces of lane, {} junctions, {} turns; {} left out ({} without looking at blocks); {:.1f} s to plan, {:.1f} s in all", r.first, r.second, plan.pieces.size(), plan.meetings.size(), turns, plan.left_out,
                     bare.left_out, planned, seconds_since(start));
        for (const Spot& at : plan.blocked) {
            std::println("    blocked at {:.0f} {:.1f} {:.0f}", at.x, at.y, at.z);
        }
        CHECK(plan.pieces.size() > 5);
        kept += static_cast<int>(plan.pieces.size() + turns);
        left_out += plan.left_out;
        lanes_keep_left(tile, plan);
        worlds[r] = std::move(world);
    }
    CHECK(left_out < kept / 8);
    Network network(1, roads);
    for (const RegionKey& r : regions) {
        network.add_region(r);
    }
    int seams = 0;
    for (const Junction& j : network.junctions()) {
        seams += j.flows ? 1 : 0;
    }
    std::println("{} places where a road just goes on", seams);
    // No two lanes lie on top of each other, outside the junctions.
    int overlaps = 0;
    const auto& lanes = network.lanes();
    for (std::size_t a = 0; a < lanes.size(); ++a) {
        for (std::size_t b = a + 1; b < lanes.size(); ++b) {
            const auto leads_to = [&](std::size_t from, std::size_t to) { return std::ranges::any_of(lanes[from].turns, [&](int t) { return lanes[static_cast<std::size_t>(t)].to == static_cast<int>(to); }); };
            if (lanes[a].is_turn() || lanes[b].is_turn() || leads_to(a, b) || leads_to(b, a)) {
                continue;
            }
            for (double s = 1; s < lanes[a].end - 1; s += 1) {
                const Spot p = lanes[a].path.at(s).at;
                const auto near = std::ranges::find_if(lanes[b].path.points, [&](const Spot& q) { return std::hypot(p.x - q.x, p.z - q.z) < 2.2 && std::abs(p.y - q.y) < 3; });
                if (near != lanes[b].path.points.end()) {
                    if (++overlaps <= 5) {
                        std::println("    lanes {} and {} lie on each other at {:.0f} {:.1f} {:.0f}", a, b, p.x, p.y, p.z);
                    }
                    break;
                }
            }
        }
    }
    std::println("{} pairs of lanes on top of each other", overlaps);
    for (const std::uint64_t seed : {1, 2, 3, 4, 5, 6}) {
        const auto start = std::chrono::steady_clock::now();
        const Drive one = drive(network, regions, worlds, seed, 150, 600);
        std::println("seed {}: {} vehicles for 600 s drove {:.1f} km, crossed {} borders; longest wait {:.0f} s, {} stuck, longest step {:.2f}; {} times in a block, {} times touching; took {:.1f} s", seed, one.vehicles, one.blocks_driven / 1000, one.regions_crossed,
                     one.longest_wait, one.stuck, one.longest_step, one.in_blocks, one.touching, seconds_since(start));
        CHECK(one.vehicles > 100 && one.regions_crossed > 10);
        CHECK(one.touching == 0);
        CHECK(one.in_blocks == 0);
        CHECK(one.stuck == 0);
        CHECK(one.longest_step < 2.5);
        if (seed == 1) {
            CHECK(drive(network, regions, worlds, seed, 150, 60).mark == drive(network, regions, worlds, seed, 150, 60).mark);
        }
    }
    live_among(roads, worlds);
    std::println("real_life_test passed");
}
