// Traffic on the streets of the real map: on the left, in no wall, never two in one place, and nobody stuck for ever.
// People stay on the footpaths and cross where one may. Without arguments it checks a small map made by hand; with
// "tiles" the four regions round Flinders Street Station, from data/tiles or the folder TILES. Without those it says that it
// was skipped.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <set>
#include <string_view>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/network.hpp"
#include "life/real_roads.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

namespace {

// What covers the ground of a region.
struct Covered {
    explicit Covered(const real::Tile& of) : tile(of), survey(real::survey(tile)), ground(real::shape_ground(survey)) {}
    real::Tile tile;
    real::Survey survey;
    real::Ground ground;
};

double seconds_since(std::chrono::steady_clock::time_point start) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }

// Whoever drives along a way has its middle on the right, unless all of it goes one way; then the direction must be right.
void lanes_keep_left(const real::Tile& tile, const RoadPlan& plan) {
    const real::StreetPlan streets(tile);
    int checked = 0, wrong = 0;
    for (const RoadPlan::Piece& piece : plan.pieces) {
        if (piece.lane.way == Way::tram) {
            continue;  // the map draws each track where it lies
        }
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
    int trams = 0, stops = 0, turned = 0;
    double tram_blocks = 0;
    int vehicles = 0, touching = 0, in_blocks = 0, stuck = 0, regions_crossed = 0;
    double longest_wait = 0, blocks_driven = 0, longest_step = 0;
    std::uint64_t mark = 0;  // of where everyone was, to compare two runs
};

Drive drive(const Network& network, const std::vector<RegionKey>& regions, const std::map<RegionKey, std::unique_ptr<World>>& worlds, std::uint64_t seed, int wanted, int trams, int seconds) {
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
    const auto is_tram = [&](const Vehicle& v) { return network.lanes()[static_cast<std::size_t>(v.lanes.back())].way == Way::tram; };
    std::vector<Stretch> tracks;
    std::ranges::copy_if(all, std::back_inserter(tracks), [&](const Stretch& s) { return network.lanes()[static_cast<std::size_t>(s.lane)].way == Way::tram; });
    for (int tries = 0; tries < trams * 30 && out.trams < trams && !tracks.empty(); ++tries) {
        const Stretch& s = tracks[static_cast<std::size_t>(rng.pick(0, static_cast<int>(tracks.size()) - 1))];
        const auto kind = std::ranges::find(fleet.kinds, tries % 5 == 0 ? "old tram" : "tram", &VehicleKind::name) - fleet.kinds.begin();
        const bool came = traffic.place(s.lane, s.to, static_cast<int>(kind), id).has_value();
        out.trams += came ? 1 : 0;
        id += came ? 2 : 0;
    }
    out.vehicles = static_cast<int>(traffic.vehicles().size());
    std::map<ThingId, Spot> last;
    std::map<ThingId, bool> backwards;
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
                const bool turns = v.backwards != backwards[v.id];
                backwards[v.id] = v.backwards;
                out.turned += turns ? 1 : 0;
                const double moved = turns ? 0 : std::hypot(at.x - old->second.x, at.z - old->second.z);
                out.longest_step = std::max(out.longest_step, moved);
                out.blocks_driven += moved;
                out.tram_blocks += is_tram(v) ? moved : 0;
                out.regions_crossed += region_of(at.x, at.z) != region_of(old->second.x, old->second.z) ? 1 : 0;
            }
            last[v.id] = at;
            out.stops += is_tram(v) && v.stood > 0 && v.stood < 0.15 ? 1 : 0;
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
                    const Bodies its = traffic.bodies(list[a]), others = traffic.bodies(list[b]);
                    const Body &one = its.vehicle, &two = others.vehicle;
                    if (std::hypot(one.middle.x - two.middle.x, one.middle.z - two.middle.z) > 60) {
                        continue;
                    }
                    const bool hit = touch(one, two) || (its.trailer && touch(*its.trailer, two)) || (others.trailer && touch(one, *others.trailer)) || (its.trailer && others.trailer && touch(*its.trailer, *others.trailer));
                    if (hit && ++out.touching <= 6) {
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

// The longest vehicles drive past each other everywhere: a coach goes through every turn while others wait at the stop
// lines beside it. Which vehicles meet where in the drives above is luck; this looks at all places.
void coaches_pass_those_who_wait(const Network& network) {
    const Fleet fleet = make_fleet();
    const VehicleKind& coach = *std::ranges::find(fleet.kinds, "coach", &VehicleKind::name);
    const auto& lanes = network.lanes();
    // A place so far behind the front, which has come `along` a turn, or a lane if there is no turn.
    const auto body = [&](const Lane& before, const Lane* turn, double along) {
        const auto at = [&](double back) {
            const double s = along - back;
            return turn != nullptr && s >= 0 ? turn->path.at(s).at : before.path.at(turn != nullptr ? before.end + s : s).at;
        };
        const double overhang = (coach.length - coach.wheelbase) / 2;
        const Spot front = at(overhang), rear = at(overhang + coach.wheelbase);
        const double base = std::hypot(front.x - rear.x, front.z - rear.z);
        return Body{{(front.x + rear.x) / 2, (front.y + rear.y) / 2, (front.z + rear.z) / 2}, (front.x - rear.x) / base, (front.z - rear.z) / base, 0, coach.length, coach.width};
    };
    int looked = 0, touching = 0;
    for (const Junction& j : network.junctions()) {
        std::set<int> arriving;
        for (const int t : j.turns) {
            arriving.insert(lanes[static_cast<std::size_t>(t)].from);
        }
        for (const int t : j.turns) {
            const Lane& turn = lanes[static_cast<std::size_t>(t)];
            const Lane& before = lanes[static_cast<std::size_t>(turn.from)];
            if (turn.way == Way::tram || before.end < coach.length + 1 || turn.radius < coach.wheelbase * 1.5) {
                continue;  // no coach drives there
            }
            for (const int other : arriving) {
                const Lane& beside = lanes[static_cast<std::size_t>(other)];
                if (other == turn.from || beside.end < coach.length + 1) {
                    continue;
                }
                const Body waits = body(beside, nullptr, beside.end - 0.2);
                ++looked;
                for (double s = 0; s < turn.end; s += 0.5) {
                    if (const Body drives = body(before, &turn, s); touch(drives, waits)) {
                        if (++touching <= 12) {
                            std::println("    a coach {:.1f} along turn {} of lane {} touches one that waits on lane {} at {:.0f} {:.0f}; headings {:.2f} {:.2f} and {:.2f} {:.2f}, middles {:.1f} apart, turn {:.0f} long of radius {:.0f}, bend {:.0f}", s, t, turn.from, other, waits.middle.x, waits.middle.z,
                                         drives.along_x, drives.along_z, waits.along_x, waits.along_z, std::hypot(drives.middle.x - waits.middle.x, drives.middle.z - waits.middle.z), turn.end, turn.radius, turn.bend);
                        }
                        break;
                    }
                }
            }
        }
    }
    std::println("a coach passes others that wait at {} places and touches {}", looked, touching);
    CHECK(looked > 0 && touching == 0);
}

// Two trams that come towards each other have room everywhere.
void trams_pass_each_other(const Network& network) {
    constexpr double kTram = 2.54;
    const auto& lanes = network.lanes();
    int looked = 0, narrow = 0;
    for (const Lane& a : lanes) {
        for (const Lane& b : lanes) {
            if (a.way != Way::tram || b.way != Way::tram || a.is_turn() || b.is_turn() || &a >= &b || a.turns_back == static_cast<int>(&b - lanes.data()) || b.turns_back == static_cast<int>(&a - lanes.data())) {
                continue;
            }
            for (std::size_t i = 0; i < a.path.points.size(); ++i) {
                const Pose p = a.path.at(a.path.travelled[i]);
                for (std::size_t k = 0; k < b.path.points.size(); ++k) {
                    const Pose q = b.path.at(b.path.travelled[k]);
                    const double dx = q.at.x - p.at.x, dz = q.at.z - p.at.z;
                    if (std::hypot(dx, dz) > 3.5 || p.along_x * q.along_x + p.along_z * q.along_z > -0.9) {
                        continue;
                    }
                    ++looked;
                    if (std::abs(dx * p.along_z - dz * p.along_x) < kTram + 0.05 && std::abs(dx * p.along_x + dz * p.along_z) < 1 && ++narrow <= 5) {
                        std::println("    tracks {:.2f} apart at {:.0f} {:.0f}", std::abs(dx * p.along_z - dz * p.along_x), p.at.x, p.at.z);
                    }
                }
            }
        }
    }
    std::println("{} looks at tracks side by side, {} too close for two trams", looked, narrow);
    CHECK(narrow == 0);
}

// The whole simulation round somebody who walks across the borders of regions, with the finished blocks as the ground.
void live_among(const std::shared_ptr<const RealRoads>& roads, const std::map<RegionKey, std::unique_ptr<World>>& worlds, const std::map<RegionKey, std::unique_ptr<Covered>>& covers, const Spot& from, std::size_t fewest_vehicles, std::size_t fewest_people) {
    Limits limits;
    Life life(1, limits, roads);
    Answers answers;
    std::map<ThingId, Spot> things;
    std::size_t most = 0, spawned = 0, most_people = 0, most_idlers = 0, dogs = 0;
    double longest = 0, slowest = 0;
    int off_the_road = 0, on_the_road = 0, in_walls = 0, run_over = 0, brushed = 0, looked = 0;
    std::set<ThingId> crossed, over_a_border;
    std::map<ThingId, RegionKey> home;
    bool ready = false;
    for (int step = 0, waited = 0; step < 3000;) {
        const double x = from.x - step * 0.05;  // from one region into the next
        answers.viewers = {{"Walker", {x, from.y, from.z}, 0, 0}};
        const auto start = std::chrono::steady_clock::now();
        const Orders orders = life.step(answers);
        slowest = std::max(slowest, seconds_since(start));
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            const auto world = worlds.find(region_of(q.x, q.z));
            const auto top = world == worlds.end() ? std::nullopt : surface_near(*world->second, q.x + 0.5, q.y, q.z + 0.5, q.reach, 2);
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
            dogs += m.type == "wolf" ? 1 : 0;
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
        most_people = std::max(most_people, life.walkers().size());
        most_idlers = std::max(most_idlers, life.idlers().size());
        for (const Vehicle& v : traffic.vehicles()) {
            const Spot at = traffic.bodies(v).vehicle.middle;
            const auto world = worlds.find(region_of(at.x, at.z));
            off_the_road += world != worlds.end() && !surface_near(*world->second, at.x, at.y, at.z, 1.6) ? 1 : 0;
        }
        if (step % 5 == 0) {
            for (const Passerby& w : life.walkers()) {
                const Walkway& way = life.walkways().all()[static_cast<std::size_t>(w.way)];
                const Spot at = w.pose.at;
                const RegionKey region = region_of(at.x, at.z);
                if (home.try_emplace(w.id, region).first->second != region) {
                    over_a_border.insert(w.id);
                }
                if (way.crossing) {
                    crossed.insert(w.id);
                }
                const auto world = worlds.find(region);
                if (world == worlds.end()) {
                    continue;
                }
                ++looked;
                if (!surface_near(*world->second, at.x, at.y, at.z, 1.2, 2) && ++in_walls <= 5) {
                    std::println("    somebody in a wall at {:.1f} {:.1f} {:.1f}, {:.1f} of {:.1f} along {}, aside {:.2f}", at.x, at.y, at.z, w.along, way.path.length(), w.way, w.aside);
                }
                const real::Cover cover = covers.at(region)->ground.cover.near(static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.z)));
                // Those who have just reached the other side are still taking their last steps.
                const bool just_off = way.path.length() > 0 && std::min(w.along, way.path.length() - w.along) < 2.5;
                if (cover == real::Cover::road && !way.crossing && !just_off && at.y < covers.at(region)->ground.top.near(static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.z))) / 2.0 + 2 && ++on_the_road <= 5) {
                    std::println("    somebody on the road at {:.1f} {:.1f} {:.1f}, {:.1f} of {:.1f} along {}, aside {:.2f}", at.x, at.y, at.z, w.along, way.path.length(), w.way, w.aside);
                }
                const Body me{at, w.pose.along_x, w.pose.along_z, 0, 0.4, 0.4};
                for (const Vehicle& v : traffic.vehicles()) {
                    if (touch(traffic.bodies(v).vehicle, me) && ++(v.speed > 0.3 ? run_over : brushed) <= 5) {
                        std::println("    {} at {:.1f} {:.1f} {:.1f} is touched by vehicle {} at {:.1f} m/s; crossing {}", w.id, at.x, at.y, at.z, v.id, v.speed, way.crossing);
                        tell(traffic, life.network(), v);
                    }
                }
            }
        }
        // Regions are planned in the background, which takes as long as the computer is busy.
        ready = ready || std::ranges::all_of(worlds, [&](const auto& entry) { return life.network().has(entry.first); });
        if (ready) {
            ++step;
        } else {
            CHECK(++waited < 4000);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    std::println("round a walker: {}; at most {} vehicles ({} came), {} walking, {} in squares; {} dogs; {} crossed a road, {} a border; longest step {:.2f}, slowest step of the simulation {:.0f} ms", life.summary(), most, spawned, most_people, most_idlers, dogs, crossed.size(),
                 over_a_border.size(), longest, slowest * 1000);
    std::println("  vehicles off the road {}; of {} looks at people: in a wall {}, on the road {}, touched by a moving vehicle {}, by a standing one {}", off_the_road, looked, in_walls, on_the_road, run_over, brushed);
    CHECK(most >= fewest_vehicles && spawned > most);
    CHECK(most_people >= fewest_people && dogs > 0 && most_idlers > 3);
    CHECK(crossed.size() > 5 && !over_a_border.empty());
    CHECK(longest < 3);
    CHECK(off_the_road == 0 && run_over == 0);
    // From one way onto the next people glide in a straight line, and may brush a post or the kerb for a moment. A vehicle
    // that brakes for somebody may come to a stop right beside them.
    const int moments = looked / 5000;
    CHECK(on_the_road <= moments && in_walls <= moments && brushed <= moments);
}

