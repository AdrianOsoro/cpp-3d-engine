// Those who work and rest in the streets of the real map, round Flinders Street Station: in no wall, on no road or track, never
// popping up before somebody's eyes, more at noon than at night, and all gone at the end. Needs data/tiles, or the folder TILES.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "life/street_life.hpp"
#include "life/street_models.hpp"
#include "real/ground.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "stepped_roads.hpp"

namespace {

using Clock = std::chrono::steady_clock;
double since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }
double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

struct Region {
    explicit Region(real::Tile of) : tile(std::move(of)), survey(real::survey(tile)), ground(real::shape_ground(survey)), span(real::span_of(tile)), world(tile.region_x, tile.region_z, span.bottom, span.top) { real::build_real_region(world, tile); }
    real::Tile tile;
    real::Survey survey;
    real::Ground ground;
    real::Span span;
    World world;
};
using Regions = std::map<RegionKey, std::unique_ptr<Region>>;

bool stands(const Regions& regions, const Spot& at, double reach = 0.7) {
    const auto found = regions.find(region_of(at.x, at.z));
    return found == regions.end() || surface_near(found->second->world, at.x, at.y, at.z, reach, 2).has_value();
}
bool on_road(const Regions& regions, const Spot& at) {
    const auto found = regions.find(region_of(at.x, at.z));
    if (found == regions.end()) {
        return false;
    }
    const auto& ground = found->second->ground;
    const int x = static_cast<int>(std::floor(at.x)), z = static_cast<int>(std::floor(at.z));
    const real::Cover c = ground.cover.near(x, z);
    return (c == real::Cover::road || c == real::Cover::tram || c == real::Cover::train) && std::abs(at.y - ground.top.near(x, z) / 2.0) < 2;
}

constexpr RegionKey kSuburb{-3, 4};  // more than nine hundred houses, the most of all round the city

struct Seen {
    double people = 0, most = 0, dogs = 0, things = 0;  // people and things on average
    int walls = 0, roads = 0, strayed = 0, popped = 0, stuck = 0, looked = 0, shoppers = 0, buyers = 0;
    double longest = 0, slowest = 0, hurried = 0, planned = 0, opened = 0, shops = 0;  // shops: open within sight ahead, on average
    std::array<int, 6> of_sort{};
    std::uint64_t mark = 0;
    std::string summary;
};

