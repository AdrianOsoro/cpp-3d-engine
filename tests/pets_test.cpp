// Pets in the simulation, with a stand-in for the server: leads, crossings, limits, and nobody left behind.
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "life/life.hpp"
#include "life/pets.hpp"
#include "life/places.hpp"
#include "metro/pets.hpp"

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
    pets::Pets& own() const { return dynamic_cast<pets::Pets&>(*life.parts().front()); }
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

// Every place for pets has its animals, inside its bounds; at night and in rain most of them are gone.
void gardens_and_dog_parks(const Atlas& atlas, const CitySite& city) {
    using metro::pets::Kind;
    const auto places = metro::pets::places(city, atlas.seed());
    std::set<Kind> seen;
    int fetched = 0;
    for (const Kind kind : {Kind::dog_park, Kind::cat, Kind::dog, Kind::rabbits, Kind::tortoise, Kind::parrot, Kind::fish, Kind::puppies, Kind::shelter_dogs}) {
        const auto place = std::ranges::find(places, kind, &metro::pets::Place::kind);
        if (place == places.end()) {
            std::println("this city has no place of kind {}", static_cast<int>(kind));
            continue;
        }
        Run run(1);
        const Spot middle{(place->x0 + place->x1) / 2.0, place->y, (place->z0 + place->z1) / 2.0};
        // From far enough away that they may appear; then stay.
        const Spot at{middle.x + 45, middle.y, middle.z};
        std::set<ThingId> toys;
        int here = 0;
        for (int i = 0; i < 2500; ++i) {
            run.step(at);
            for (const auto& [index, yard] : run.pets().yards().yards()) {
                const auto inside = [&](const pets::Puppet& pet) {
                    CHECK(run.server.mobs.contains(pet.id));
                    CHECK(pet.at.x > yard.place.x0 - 0.6 && pet.at.x < yard.place.x1 + 1.6 && pet.at.z > yard.place.z0 - 0.6 && pet.at.z < yard.place.z1 + 1.6);
                };
                for (const pets::Resident& r : yard.residents) {
                    inside(r.self);
                    seen.insert(yard.place.kind);
                }
                for (const pets::Regular& r : yard.regulars) {
                    inside(r.person.self);
                    seen.insert(yard.place.kind);
                    if (r.toy != 0) {
                        toys.insert(r.toy);
                    }
                }
                here += i == 2499 && yard.place.kind == kind ? static_cast<int>(yard.residents.size() + yard.regulars.size()) : 0;
            }
            CHECK(run.pets().walked().count() + run.pets().yards().count() <= run.life.limits().all_pets);
        }
        fetched += static_cast<int>(toys.size());
        const int by_day = run.pets().yards().count();
        run.server.raining = true;
        for (int i = 0; i < 1500; ++i) {
            run.step(at);
        }
        int out = 0;
        for (const auto& [index, yard] : run.pets().yards().yards()) {
            const bool stays_out = yard.place.kind == Kind::dog_park || yard.place.kind == Kind::cat;
            out += stays_out ? static_cast<int>(yard.residents.size() + yard.regulars.size()) : 0;
        }
        std::println("kind {}: {} there, {} in all yards near by; in the rain {}, of them {} cats and dogs in the park that should have gone; {} throws", static_cast<int>(kind), here, by_day, run.pets().yards().count(), out, toys.size());
        CHECK(here > 0);
        CHECK(out <= 1);
        for (int i = 0; i < 5; ++i) {
            run.step({at.x, at.y, at.z + 3000});
        }
        CHECK(run.pets().yards().count() == 0);
        for (const auto& [id, thing] : run.server.mobs) {
            CHECK(!is_pet(thing.mob) || thing.mob.at.z > at.z + 1000);
        }
    }
    CHECK(fetched > 5);
    CHECK(seen.contains(Kind::dog_park) && seen.contains(Kind::cat) && seen.contains(Kind::dog));
}