// Streets at an angle to the blocks, across the border of two regions: one with signals, a one-way street, a forbidden turn,
// a square and some shops.
real::Tile map_by_hand(int region_x) {
    constexpr double kLand = 12;
    real::Tile t;
    t.region_x = region_x;
    t.land.assign(static_cast<std::size_t>(real::kTileSide) * static_cast<std::size_t>(real::kTileSide), static_cast<float>(kLand));
    const auto on = [](double along, double across) {
        const double a = 28 * std::numbers::pi / 180;
        return real::Metres{region_size + along * std::cos(a) - across * std::sin(a), region_size / 2.0 + along * std::sin(a) + across * std::cos(a)};
    };
    constexpr int kLines = 4;
    constexpr double kBlock = 80, kFirst = -120;
    const auto line = [](int i) { return kFirst + i * kBlock; };
    const auto node = [](int i, int k) { return std::int64_t{100} + i * 10 + k; };
    for (const bool east : {true, false}) {
        for (int i = 0; i < kLines; ++i) {
            real::Way w;
            w.id = (east ? 10 : 20) + i;
            w.kind = i == 1 ? real::WayKind::primary : real::WayKind::residential;
            w.name = east ? "Long Street" : "Short Street";
            w.width = i == 1 ? 14 : 9;
            w.one_way = !east && i == 2;
            w.lanes = i == 1 ? 2 : 1;
            w.lanes_back = w.one_way ? 0 : w.lanes;
            for (int k = 0; k < kLines; ++k) {
                w.points.push_back(east ? on(line(k), line(i)) : on(line(i), line(k)));
                w.nodes.push_back(east ? node(k, i) : node(i, k));
                w.ground.push_back(static_cast<float>(kLand));
            }
            t.ways.push_back(std::move(w));
        }
    }
    const auto spot = [&](real::SpotKind kind, real::Metres at) {
        real::Spot s;
        s.id = static_cast<std::int64_t>(t.spots.size()) + 1;
        s.kind = kind;
        s.at = at;
        t.spots.push_back(s);
    };
    spot(real::SpotKind::signals, on(line(1), line(1)));
    for (int i = 0; i < 24; ++i) {
        spot(real::SpotKind::shop, on(-100 + i * 9, line(1) + (i % 2 == 0 ? 14 : -14)));
    }
    real::Area square;
    square.id = 1;
    square.kind = real::AreaKind::plaza;
    square.outline.outer = {on(line(1) + 16, line(1) + 16), on(line(2) - 16, line(1) + 16), on(line(2) - 16, line(2) - 16), on(line(1) + 16, line(2) - 16)};
    t.areas.push_back(square);
    t.turn_rules.push_back({11, node(1, 1), 21, false});  // from the primary street into the other one
    return t;
}