// Somebody walks along at this hour. At the end they are gone, and so must everybody else be.
Seen visit(const std::shared_ptr<const RealRoads>& roads, const Regions& regions, std::uint64_t seed, double hour, const Spot& from, const Spot& to, int seconds) {
    auto part = std::make_unique<StreetLife>(seed);
    const StreetLife& street = *part;
    Life life(seed, {}, roads);
    life.add_part(std::move(part));
    Seen seen;
    Answers answers;
    std::map<ThingId, Spot> all;
    std::map<ThingId, std::pair<Spot, int>> stood;  // where somebody who ought to move was, and since when
    std::set<ThingId> mine;
    int ready_at = -1;
    // Only these: whoever walks by the river never comes near the regions at the other end of the city, and waited for them for ever.
    std::set<RegionKey> needed;
    constexpr double kReach = 110;
    for (const Spot& p : {from, to}) {
        for (const double ox : {-kReach, kReach}) {
            for (const double oz : {-kReach, kReach}) {
                if (const RegionKey r = region_of(p.x + ox, p.z + oz); regions.contains(r)) {
                    needed.insert(r);
                }
            }
        }
    }
    ThingId light = 0;
    constexpr int kWarm = 150;
    for (int step = 0; ready_at < 0 || step < ready_at + kWarm + seconds * 10; ++step) {
        const int walked = ready_at < 0 ? 0 : std::max(0, step - ready_at - kWarm);
        const double t = std::min(1.0, walked * 0.1 * 1.4 / std::max(1.0, flat(from, to)));
        // While the regions come somebody else looks about at both ends, so that all that the walk needs is asked for.
        const Spot& end = step / 40 % 2 == 0 ? from : to;
        const Viewer viewer = ready_at < 0 ? Viewer{"Early", end, 0, 0} : Viewer{"Walker", {std::lerp(from.x, to.x, t), from.y, std::lerp(from.z, to.z, t)}, yaw_of(to.x - from.x, to.z - from.z), 0};
        answers.viewers = {viewer};
        answers.hour = hour;
        const auto before = Clock::now();
        const Orders orders = life.step(answers);
        seen.slowest = std::max(seen.slowest, walked > 0 ? since(before) : 0);
        const auto in_view = [&](const Spot& at) {
            const double away = flat(at, viewer.at), yaw = viewer.yaw * std::numbers::pi / 180;
            return walked > 0 && away < 55 && (-std::sin(yaw) * (at.x - viewer.at.x) + std::cos(yaw) * (at.z - viewer.at.z)) / std::max(0.01, away) > 0.36;  // as moving_life_test looks
        };
        answers = {};
        for (const GroundQuestion& q : orders.questions) {
            const auto region = regions.find(region_of(q.x, q.z));
            const auto top = region == regions.end() ? std::nullopt : surface_near(region->second->world, q.x + 0.5, q.y, q.z + 0.5, q.reach, 2);
            answers.grounds.push_back(top ? Ground{GroundKind::ground, static_cast<float>(*top), 0, true, "gray_concrete"} : Ground{});
        }
        light = std::max(light, street.alarm().light());  // it may go out while one looks
        for (const ThingId id : orders.remove) {
            CHECK(all.contains(id));
            seen.popped += mine.contains(id) && id != light && in_view(all.at(id)) ? 1 : 0;
            all.erase(id);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(all.emplace(m.id, m.at).second);
            answers.models.push_back(true);
        }
        for (const SpawnMob& m : orders.mobs) {
            CHECK(all.emplace(m.id, m.at).second);
            if (const auto ride = m.options.find("ride="); ride != std::string::npos) {
                CHECK(all.contains(static_cast<ThingId>(std::stoul(m.options.substr(ride + 5)))));
            }
            answers.mobs.push_back(true);
        }
        for (const Step& s : orders.steps) {
            Spot& was = all.at(s.id);
            seen.longest = std::max(seen.longest, mine.contains(s.id) && s.id != street.alarm().light() ? flat(was, s.to) : 0);
            was = s.to;
            answers.steps.push_back(true);
            seen.mark = mix_bits(seen.mark ^ static_cast<std::uint64_t>(s.id) ^ static_cast<std::uint64_t>(s.to.x * 1000));
        }
        // Everyone the part has now.
        std::set<ThingId> now;
        int people = 0;
        for (const StreetLife::Venue& v : street.venues()) {
            now.insert(v.things.begin(), v.things.end());
            for (const StreetLife::Person& p : v.people) {
                now.insert(p.id);
                ++people;
                const bool sits = p.job == StreetLife::Job::sitter, inside_a_van = p.job == StreetLife::Job::seller;
                ++seen.looked;
                if (!sits && !stands(regions, {p.at.x, p.at.y - (inside_a_van ? 0.45 : 0), p.at.z}) && ++seen.walls <= 5) {
                    std::println("    in a wall: job {} at {:.1f} {:.1f} {:.1f}", static_cast<int>(p.job), p.at.x, p.at.y, p.at.z);
                }
                if (on_road(regions, p.at) && ++seen.roads <= 5) {
                    std::println("    on the road: job {} at {:.1f} {:.1f} {:.1f}", static_cast<int>(p.job), p.at.x, p.at.y, p.at.z);
                }
                const bool shopper = p.job == StreetLife::Job::shopper || p.job == StreetLife::Job::waiter;
                seen.shoppers += shopper ? 1 : 0;
                seen.buyers += p.job == StreetLife::Job::queuer ? 1 : 0;
                if (shopper) {
                    auto& [place, when] = stood.try_emplace(p.id, p.at, step).first->second;
                    if (flat(place, p.at) > 0.5) {
                        place = p.at, when = step;
                    } else if (step - when == 1800) {
                        ++seen.stuck;
                        std::println("    stands for three minutes: job {} at {:.1f} {:.1f} {:.1f}", static_cast<int>(p.job), p.at.x, p.at.y, p.at.z);
                    }
                }
            }
        }
        for (const StreetRounds::Party& p : street.rounds().parties()) {
            people += p.people;
            for (const StreetRounds::Member& m : p.members) {
                now.insert(m.id);
                if (p.lead != 0) {
                    now.insert(p.lead);
                }
                ++seen.looked;
                if (m.walks && !stands(regions, m.at, 1.2) && ++seen.walls <= 5) {
                    std::println("    in a wall: round {} at {:.3f} {:.1f} {:.3f}", static_cast<int>(p.sort), m.at.x, m.at.y, m.at.z);
                }
                if (on_road(regions, m.at) && ++seen.roads <= 5) {
                    std::println("    on the road: round {} at {:.3f} {:.1f} {:.3f}", static_cast<int>(p.sort), m.at.x, m.at.y, m.at.z);
                }
            }
        }
        for (const StreetAnimals::Flock& f : street.animals().flocks()) {
            if (f.owner != 0) {
                now.insert(f.owner);
                ++people;
                seen.walls += stands(regions, f.owner_at) ? 0 : 1;
            }
            const auto& haunt = life.network().work(f.region)->haunts[f.index];
            for (const StreetAnimals::Animal& a : f.animals) {
                now.insert(a.id);
                ++seen.looked;
                ++seen.of_sort[static_cast<std::size_t>(f.sort)];
                if (!a.flies && !stands(regions, a.at) && ++seen.walls <= 5) {
                    std::println("    in a wall: animal {} at {:.1f} {:.1f} {:.1f}", static_cast<int>(f.sort), a.at.x, a.at.y, a.at.z);
                }
                seen.roads += !a.flies && on_road(regions, a.at) ? 1 : 0;
                seen.strayed += flat(a.at, haunt.at) > 6.5 ? 1 : 0;
            }
        }
        if (const ThingId lit = street.alarm().light(); lit != 0) {
            now.insert(lit);
            const Vehicle* v = life.traffic().find(street.alarm().vehicle());
            seen.hurried += v != nullptr ? v->speed * 0.1 : 0;
        }
        for (const ThingId id : now) {
            CHECK(all.contains(id));
            seen.popped += !mine.contains(id) && in_view(all.at(id)) ? 1 : 0;
        }
        mine = std::move(now);
        if (walked > 0) {
            seen.people += people / (seconds * 10.0);
            seen.things += static_cast<double>(mine.size()) / (seconds * 10.0);
            seen.dogs += street.rounds().animals() / (seconds * 10.0);
            seen.most = std::max(seen.most, static_cast<double>(people));
            for (const StreetLife::Venue& v : street.venues()) {
                if (v.sort == StreetLife::Sort::shop && in_view(v.at)) {
                    seen.planned += 1 / (seconds * 10.0);
                    seen.opened += v.open ? 1 / (seconds * 10.0) : 0;
                }
            }
            seen.shops += static_cast<double>(std::ranges::count_if(street.venues(), [&](const StreetLife::Venue& v) { return v.sort == StreetLife::Sort::shop && !v.people.empty() && in_view(v.at); })) / (seconds * 10.0);
        }
        seen.summary = street.summary();
        if (ready_at < 0) {
            CHECK(step < 400);  // steps, not seconds: each region comes in the step that asks for it, however busy the machine is
            if (std::ranges::all_of(needed, [&](const RegionKey& r) { return life.network().has(r); })) {
                ready_at = step;
            }
        }
    }
    answers.viewers.clear();
    answers.hour = hour;
    for (int i = 0; i < 6; ++i) {  // it looks round twice a second
        const Orders last = life.step(answers);
        for (const ThingId id : last.remove) {
            CHECK(all.erase(id) == 1);
            mine.erase(id);
        }
        for (const SpawnModel& m : last.models) {  // who was on the way still comes, and must go as well
            CHECK(all.emplace(m.id, m.at).second);
        }
        for (const SpawnMob& m : last.mobs) {
            CHECK(all.emplace(m.id, m.at).second);
        }
        answers.models.assign(last.models.size(), true);
        answers.mobs.assign(last.mobs.size(), true);
        answers.steps.assign(last.steps.size(), true);
        answers.grounds.assign(last.questions.size(), Ground{});
    }
    CHECK(mine.empty() && street.people() == 0);
    return seen;
}

