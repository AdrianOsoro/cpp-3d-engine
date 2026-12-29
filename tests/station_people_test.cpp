// People at Flinders Street Station: they come from the pavement, wait, get on; others get off and go out into the street.
// Never on the tracks, never where there is no floor, nobody for ever, at most as many as there may be. Needs the tiles and
// their rail heights.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <print>
#include <set>
#include <thread>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "life/station_people.hpp"

int main(int argc, char** argv) {
    constexpr int kSkipped = 77;  // SKIP_RETURN_CODE in CMakeLists.txt
    const char* folder = std::getenv("TILES");
    const auto roads = std::make_shared<const RealRoads>(folder != nullptr ? std::filesystem::path(folder) : std::filesystem::path(PROJECT_DIR) / "data/tiles");
    const std::vector<RegionKey> regions{{0, 0}, {-1, 0}, {0, -1}, {-1, -1}};
    if (std::ranges::any_of(regions, [&](const RegionKey& r) { return !roads->has(r); }) || roads->rails({0, 0}).tracks.empty()) {
        std::println("SKIPPED: no true tiles, or none with rail heights (.rails)");
        return kSkipped;
    }
    const auto number = [&](int which, int otherwise) { return argc > which ? std::atoi(argv[which]) : otherwise; };
    const int first = number(1, 1), seeds = number(2, 2), minutes = number(3, 10);
    int boarded = 0, alighted = 0, on_tracks = 0, nowhere = 0, most = 0, stuck = 0, back = 0, jumps = 0;
    for (int seed = first; seed < first + seeds; ++seed) {
        Limits limits;
        Life life(static_cast<std::uint64_t>(seed), limits, roads);
        const auto* trains = dynamic_cast<const RealTrains*>(life.part("trains"));
        CHECK(trains != nullptr);
        std::map<RegionKey, std::unique_ptr<StationMap>> maps;
        Answers answers;
        std::map<ThingId, std::pair<Spot, double>> since;  // where, and how long somebody walking has not moved
        std::set<ThingId> were;
        for (int step = 0, waited = 0; step < minutes * 600;) {
            const bool ready = std::ranges::all_of(regions, [&](const RegionKey& r) { return life.network().has(r); });
            if (!ready) {
                CHECK(++waited < 12000);
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            trains->wait();
            answers.viewers.clear();
            if (ready) {
                answers.viewers = {{"Watcher", {-60, 20, 60}, 0, 0}};
            } else {
                for (const RegionKey& r : regions) {
                    answers.viewers.push_back({"Waiting" + std::to_string(r.first) + "," + std::to_string(r.second), {r.first * 512.0 + 256, 20, r.second * 512.0 + 256}, 0, 0});
                }
            }
            const Orders orders = life.step(answers);
            answers = {};
            for (const GroundQuestion& q : orders.questions) {
                answers.grounds.push_back(ready ? Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "gray_concrete"} : Ground{});
            }
            answers.models.assign(orders.models.size(), true);
            answers.mobs.assign(orders.mobs.size(), true);
            answers.steps.assign(orders.steps.size(), true);
            if (!ready) {
                continue;
            }
            if (maps.empty()) {
                std::vector<StationPlan::Floors> parts;
                for (const RegionKey& r : regions) {
                    for (const StationPlan::Floors& f : life.network().stations(r)->stations) {
                        if (f.station == "Flinders Street") {
                            parts.push_back(f);
                        }
                    }
                }
                maps[{0, 0}] = std::make_unique<StationMap>(parts);
            }
            ++step;
            std::set<ThingId> now;
            for (const StationPeople::Person& p : trains->passengers().all()) {
                using Does = StationPeople::Person::Does;
                now.insert(p.who.id);
                const Spot& at = p.who.pose.at;
                const bool at_door = p.does == Does::boards || p.does == Does::alights;
                on_tracks += !at_door && trains->railway().net().to_track(at, 2.5) < 1.6 ? 1 : 0;
                if (p.station == "Flinders Street" && !at_door && maps.at({0, 0})->cell_at(at, 1.6) < 0 && ++nowhere <= 5) {
                    std::println("    nothing under {} at {:.1f} {:.1f} {:.1f}, does {}, {:.1f} along", p.who.id, at.x, at.y, at.z, static_cast<int>(p.does), p.along);
                }
                auto& [place, still] = since.try_emplace(p.who.id, at, 0).first->second;
                const double moved = std::hypot(place.x - at.x, place.z - at.z);
                jumps += moved > 0.5 ? 1 : 0;
                still = moved > 0.01 || p.does == Does::waits ? 0 : still + 0.1;
                stuck += std::abs(still - 60) < 0.05 ? 1 : 0;
                place = at;
            }
            for (const Passerby& w : life.walkers()) {
                back += were.contains(w.id) && !now.contains(w.id) ? 1 : 0;
            }
            were = now;
            most = std::max(most, trains->passengers().people());
        }
        const StationPeople& all = trains->passengers();
        for (const auto& [name, s] : all.stations()) {
            std::println("    {}: {} exits, {} stops", name, s.exits.size(), s.stops.size());
        }
        std::println("seed {}: {} got on, {} got off, {}", seed, all.boarded(), all.alighted(), trains->summary());
        boarded += all.boarded();
        alighted += all.alighted();
    }
    std::println("{} got on, {} got off, {} walkers in the street again, at most {} at a time; on the tracks {}, without a floor {}, stuck {}, jumps {}", boarded, alighted, back, most, on_tracks, nowhere, stuck, jumps);
    CHECK(on_tracks == 0);
    CHECK(nowhere == 0);
    CHECK(stuck == 0);
    CHECK(jumps == 0);
    CHECK(most > 5 && most <= 60);
    CHECK(boarded > 5 * seeds);
    CHECK(alighted > 5 * seeds);
    CHECK(back > 3 * seeds);
    std::println("station_people_test passed");
}