// Nobody turns from the first street into the second where that is forbidden.
void forbidden_turn_is_not_taken(const Network& network, const real::Tile& tile) {
    const real::StreetPlan streets(tile);
    const auto way_under = [&](const Spot& p) {
        std::pair<double, std::int64_t> best{1e9, 0};
        for (std::size_t w = 0; w < tile.ways.size(); ++w) {
            for (float s = 0; s < streets.length(w); s += 1) {
                const auto at = streets.place(w, s, 0);
                best = std::min(best, {std::hypot(at.x - p.x, at.z - p.z), tile.ways[w].id});
            }
        }
        return best.second;
    };
    const auto at = tile.spots.front().at;
    int turns = 0, forbidden = 0;
    for (const Lane& l : network.lanes()) {
        if (!l.is_turn() || network.junctions()[static_cast<std::size_t>(l.junction)].flows || std::hypot(l.path.points.front().x - at.x, l.path.points.front().z - at.z) > 40) {
            continue;
        }
        const Lane &from = network.lanes()[static_cast<std::size_t>(l.from)], &to = network.lanes()[static_cast<std::size_t>(l.to)];
        ++turns;
        forbidden += way_under(from.path.at(std::max(0.0, from.end - 5)).at) == 11 && way_under(to.path.at(std::min(to.end, 5.0)).at) == 21 ? 1 : 0;
    }
    std::println("{} turns at the junction with a forbidden one, {} of that kind", turns, forbidden);
    CHECK(turns > 4 && forbidden == 0);
}