void look_at_plan(const Regions& regions, const RealRoads& roads) {
    std::size_t shops = 0, tables = 0, pitches = 0, music = 0, all_listeners = 0;
    for (const auto& [key, region] : regions) {
        const auto start = Clock::now();
        const RoadPlan plan = roads.plan(key);
        const WorkPlan& w = plan.work;
        std::size_t seats = 0, listeners = 0;
        const auto fine = [&](const Spot& at) { return stands(regions, at, 0.31) && !on_road(regions, at); };
        for (const WorkPlan::Shop& s : w.shops) {
            seats += s.seats.size();
            CHECK(fine(s.till.at) && fine(s.before.at));
            for (const auto& [x, z] : s.floor) {
                CHECK(fine({x + 0.5, s.y, z + 0.5}));
            }
        }
        const auto off_the_way = [&](const Spot& at, double reach) {
            return std::ranges::none_of(plan.walks.pieces, [&](const WalkPlan::Piece& p) { return std::ranges::any_of(p.path.points, [&](const Spot& q) { return flat(q, at) < reach && std::abs(q.y - at.y) < 2; }); });
        };
        int clipped = 0, sampled = 0;
        for (const WalkPlan::Piece& p : plan.walks.pieces) {
            for (double t = 0; !p.crossing && t <= p.path.length(); t += 0.1) {
                const Spot at = p.path.at(t).at;
                ++sampled;
                if (on_road(regions, at) && ++clipped <= 4) {
                    std::println("    a footpath over the road at {:.1f} {:.1f}, {:.1f} of {:.1f}", at.x, at.z, t, p.path.length());
                }
            }
        }
        std::println("  footpaths: {} of {} samples on a road", clipped, sampled);
        for (const WorkPlan::Table& t : w.tables) {
            CHECK(fine(t.at.at) && off_the_way(t.at.at, 1.1));
        }
        for (const WorkPlan::Pitch& p : w.pitches) {
            CHECK(fine(p.at.at) && off_the_way(p.at.at, 2) && std::ranges::all_of(p.line, [&](const Stand& s) { return fine(s.at); }) && std::ranges::all_of(p.eating, [&](const Stand& s) { return fine(s.at); }));
            std::println("    vendor {} at {:.0f} {:.0f} {:.0f}", kVendors[static_cast<std::size_t>(p.kind)].model, p.at.at.x, p.at.at.y, p.at.at.z);
        }
        std::array<int, 6> haunts{};
        for (const Haunt& h : w.haunts) {
            ++haunts[static_cast<std::size_t>(h.sort)];
            CHECK(std::ranges::all_of(h.cells, fine));
        }
        std::println("  places for pigeons {}, gulls {}, magpies {}, dogs {}, cats {}, possums {}", haunts[0], haunts[1], haunts[2], haunts[3], haunts[4], haunts[5]);
        for (const WorkPlan::Music& m : w.music) {
            listeners += m.listeners.size();
            CHECK(fine(m.at.at));
            std::println("    music at {:.0f} {:.0f} {:.0f}, {} may listen", m.at.at.x, m.at.at.y, m.at.at.z, m.listeners.size());
        }
        std::println("region {} {}: {} shops with {} seats, {} tables outside, {} vans and stalls, {} musicians with {} listeners, {} benches; {:.1f} s", key.first, key.second, w.shops.size(), seats, w.tables.size(), w.pitches.size(), w.music.size(), listeners,
                     w.benches.size(), since(start));
        all_listeners += listeners;
        shops += w.shops.size(), tables += w.tables.size(), pitches += w.pitches.size(), music += w.music.size();
    }
    CHECK(shops > 100 && tables > 40 && pitches >= 4 && music >= 6 && all_listeners > 5);
}

}  // namespace

