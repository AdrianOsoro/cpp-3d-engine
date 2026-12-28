// Pets in the simulation, with a stand-in for the server: leads, crossings, limits, and nobody left behind.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "check.hpp"
#include "life/life.hpp"
#include "life/pets.hpp"
#include "life/places.hpp"

namespace {

constexpr double kLongestLead = 3.6;   // a horse is led at 2.1; the game itself lets a lead go at 12
constexpr double kGrace = 1.5;         // seconds after its owner has left a crossing

bool is_pet(const SpawnMob& mob) { return mob.type == "wolf" || mob.type == "parrot" || mob.type == "horse" || mob.type == "cat"; }

// Flat ground with a lamp post now and then, and a list of what exists.
struct Server {
    struct Thing {
        SpawnMob mob;
        PetState state{};
    };
    std::map<ThingId, Thing> mobs;
    std::set<ThingId> models;
    double hour = 12;
    bool raining = false;

    Answers carry_out(const Orders& orders, const Viewer& viewer) {
        Answers answers;
        answers.viewers = {viewer};
        answers.hour = hour;
        answers.raining = raining;
        for (const GroundQuestion& q : orders.questions) {
            const bool post = q.reach == 1 && hash_at(3, q.x, 0, q.z) % 9 == 0;
            answers.grounds.push_back(post ? Ground{} : Ground{GroundKind::ground, static_cast<float>(q.y), 0, true, "grass_block"});
        }
        for (const ThingId id : orders.remove) {
            CHECK(mobs.erase(id) + models.erase(id) == 1);
        }
        for (const SpawnModel& m : orders.models) {
            CHECK(models.insert(m.id).second);
        }
        for (const SpawnMob& m : orders.mobs) {
            CHECK(mobs.emplace(m.id, Thing{m}).second);
        }
        for (const Step& s : orders.steps) {
            if (const auto mob = mobs.find(s.id); mob != mobs.end()) {
                mob->second.mob.at = s.to;
            } else {
                CHECK(models.contains(s.id));
            }
        }
        for (const Walk& w : orders.walks) {
            mobs.at(w.id).mob.at = w.to;
        }
        for (const PetState& p : orders.pets) {
            CHECK(p.holder == 0 || mobs.contains(p.holder));
            mobs.at(p.id).state = p;
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({mobs.contains(id) ? Presence::there : Presence::gone, mobs.contains(id) ? mobs.at(id).mob.at : Spot{}});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        answers.walks.assign(orders.walks.size(), true);
        return answers;
    }
};

struct Run {
    Life life;
    Server server;
    Answers answers;
    explicit Run(std::uint64_t seed, Limits limits = {}) : life(seed, limits) {}
    Orders step(const Spot& at) {
        const Orders orders = life.step(answers);
        answers = server.carry_out(orders, {"someone", at, 0, 0});
        return orders;
    }
    const pets::Pets& pets() const { return dynamic_cast<const pets::Pets&>(*life.parts().front()); }
};

bool on_city_road(const Spot& p) {
    for (const double v : {p.x, p.z}) {
        const double inside = v - std::floor(v / region_size) * region_size - streets::centre;
        const int line = static_cast<int>(std::lround(inside / streets::spacing)) * streets::spacing;
        if (line >= streets::first && line <= streets::last && std::abs(inside - line) < streets::edge(streets::is_boulevard(line))) {
            return true;
        }
    }
    return false;
}

void dogs_keep_to_their_owners(const char* name, const Spot& at, std::uint64_t seed, bool city) {
    Run run(seed);
    double longest = 0;
    int sniffs = 0, meets = 0, sat = 0, crossed = 0, most = 0, on_road = 0;
    std::map<ThingId, double> last_crossing;
    std::map<ThingId, pets::Party::Doing> doing;
    std::set<ThingId> owners, walkers;
    for (int i = 0; i < 6000; ++i) {
        run.step(at);
        std::map<ThingId, const Passerby*> here;
        for (const Passerby& w : run.life.walkers()) {
            here[w.id] = &w;
            walkers.insert(w.id);
            if (run.life.walkways().all()[static_cast<std::size_t>(w.way)].junction >= 0) {
                last_crossing[w.id] = run.life.time();
            }
        }
        std::size_t pets = 0;
        for (const auto& [owner, party] : run.pets().walked().parties()) {
            CHECK(here.contains(owner));
            owners.insert(owner);
            for (const pets::Walked& pet : party.pets) {
                ++pets;
                CHECK(run.server.mobs.contains(pet.self.id));
                const double away = pets::distance(pet.self.at, here[owner]->pose.at);
                longest = std::max(longest, away);
                const auto crossing = last_crossing.find(owner);
                const bool may = crossing != last_crossing.end() && run.life.time() - crossing->second < kGrace;
                if (city && pet.what.manner == pets::Manner::lead && here[owner]->setting == Setting::city && on_city_road(pet.self.at)) {
                    ++crossed;
                    if (!may && ++on_road < 5) {
                        const Passerby& w = *here[owner];
                        const Walkway& way = run.life.walkways().all()[static_cast<std::size_t>(w.way)];
                        std::println("on the road at {:.1f} {:.1f}, owner at {:.1f} {:.1f}, {:.1f} along a way from {:.1f} {:.1f} to {:.1f} {:.1f}, direction {}, since crossing {:.1f}, doing {}", pet.self.at.x, pet.self.at.z, w.pose.at.x, w.pose.at.z,
                                     w.along, way.path.points.front().x, way.path.points.front().z, way.path.points.back().x, way.path.points.back().z, w.direction, crossing == last_crossing.end() ? -1 : run.life.time() - crossing->second, static_cast<int>(party.doing));
                    }
                }
                CHECK(run.server.mobs.at(pet.self.id).state.posture == pet.self.posture);
                CHECK(pet.what.manner == pets::Manner::shoulder || run.server.mobs.at(pet.self.id).state.holder == owner);
                sat += pet.self.posture == Posture::sit ? 1 : 0;
            }
            if (doing[owner] != party.doing) {
                doing[owner] = party.doing;
                sniffs += party.doing == pets::Party::Doing::sniffs ? 1 : 0;
                meets += party.doing == pets::Party::Doing::meets ? 1 : 0;
            }
        }
        most = std::max(most, static_cast<int>(pets));
        // Every animal on a lead belongs to somebody who is there.
        for (const auto& [id, thing] : run.server.mobs) {
            CHECK(thing.state.holder == 0 || run.server.mobs.contains(thing.state.holder));
        }
    }
    std::println("{}: {} of {} walkers with pets, at most {} at once; longest lead {:.2f}; {} sniffs, {} dogs' greetings, {} steps sitting, {} on crossings; {}", name, owners.size(), walkers.size(), most, longest, sniffs,
                 meets / 2, sat, crossed, run.life.summary());
    CHECK(longest < kLongestLead);
    CHECK(on_road == 0);
    CHECK(most <= run.life.limits().pets);
    if (city) {
        const double share = static_cast<double>(owners.size()) / static_cast<double>(walkers.size());
        CHECK(share > 0.08 && share < 0.25);
        CHECK(sniffs > 10 && meets > 2 && sat > 100 && crossed > 50);
    }
    // When the player goes far away, everything goes.
    for (int i = 0; i < 5; ++i) {
        run.step({at.x, at.y, at.z + 3000});
    }
    CHECK(run.pets().walked().parties().empty());
    for (const auto& [id, thing] : run.server.mobs) {
        CHECK(!is_pet(thing.mob) || thing.state.holder == 0);
    }
}

void few_go_out_at_night_or_in_rain(const Spot& at) {
    const auto owners = [&](double hour, bool raining) {
        Run run(1);
        run.server.hour = hour;
        run.server.raining = raining;
        run.answers.hour = hour;
        run.answers.raining = raining;
        for (int i = 0; i < 400; ++i) {
            run.step(at);
        }
        return static_cast<int>(run.pets().walked().parties().size());
    };
    const int day = owners(12, false), night = owners(1, false), rain = owners(12, true);
    std::println("owners with a pet by day {}, at night {}, in rain {}", day, night, rain);
    CHECK(day > 6 && night * 3 < day && rain * 3 < day);
}

void a_small_limit_is_kept(const Spot& at) {
    Limits limits;
    limits.pets = 5;
    Run run(1, limits);
    for (int i = 0; i < 1500; ++i) {
        run.step(at);
        CHECK(run.pets().walked().count() <= 5);
    }
    CHECK(run.pets().walked().count() > 0);
}

void a_lost_dog_does_not_come_back(const Spot& at) {
    Run run(1);
    while (run.pets().walked().parties().empty()) {
        run.step(at);
    }
    const auto& [owner, party] = *run.pets().walked().parties().begin();
    const ThingId who = owner, dog = party.pets.front().self.id;
    const Orders orders = run.life.step(run.answers);
    run.answers = run.server.carry_out(orders, {"someone", at, 0, 0});
    const auto step = std::ranges::find(orders.steps, dog, &Step::id);
    CHECK(step != orders.steps.end());
    run.answers.steps[static_cast<std::size_t>(step - orders.steps.begin())] = false;
    for (int i = 0; i < 20; ++i) {
        run.step(at);
        CHECK(!run.pets().walked().parties().contains(who));
        CHECK(!run.server.mobs.contains(dog));
    }
}

void the_same_seed_gives_the_same(const Spot& at) {
    Run a(7), b(7);
    std::size_t orders = 0;
    for (int i = 0; i < 1200; ++i) {
        const Orders x = a.step(at), y = b.step(at);
        CHECK(x.mobs.size() == y.mobs.size() && x.steps.size() == y.steps.size() && x.pets.size() == y.pets.size() && x.remove == y.remove);
        for (std::size_t n = 0; n < x.mobs.size(); ++n) {
            CHECK(x.mobs[n].id == y.mobs[n].id && x.mobs[n].options == y.mobs[n].options && x.mobs[n].at == y.mobs[n].at);
        }
        for (std::size_t n = 0; n < x.steps.size(); ++n) {
            CHECK(x.steps[n].id == y.steps[n].id && x.steps[n].to == y.steps[n].to && x.steps[n].yaw == y.steps[n].yaw);
        }
        for (std::size_t n = 0; n < x.pets.size(); ++n) {
            CHECK(x.pets[n].id == y.pets[n].id && x.pets[n].posture == y.pets[n].posture && x.pets[n].holder == y.pets[n].holder);
        }
        orders += x.pets.size();
    }
    CHECK(orders > 20);
}

}  // namespace

int main() {
    const Atlas atlas(1);
    const CitySite city = *atlas.city(2, 0);
    const Spot street{city.x + 40.0, city.ground + 1.0, city.z + 6.0};
    dogs_keep_to_their_owners("city", street, 1, true);
    dogs_keep_to_their_owners("city's edge", {city.x + 150.0, city.ground + 1.0, city.z + 100.0}, 2, false);
    for (int r = 1; r < 8; ++r) {
        if (const auto village = atlas.village(r, 1)) {
            dogs_keep_to_their_owners("village", {village->x + 0.0, atlas.ground(village->x, village->z) + 1, village->z + 0.0}, 1, false);
            break;
        }
    }
    few_go_out_at_night_or_in_rain(street);
    a_small_limit_is_kept(street);
    a_lost_dog_does_not_come_back(street);
    the_same_seed_gives_the_same(street);
}