// A street between two corners that two tracks cut across, side by side: a car that has come between the two when a tram asks for
// the way is on the first track already, and drives on over the second. If it stopped there, both would wait for ever.
void nobody_stops_on_the_first_of_two_tracks() {
    const std::filesystem::path folder = std::filesystem::path(PROJECT_DIR) / "build/two_tracks_map";
    std::filesystem::create_directories(folder);
    for (const int region_x : {0, 1}) {
        real::Tile t = map_by_hand(region_x);
        // Tracks in a ring, down and up between two of the short streets: on a track that ends nowhere there are no trams.
        const real::Line one = t.ways[4].points, other = t.ways[5].points;
        const double long_ = std::hypot(one.back().x - one.front().x, one.back().z - one.front().z), ux = (one.back().x - one.front().x) / long_, uz = (one.back().z - one.front().z) / long_;
        std::array<real::Way, 2> halves;
        const auto add = [&](real::Way& half, std::int64_t node, double along, double across) {
            half.points.push_back({(one.front().x + other.front().x) / 2 + ux * along - uz * across, (one.front().z + other.front().z) / 2 + uz * along + ux * across});
            half.nodes.push_back(node);
            half.ground.push_back(12);
        };
        constexpr double kAside = 2, kBeyond = 50;
        for (const int k : {0, 1}) {
            real::Way& half = halves[static_cast<std::size_t>(k)];
            half.id = 40 + k;
            half.kind = real::WayKind::tram;
            half.width = 3;
            half.one_way = true;
            const double side = k == 0 ? 1 : -1;
            add(half, 400 + k, k == 0 ? -kBeyond / 2 : long_ + kBeyond / 2, -side * kAside);
            for (int i = 0; i <= 4; ++i) {
                const double turned = i * std::numbers::pi / 4;
                add(half, 410 + k * 10 + i, (k == 0 ? long_ + kBeyond : -kBeyond) + side * kAside * std::sin(turned), -side * kAside * std::cos(turned));
            }
            add(half, 401 - k, k == 0 ? long_ + kBeyond / 2 : -kBeyond / 2, side * kAside);
            t.ways.push_back(half);
        }
        real::save_tile(folder, t);
    }
    Network network(1, std::make_shared<const RealRoads>(folder));
    network.add_region({0, 0});
    network.add_region({1, 0});
    const Fleet fleet = make_fleet();
    const auto kind_of = [&](std::string_view name) { return static_cast<int>(std::ranges::find(fleet.kinds, name, &VehicleKind::name) - fleet.kinds.begin()); };
    int scenes = 0, stuck = 0;
    for (std::size_t track = 0; track < network.lanes().size(); ++track) {
        for (const TrackCrossing& c : network.tracks().crossings(static_cast<int>(track))) {
            if (c.key >= 0 || network.tracks().cuts(-1 - c.key).size() < 2) {
                continue;
            }
            for (int which = 0; which < 9 * 14; ++which) {
                const double tram_before = 16 + 4 * (which % 9), car_before = 3 + which / 9;  // NOLINT(bugprone-integer-division)
                Traffic traffic(network, fleet, 1);
                if (!traffic.place(static_cast<int>(track), c.from - tram_before, kind_of("tram"), 1) || !traffic.place(-1 - c.key, c.lane_from - car_before, kind_of("saloon"), 9)) {
                    continue;
                }
                ++scenes;
                double longest = 0;
                for (int step = 0; step < 900; ++step) {
                    traffic.step(step * 0.1, 0.1, {});
                    for (const Vehicle& v : traffic.vehicles()) {
                        if (v.lanes.back() == static_cast<int>(track) ? v.id == 1 && v.front < c.from : v.id == 9 && v.lanes.back() == -1 - c.key) {
                            longest = std::max(longest, v.patience);
                        }
                    }
                }
                stuck += longest > 40 ? 1 : 0;
            }
        }
    }
    std::println("a car and a tram at two tracks side by side, {} times: {} times both wait for ever", scenes, stuck);
    CHECK(scenes > 20 && stuck == 0);
}