// Two places of such animals with a walk of 50 to 140 blocks between them, past as many of their kind as there are.
std::pair<Spot, Spot> walk_past(const Regions& regions, const RealRoads& roads, Haunt::Sort sort) {
    std::vector<Spot> all;
    for (const auto& [key, region] : regions) {
        for (const Haunt& h : roads.plan(key).work.haunts) {
            if (h.sort == sort) {
                all.push_back(h.at);
            }
        }
    }
    std::pair<Spot, Spot> best;
    std::ptrdiff_t most = 0;
    for (const Spot& a : all) {
        for (const Spot& b : all) {
            if (const double length = flat(a, b); length >= 50 && length <= 140) {
                const auto past = std::ranges::count_if(all, [&](const Spot& s) { return flat(a, s) + flat(s, b) < length + 6; });
                if (past > most) {
                    most = past, best = {a, b};
                }
            }
        }
    }
    CHECK(most >= 2);
    return best;
}

// Whoever walks past their places meets them.
void meet(const Regions& regions, const std::shared_ptr<const RealRoads>& roads, Haunt::Sort sort, std::string_view name, double hour) {
    const auto [from, to] = walk_past(regions, *roads, sort);
    const Seen s = visit(roads, regions, 1, hour, from, to, 60);
    std::println("{} at {}, from {:.0f} {:.0f} to {:.0f} {:.0f}: {} looks at them; {:.0f} people of ours; {} in a wall, {} on the road, {} strayed, {} popped up, {} stuck\n    {}", name, hour, from.x, from.z, to.x, to.z, s.of_sort[static_cast<std::size_t>(sort)], s.people, s.walls, s.roads, s.strayed, s.popped, s.stuck,
                 s.summary);
    CHECK(s.of_sort[static_cast<std::size_t>(sort)] > 300);
    CHECK(s.walls == 0 && s.roads == 0 && s.strayed == 0 && s.popped == 0 && s.stuck == 0);
}

