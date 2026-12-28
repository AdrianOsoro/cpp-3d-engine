// The simulation in bad circumstances: a server that loses things and forgets chunks, players who fly fast, jump to the
// other end of the world, climb to its roof and leave. The orders must stay ones that the plugin accepts, because one
// refused order ends the connection, and with it everything that moves. Memory must not grow with the distance travelled.
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <print>
#include <string>
#include <unistd.h>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"

namespace {

// Limits of the plugin, from PROTOCOL.md.
constexpr std::size_t kMostThings = 2048, kMostEntities = 16384;
constexpr double kLowest = -64, kHighest = 320, kFarthest = 29'999'000;

class UnreliableServer {
public:
    UnreliableServer(const Life& life, std::uint64_t seed, double loss) : life_(life), rng_(seed), loss_(loss) {}

    Answers carry_out(const Orders& orders, std::vector<Viewer> viewers) {
        // Entities disappear with the chunk they were in.
        std::erase_if(things_, [&](const auto&) { return rng_.chance(loss_ / 20); });
        Answers answers;
        answers.viewers = std::move(viewers);
        for (const GroundQuestion& q : orders.questions) {
            CHECK(q.reach >= 0 && q.reach <= 64 && std::abs(double(q.x)) <= kFarthest && std::abs(double(q.z)) <= kFarthest);
            const double land = life_.network().atlas().ground(q.x + 0.5, q.z + 0.5);
            if (rng_.chance(loss_)) {
                answers.grounds.push_back({GroundKind::not_loaded, 0, 0, false, ""});
            } else if (rng_.chance(loss_)) {
                answers.grounds.push_back({GroundKind::none, 0, 0, false, ""});
            } else if (land < 60) {
                answers.grounds.push_back({GroundKind::water, 64, static_cast<int>(64 - land), true, "water"});
            } else {
                answers.grounds.push_back({GroundKind::ground, static_cast<float>(q.y), 0, true, rng_.chance(0.5) ? "white_concrete" : "grass_block"});
            }
        }
        for (const ThingId id : orders.remove) {
            things_.erase(id);
        }
        const auto make = [&](ThingId id, const Spot& at, std::size_t entities) {
            const bool works = !rng_.chance(loss_);
            if (works) {
                CHECK(things_.emplace(id, Thing{at, entities}).second);  // the plugin refuses an id that is in use
            }
            return works;
        };
        for (const SpawnModel& m : orders.models) {
            CHECK(m.model < life_.fleet().models.size());
            check_place(m.at);
            CHECK(std::isfinite(m.yaw) && std::isfinite(m.pitch));
            answers.models.push_back(make(m.id, m.at, life_.fleet().models[m.model].parts.size()));
        }
        for (const SpawnMob& m : orders.mobs) {
            check_place(m.at);
            CHECK(std::isfinite(m.yaw));
            answers.mobs.push_back(make(m.id, m.at, 1));
        }
        for (const Step& s : orders.steps) {
            check_place(s.to);
            CHECK(std::isfinite(s.yaw) && std::isfinite(s.pitch));
            answers.steps.push_back(go(s.id, s.to) && !rng_.chance(loss_ / 20));
        }
        for (const Walk& w : orders.walks) {
            check_place(w.to);
            CHECK(w.speed > 0 && w.speed <= 4);
            answers.walks.push_back(!rng_.chance(loss_) && go(w.id, w.to));  // it arrives at once
        }
        for (const ThingId id : orders.where) {
            const auto found = things_.find(id);
            answers.places.push_back(found == things_.end() ? Whereabouts{} : Whereabouts{Presence::there, found->second.at});
        }
        std::size_t entities = 0;
        for (const auto& [id, thing] : things_) {
            entities += thing.entities;
        }
        most_things = std::max(most_things, things_.size());
        most_entities = std::max(most_entities, entities);
        CHECK(things_.size() <= kMostThings && entities <= kMostEntities);
        return answers;
    }

    std::size_t left() const { return things_.size(); }
    std::size_t most_things = 0, most_entities = 0;

private:
    struct Thing {
        Spot at;
        std::size_t entities;
    };

    bool go(ThingId id, const Spot& to) {
        const auto found = things_.find(id);
        if (found != things_.end()) {
            found->second.at = to;
        }
        return found != things_.end();
    }

    static void check_place(const Spot& at) {
        CHECK(std::abs(at.x) <= kFarthest && std::abs(at.z) <= kFarthest);
        if (!(at.y >= kLowest && at.y < kHighest)) {
            std::println(stderr, "ordered to {} {} {}", at.x, at.y, at.z);
        }
        CHECK(at.y >= kLowest && at.y < kHighest);
    }

    const Life& life_;
    Rng rng_;
    double loss_;
    std::map<ThingId, Thing> things_;
};

double megabytes_in_use() {
    std::ifstream file("/proc/self/statm");
    long all = 0, resident = 0;
    file >> all >> resident;
    return static_cast<double>(resident) * static_cast<double>(::sysconf(_SC_PAGESIZE)) / 1e6;
}

void nothing_impossible_is_ordered(std::uint64_t seed, double loss) {
    Life life(seed);
    UnreliableServer server(life, seed + 100, loss);
    Rng rng(seed);
    Answers answers;
    std::vector<Viewer> players;
    for (int step = 0; step < 1500; ++step) {
        if (step % 150 == 0) {
            players.clear();
            for (int i = rng.pick(step == 0 ? 1 : 0, 5); i > 0; --i) {
                const double far = rng.chance(0.2) ? 29'000'000 : rng.chance(0.5) ? 1500 : 200;
                players.push_back({"player" + std::to_string(i), {rng.range(-far, far), rng.range(-200, 600), rng.range(-far, far)}, static_cast<float>(rng.range(-180, 180)), 0});
            }
        }
        for (Viewer& p : players) {
            p.at.x += 3;  // 30 blocks a second: flying fast
        }
        life.set_busyness(rng.chance(0.02) ? 0.2 : 1);
        answers = server.carry_out(life.step(answers), players);
    }
    for (int step = 0; step < 3; ++step) {
        answers = server.carry_out(life.step(answers), {});
    }
    std::println("seed {}, losing {}: at most {} things of {} entities; {} left when nobody is there", seed, loss, server.most_things, server.most_entities, server.left());
    CHECK(server.left() == 0);
}

// One long flight in a straight line. Reports how memory and the time for a step develop.
void a_long_journey(int regions) {
    Life life(1);
    UnreliableServer server(life, 7, 0);
    Answers answers;
    const int steps_each = 60;
    double early_memory = 0, early_time = 0, memory = 0, time = 0;
    for (int region = 0; region < regions; ++region) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < steps_each; ++i) {
            const Viewer player{"traveller", {(region + static_cast<double>(i) / steps_each) * 512, 100, 700}, 0, 0};
            answers = server.carry_out(life.step(answers), {player});
        }
        time = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / steps_each;
        memory = megabytes_in_use();
        if (region == regions / 4) {
            early_memory = memory;
            early_time = time;
        }
        if (region % std::max(1, regions / 8) == 0) {
            std::println("  after {} regions: {:.0f} MB, {:.2f} ms a step", region, memory, time);
        }
    }
    std::println("a journey of {} regions: {:.1f} MB more for each region, steps of {:.2f} ms early and {:.2f} ms late", regions, (memory - early_memory) / (regions - regions / 4), early_time, time);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        a_long_journey(std::stoi(argv[1]));
        return 0;
    }
    nothing_impossible_is_ordered(1, 0);
    nothing_impossible_is_ordered(2, 0.05);
    nothing_impossible_is_ordered(3, 0.4);
}