struct Place {
    std::filesystem::path tiles;
    std::vector<RegionKey> regions;
    int vehicles = 0, trams = 0, borders = 0;
    Spot walk;
    std::size_t vehicles_near = 0, people_near = 0;
};

void check_place(const Place& place) {
    const auto& [tiles, regions, wanted, trams, fewest_borders, walk, vehicles_near, people_near] = place;
    const auto roads = std::make_shared<const RealRoads>(tiles);
    std::map<RegionKey, std::unique_ptr<World>> worlds;
    std::map<RegionKey, std::unique_ptr<Covered>> covers;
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
        covers[r] = std::make_unique<Covered>(tile);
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
    // Every tram stop of the map lies beside a track, so a tram stops there.
    std::set<std::int64_t> stops, served;
    for (const auto& [r, cover] : covers) {
        for (const real::Spot& spot : cover->tile.spots) {
            if (spot.kind != real::SpotKind::tram_stop || !std::ranges::contains(regions, region_of(spot.at.x, spot.at.z))) {
                continue;
            }
            stops.insert(spot.id);
            bool found = false;
            for (const Lane& l : network.lanes()) {
                found = found || std::ranges::any_of(l.stops, [&](double s) {
                    const Spot p = l.path.at(s).at;
                    return std::hypot(p.x - spot.at.x, p.z - spot.at.z) < 26;
                });
            }
            if (found) {
                served.insert(spot.id);
            } else {
                std::println("    no tram stops at {}, {:.0f} {:.0f}", spot.name, spot.at.x, spot.at.z);
            }
        }
    }
    std::println("{} of {} tram stops lie on a track", served.size(), stops.size());
    CHECK(served.size() == stops.size());
    // No two lanes lie on top of each other, outside the junctions.
    int overlaps = 0;
    const auto& lanes = network.lanes();
    for (std::size_t a = 0; a < lanes.size(); ++a) {
        for (std::size_t b = a + 1; b < lanes.size(); ++b) {
            const auto leads_to = [&](std::size_t from, std::size_t to) { return std::ranges::any_of(lanes[from].turns, [&](int t) { return lanes[static_cast<std::size_t>(t)].to == static_cast<int>(to); }); };
            const bool back_and_forth = lanes[a].turns_back == static_cast<int>(b) || lanes[b].turns_back == static_cast<int>(a);  // one tram at a time
            if (back_and_forth || lanes[a].is_turn() || lanes[b].is_turn() || (lanes[a].way == Way::tram) != (lanes[b].way == Way::tram) || leads_to(a, b) || leads_to(b, a)) {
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
    CHECK(overlaps == 0);
    for (const RegionKey& r : regions) {
        const WalkPlan& walks = *network.walks(r);
        std::size_t crossings = 0, with_lights = 0, links = 0, squares = walks.squares.size();
        double paths = 0;
        for (const WalkPlan::Piece& piece : walks.pieces) {
            crossings += piece.crossing ? 1 : 0;
            with_lights += piece.crossing && piece.crossing->signals ? 1 : 0;
            links += piece.from_start.size() + piece.from_end.size();
            paths += piece.path.length();
        }
        for (const WalkPlan::Piece& piece : walks.pieces) {
            const Spot a = piece.path.points.front(), b = piece.path.points.back(), middle{(a.x + b.x) / 2, a.y, (a.z + b.z) / 2};
            if (trams > 0 && piece.crossing && std::hypot(middle.x - 16, middle.z + 44) < 60) {  // Flinders and Swanston Streets
                std::println("    crossing from {:.0f} {:.0f} to {:.0f} {:.0f}, {:.0f} long", a.x, a.z, b.x, b.z, piece.path.length());
            }
        }
        std::println("region {} {}: {:.1f} km to walk on in {} pieces with {} links, {} crossings, {} of them with signals; {} squares", r.first, r.second, paths / 1000, walks.pieces.size(), links, crossings, with_lights, squares);
    }
    coaches_pass_those_who_wait(network);
    trams_pass_each_other(network);
    int turned = 0;
    for (const std::uint64_t seed : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}) {
        const auto start = std::chrono::steady_clock::now();
        const Drive one = drive(network, regions, worlds, seed, wanted, trams, 600);
        std::println("seed {}: {} vehicles for 600 s drove {:.1f} km, crossed {} borders; longest wait {:.0f} s, {} stuck, longest step {:.2f}; {} times in a block, {} times touching; took {:.1f} s", seed, one.vehicles, one.blocks_driven / 1000, one.regions_crossed,
                     one.longest_wait, one.stuck, one.longest_step, one.in_blocks, one.touching, seconds_since(start));
        std::println("    {} trams drove {:.1f} km, stopped {} times and turned back {} times", one.trams, one.tram_blocks / 1000, one.stops, one.turned);
        turned += one.turned;
        CHECK(one.trams >= trams * 2 / 3 && one.tram_blocks >= trams * 300 && one.stops >= trams);
        CHECK(one.vehicles > wanted * 2 / 3 && one.regions_crossed > fewest_borders);
        CHECK(one.touching == 0);
        CHECK(one.in_blocks == 0);
        CHECK(one.stuck == 0);
        CHECK(one.longest_step < 2.5);
        if (seed == 1) {
            CHECK(drive(network, regions, worlds, seed, wanted, trams, 60).mark == drive(network, regions, worlds, seed, wanted, trams, 60).mark);
        }
    }
    CHECK(trams == 0 || turned > 0);
    live_among(roads, worlds, covers, walk, vehicles_near, people_near);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "tiles") {
        const char* folder = std::getenv("TILES");
        const Place city{folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles", {{0, 0}, {0, -1}, {-1, -1}, {-1, 0}}, 150, 14, 10, {60, 10, -60}, 15, 120};
        if (!std::ranges::all_of(city.regions, [&](const RegionKey& r) { return RealRoads(city.tiles).has(r); })) {
            constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
            std::println("SKIPPED: no true tiles in {}", city.tiles.string());
            return kSkipped;
        }
        check_place(city);
    } else {
        const std::filesystem::path folder = std::filesystem::path(PROJECT_DIR) / "build/real_life_map";
        std::filesystem::create_directories(folder);
        for (const int region_x : {0, 1}) {
            real::save_tile(folder, map_by_hand(region_x));
        }
        Network network(1, std::make_shared<const RealRoads>(folder));
        network.add_region({0, 0});
        network.add_region({1, 0});
        forbidden_turn_is_not_taken(network, map_by_hand(0));
        nobody_stops_on_the_first_of_two_tracks();
        check_place({folder, {{0, 0}, {1, 0}}, 30, 0, 10, {540, 13, 250}, 6, 25});
    }
    std::println("real_life_test passed");
}