// The blocks to stand on, and the plans, which take longest of all: some at a time.
void prepare(Regions& regions, const std::vector<RegionKey>& wanted, const KeptRoads& roads) {
    constexpr std::size_t kAtOnce = 4;
    for (const RegionKey& r : wanted) {
        regions[r];
    }
    std::atomic<std::size_t> next{0};
    std::vector<std::jthread> threads;
    for (std::size_t i = 0; i < kAtOnce; ++i) {
        threads.emplace_back([&] {
            for (std::size_t job = next++; job < 2 * wanted.size(); job = next++) {
                const RegionKey r = wanted[job / 2];
                if (job % 2 == 0) {
                    regions.at(r) = std::make_unique<Region>(real::load_tile(roads.folder(), r.first, r.second));
                } else {
                    roads.keep(r);
                }
            }
        });
    }
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const char* folder = std::getenv("TILES");
    const std::filesystem::path tiles = folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles";
    const auto kept = std::make_shared<const KeptRoads>(tiles);
    const std::vector<RegionKey> wanted{{0, -1}, {0, 0}, {-1, -1}, {-1, 0}};
    // Only regions with ground to stand on, and all at once: so every run is the same.
    const auto roads = std::make_shared<const SteppedRoads>(kept, [&](RegionKey r) { return r == kSuburb || std::ranges::find(wanted, r) != wanted.end(); });
    if (!std::ranges::all_of(wanted, [&](const RegionKey& r) { return roads->has(r); })) {
        std::println("SKIPPED: no true tiles in {}", tiles.string());
        return 77;
    }
    Regions regions;
    prepare(regions, wanted, *kept);
    look_at_plan(regions, *roads);
    if (argc > 1 && std::string_view(argv[1]) == "plan") {
        return 0;
    }
    const int seeds = argc > 1 ? std::atoi(argv[1]) : 1;
    const Spot station{22, 8, -20}, up_swanston{-100, 14, -260};
    std::map<double, double> by_hour;
    for (int seed = 1; seed <= seeds; ++seed) {
        for (const double hour : {8.0, 13.0, 22.0}) {
            const Seen s = visit(roads, regions, static_cast<std::uint64_t>(seed), hour, station, up_swanston, 200);
            std::println("seed {} at {}: {:.0f} people of ours on average, {:.0f} at most, {:.0f} things; {} in a wall, {} on the road, {} popped up or vanished in view, {} stuck of {} looks; longest step {:.2f}; slowest step {:.0f} ms; mark {:x}\n    {}", seed, hour, s.people, s.most, s.things,
                         s.walls, s.roads, s.popped, s.stuck, s.looked, s.longest, s.slowest * 1000, s.mark, s.summary);
            std::println("    seen: pigeons {}, gulls {}, magpies {}, dogs {}, cats {}, possums {}; {} strayed; one hurried {:.0f} blocks; of the shops in view {:.1f} are planned, {:.1f} open, {:.1f} with people", s.of_sort[0], s.of_sort[1], s.of_sort[2], s.of_sort[3], s.of_sort[4], s.of_sort[5], s.strayed, s.hurried, s.planned, s.opened, s.shops);
            by_hour[hour] += s.people / seeds;
            CHECK(s.walls == 0 && s.roads == 0 && s.popped == 0 && s.stuck == 0 && s.strayed == 0);
            CHECK(s.longest < 0.6 && s.most <= 82);
            CHECK(s.dogs > 0.5);
            if (seed == 1 && hour == 13.0) {
                CHECK(s.shoppers > 0 && s.buyers > 0);
            }
        }
    }
    // Along the shops of Swanston Street at noon: most of those one comes to are open and have people in them.
    const Seen shopping = visit(roads, regions, 1, 13, {-32, 9, -108}, {-108, 11, -250}, 115);
    std::println("along the shops: in view {:.1f} planned, {:.1f} open, {:.1f} with people; {:.0f} people of ours on average; {} in a wall, {} on the road, {} popped up, {} stuck\n    {}", shopping.planned, shopping.opened, shopping.shops, shopping.people, shopping.walls, shopping.roads, shopping.popped,
                 shopping.stuck, shopping.summary);
    CHECK(shopping.planned > 1 && shopping.shops >= 0.6 * shopping.planned);
    CHECK(shopping.walls == 0 && shopping.roads == 0 && shopping.popped == 0 && shopping.stuck == 0);
    meet(regions, roads, Haunt::Sort::gulls, "gulls by the river", 13);
    meet(regions, roads, Haunt::Sort::magpies, "magpies in a park", 13);
    meet(regions, roads, Haunt::Sort::dog, "dogs in a park", 17);
    // A suburb of houses: cats by day, possums after dark, and far fewer people than in the middle of the city.
    if (const RegionKey houses = kSuburb; roads->has(houses)) {
        Regions suburb;
        prepare(suburb, {houses}, *kept);
        meet(suburb, roads, Haunt::Sort::cat, "cats in a suburb", 13);
        meet(suburb, roads, Haunt::Sort::possum, "possums in a suburb", 22);
        const auto [from, to] = walk_past(suburb, *roads, Haunt::Sort::cat);
        const Seen calm = visit(roads, suburb, 2, 13, from, to, 60);
        std::println("a suburb at 13: {:.0f} people of ours on average, in the city {:.0f}\n    {}", calm.people, by_hour[13.0], calm.summary);
        CHECK(calm.people < by_hour[13.0] / 3);
        CHECK(visit(roads, suburb, 2, 13, from, to, 60).mark == calm.mark);  // the same every time
    }
    CHECK(by_hour[13.0] > by_hour[8.0] && by_hour[8.0] > by_hour[22.0] * 0.8);
    std::println("street_life_test passed");
}