// A player takes a puppy home: it follows, waits, gets a name, and is there again after a restart.
void a_player_adopts(const Atlas& atlas, const CitySite& city) {
    using What = pets::Deed::What;
    const auto places = metro::pets::places(city, atlas.seed());
    const auto shop = std::ranges::find(places, metro::pets::Kind::puppies, &metro::pets::Place::kind);
    CHECK(shop != places.end());
    Run run(1);
    Spot me{shop->x0 + 30.0, shop->y, shop->z0 + 0.0};
    const auto animal = [&]() -> const pets::Resident* {
        for (const auto& [index, yard] : run.pets().yards().yards()) {
            if (yard.place.kind == metro::pets::Kind::puppies && !yard.residents.empty()) {
                return &yard.residents.front();
            }
        }
        return nullptr;
    };
    for (int i = 0; i < 300 && animal() == nullptr; ++i) {
        run.step(me);
    }
    CHECK(animal() != nullptr);
    const ThingId id = animal()->self.id;
    pets::Adoption& own = run.own().adoption();
    own.hear({What::picks, "someone", pets::kFirstMenu, 0});  // nothing was offered: nothing happens
    own.hear({What::clicks, "someone", 999'999});             // not one of ours
    run.step(me);
    CHECK(own.all().empty() && own.take_replies().empty() && own.take_offers().empty());
    own.hear({What::clicks, "someone", id});
    run.step(me);
    CHECK(own.take_offers().size() == 1);
    own.hear({What::picks, "someone", pets::kFirstMenu, 0});
    own.hear({What::types, "someone", 0, 0, false, "name  Sir |Barks=a;lot"});
    run.step(me);
    CHECK(own.all().size() == 1 && own.all().front().name == "Sir Barksalot");
    CHECK(!own.take_replies().empty());
    CHECK(!run.server.mobs.contains(id));
    // It keeps up on foot, and appears beside its owner after a leap.
    for (int i = 0; i < 600; ++i) {
        me.x += i < 300 ? 0.4 : 0;
        me.z += i == 400 ? 700 : 0;
        run.step(me);
        if (i % 100 == 99) {
            CHECK(own.count() == 1 && pets::distance(own.all().front().self.at, me) < 12);
        }
    }
    const ThingId mine = own.all().front().self.id;
    own.hear({What::clicks, "another", mine});
    run.step(me);
    CHECK(!own.all().front().stays);  // only its owner has a say
    own.hear({What::clicks, "someone", mine});
    run.step(me);
    run.step(me);
    CHECK(own.all().front().stays && run.server.mobs.at(mine).state.posture == Posture::sit);
    const Spot waits = own.all().front().at, far{me.x + 400, me.y, me.z};
    for (int i = 0; i < 50; ++i) {
        run.step(far);
    }
    CHECK(own.count() == 0 && own.all().front().at == waits);

    Run again(2);
    CHECK(again.own().remember(run.own().keep()));
    for (int i = 0; i < 20; ++i) {
        again.step(me);
    }
    CHECK(again.pets().adoption().count() == 1 && again.pets().adoption().all().front().name == "Sir Barksalot" && pets::distance(again.pets().adoption().all().front().at, waits) < 0.1);
    again.own().adoption().hear({What::types, "someone", 0, 0, false, "call"});
    again.own().adoption().hear({What::types, "someone", 0, 0, false, "rehome nobody"});
    again.step(me);
    CHECK(again.pets().adoption().all().size() == 1 && !again.pets().adoption().all().front().stays);
    again.own().adoption().hear({What::types, "someone", 0, 0, false, "rehome sir barksalot"});
    again.step(me);
    again.step(me);
    CHECK(again.pets().adoption().all().empty());
    CHECK(std::ranges::none_of(again.server.mobs, [](const auto& entry) { return entry.second.mob.options.contains("Barksalot"); }));
}

void names_and_files() {
    CHECK(pets::clean_name("  Rex ") == "Rex" && pets::clean_name("|;=\n").empty() && pets::clean_name("abcdefghijklmnopqrstuvwxyz").size() == 16);
    pets::Adoption own;
    const std::string good = "someone|wolf|variant=pale;collar=red|Rex|stays|1.50|64.00|-3.25\nsomeone|parrot|variant=red|Kiwi|comes|0.00|0.00|0.00\n";
    CHECK(own.read(good) && own.all().size() == 2 && own.to_text() == good);
    for (const char* bad : {"someone|wolf|x|Rex|stays|1|2", "someone|dragon|x|Rex|stays|1|2|3", "someone|wolf|x|Rex|sits|1|2|3", "someone|wolf|x|R=x|stays|1|2|3", "someone|wolf|x|Rex|stays|1|2|a", "|wolf|x|Rex|stays|1|2|3"}) {
        CHECK(!own.read(bad) && own.all().size() == 2);
    }
    CHECK(own.read("") && own.all().empty());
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
    gardens_and_dog_parks(atlas, city);
    a_player_adopts(atlas, city);
    names_and_files();
}
