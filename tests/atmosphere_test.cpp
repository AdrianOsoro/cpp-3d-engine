// The rules of sound, weather and light, without a server.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>

#include "check.hpp"
#include "life/atmosphere.hpp"
#include "life/census.hpp"
#include "life/life.hpp"

namespace {

using namespace sense;
using Scene = sense::Scene;
using Answers = sense::Answers;
using Orders = sense::Orders;

constexpr double kStep = 0.1;

sense::Sound sound(std::string name, double volume, double pitch = 1) {
    return {"A", std::move(name), sense::Slider::ambient, static_cast<float>(volume), static_cast<float>(pitch), {}, 0};
}

void mixer_keeps_to_its_rules() {
    const Voice& bell = voice("block.bell.use");
    CHECK(loudness(bell, 1, 0) == 1 && loudness(bell, 1, 96) == 0.5 && loudness(bell, 1, 193) == 0);
    CHECK(std::abs(loudness(voice("block.wood.hit"), 0.5, 8) - 0.25) < 1e-9);
    CHECK(loudness(voice("entity.minecart.inside"), 0.1, 500) == 0.1);  // stereo: the same everywhere
    CHECK(throws<std::out_of_range>([] { voice("no.such.sound"); }));

    // What cannot be heard is not sent, and costs nothing.
    Mixer mixer;
    CHECK(!mixer.offer(sound("block.wood.hit", 1), 17, Rank::ordinary, 1));
    CHECK(mixer.held_back() == 0);

    // However much is offered, the rate stays below the limit, and something is left for a siren.
    Mixer::Rules rules;
    rules.per_second = 5;
    Mixer busy(rules);
    int played = 0, signals = 0;
    const std::array<std::string, 4> names{"block.wood.hit", "block.metal.hit", "block.stone.hit", "entity.frog.ambient"};
    for (int i = 0; i < 6000; ++i) {
        const double now = i * 0.01;
        played += busy.offer(sound(names[static_cast<std::size_t>(i) % 4], 0.2), 5, i % 2 == 0 ? Rank::ordinary : Rank::backdrop, now) ? 1 : 0;
        if (i % 1000 == 999) {
            signals += busy.offer(sound("block.note_block.trumpet", 1), 5, Rank::signal, now) ? 1 : 0;
        }
        CHECK(busy.sounding(now) < rules.loudest + 1.01);
    }
    CHECK(played <= 60 * rules.per_second + rules.at_once && played > 150);
    CHECK(signals == 6);

    // Loud things leave no room for more, and the same sound does not start twice at once.
    Mixer loud;
    int together = 0;
    for (int i = 0; i < 6; ++i) {
        together += loud.offer(sound(names[static_cast<std::size_t>(i) % 4], 1), 0, Rank::ordinary, 1) ? 1 : 0;
    }
    CHECK(together == 2);
    Mixer twice;
    CHECK(twice.offer(sound("block.wood.hit", 0.2), 0, Rank::ordinary, 1));
    CHECK(!twice.offer(sound("block.wood.hit", 0.2), 0, Rank::ordinary, 1.05));
}

void weather_suits_the_climate() {
    const Fronts fronts(1);
    for (const Climate climate : {Climate::mild, Climate::dry, Climate::cold}) {
        std::array<int, 4> seen{};
        int changes = 0, last = -1;
        constexpr int kHours = 24 * 400;
        for (int i = 0; i < kHours; ++i) {
            const Weather w = fronts.at(300, -200, i * kTicksPerHour, climate);
            CHECK(w.fall >= 0 && w.fall <= 1 && w.wind >= 0 && w.wind <= 1 && w.outdoors() > 0 && w.outdoors() <= 1);
            CHECK(w.wet() == (w.fall > 0) && w.snow == (w.wet() && climate == Climate::cold));
            const int sky = static_cast<int>(w.sky);
            ++seen[static_cast<std::size_t>(sky)];
            changes += sky != last ? 1 : 0;
            last = sky;
        }
        std::println("climate {}: clear {:.0f}%, cloudy {:.0f}%, rain {:.0f}%, storm {:.1f}%; the sky changes {:.1f} times a day", static_cast<int>(climate), 100.0 * seen[0] / kHours, 100.0 * seen[1] / kHours,
                     100.0 * seen[2] / kHours, 100.0 * seen[3] / kHours, changes / 400.0);
        const auto& wanted = Fronts::kShares[static_cast<std::size_t>(climate)];
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(std::abs(static_cast<double>(seen[i]) / kHours - wanted[i]) < 0.09);
        }
        CHECK(changes / 400.0 < 8);
    }
    // Two people near each other stand in the same rain, nearly always.
    int differ = 0;
    for (int i = 0; i < 2000; ++i) {
        differ += fronts.at(0, 0, i * 500.0, Climate::mild).wet() != fronts.at(60, 40, i * 500.0, Climate::mild).wet() ? 1 : 0;
    }
    CHECK(differ < 60);
    CHECK(hour_of(0) == 6 && hour_of(18000) == 0 && day_of(17999) == 0 && day_of(18000) == 1);
    CHECK(darkness(12) == 0 && darkness(0) == 1 && darkness(23) == 1);
}

void windows_go_dark_bit_by_bit() {
    for (const Room use : {Room::home, Room::work, Room::shop}) {
        std::string line;
        double before = 1, steepest = 0;
        for (double t = 15.75; t < 31.5; t += 0.25) {
            int lit = 0;
            for (int i = 0; i < 4000; ++i) {
                lit += is_lit(use, mix_bits(static_cast<std::uint64_t>(i)), std::fmod(t, 24)) ? 1 : 0;
            }
            const double share = lit / 4000.0;
            steepest = std::max(steepest, before - share);
            before = share;
            if (std::fmod(t, 2) == 1) {
                line += std::format(" {:.0f}h {:.0f}%", std::fmod(t, 24), share * 100);
            }
            CHECK(std::abs(t - 27) > 0.1 || (share > 0.02 && share < 0.35));  // three at night: few, but some
        }
        CHECK(steepest < 0.3);  // not all at once
        CHECK(is_lit(use, 5, 12));
        std::println("lit {}:{}", use == Room::home ? "homes" : use == Room::work ? "offices" : "shops", line);
    }
}

// A world of one kind of chunk, which answers like the plugin.
struct FakeWorld {
    std::map<census::Kind, std::pair<std::uint32_t, std::vector<sense::Cell>>> everywhere;
    std::set<sense::Cell> off;
    sense::Answers answer(const sense::Orders& orders) {
        sense::Answers answers;
        for (const sense::ChunkKey& chunk : orders.searches) {
            sense::Found found{chunk, true, {}};
            found.kinds.resize(census::kinds);
            for (const auto& [kind, what] : everywhere) {
                found.kinds[kind].total = what.first;
                for (const sense::Cell& c : what.second) {
                    found.kinds[kind].cells.push_back({chunk.first * 16 + c.x, c.y, chunk.second * 16 + c.z});
                }
            }
            answers.found.push_back(std::move(found));
        }
        for (const sense::Look& look : orders.looks) {
            CHECK(look.player == "A" && !look.cells.empty() && look.cells.size() <= Windows::kAtOnce);
            for (const sense::Cell& c : look.cells) {
                if (look.block.empty()) {
                    CHECK(off.erase(c) == 1);  // only what was changed is changed back
                } else {
                    CHECK(off.insert(c).second);
                }
            }
        }
        return answers;
    }
};

Scene scene_at(double x, double y, double z) {
    Scene scene;
    scene.viewers.push_back({"A", {x, y, z}, 0, 0});
    scene.is_built = [](double, double) { return true; };
    return scene;
}

void lamps_follow_the_hour() {
    const Atlas atlas(1);
    AirSettings settings;
    settings.weather = false;
    Atmosphere atmosphere(1, atlas, settings);
    FakeWorld world;
    std::vector<sense::Cell> lamps;
    for (int floor = 0; floor < 12; ++floor) {
        lamps.push_back({4, 74 + 4 * floor, 4});
        lamps.push_back({12, 74 + 4 * floor, 12});
    }
    world.everywhere[census::sea_lamps] = {24, lamps};
    world.everywhere[census::glass] = {200, {{0, 72, 4}, {0, 80, 4}, {0, 88, 4}, {0, 96, 4}, {15, 104, 12}, {15, 112, 12}}};
    sense::Answers answers;
    std::size_t noon = 1, night = 0;
    int busiest = 0;
    long looks = 0;
    const auto run = [&](double seconds, double x) {
        for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
            const sense::Orders orders = atmosphere.step(scene_at(x, 72, 8), answers, kStep);
            looks += static_cast<long>(orders.looks.size());
            busiest = std::max(busiest, static_cast<int>(orders.looks.size()));
            answers = world.answer(orders);
        }
    };
    atmosphere.set_clock(6000);
    run(60, 8);
    noon = world.off.size();
    atmosphere.set_clock(20500);  // half past two at night
    run(30, 8);
    night = world.off.size();
    std::println("lamps off: {} at noon, {} at half past two; at most {} messages in a step", noon, night, busiest);
    CHECK(noon == 0 && night > 1000 && busiest <= 4);
    for (const sense::Cell& c : world.off) {
        CHECK(std::hypot(c.x + 0.5 - 8, c.z + 0.5 - 8) >= Windows::kAwake || std::abs(c.y - 73.6) >= 6);  // the room one stands in stays lit
    }
    run(40, 50);  // a walk: what is left behind is put back, what comes near goes dark
    for (const sense::Cell& c : world.off) {
        CHECK(std::hypot(c.x + 0.5 - 50, c.z + 0.5 - 8) <= Windows::kForget);
    }
    atmosphere.set_clock(6000);
    run(30, 50);
    CHECK(world.off.empty());

    // The same without any glass: nobody would see it, so nothing is sent.
    Atmosphere blind(1, atlas, settings);
    world.everywhere.erase(census::glass);
    blind.set_clock(20500);
    answers = {};
    for (int i = 0; i < 300; ++i) {
        const sense::Orders orders = blind.step(scene_at(8, 72, 8), answers, kStep);
        CHECK(orders.looks.empty());
        answers = world.answer(orders);
    }
}

// Listens for a while and counts what arrives.
std::map<std::string, int> listen(Atmosphere& atmosphere, FakeWorld& world, const Scene& scene, double clock, double seconds, int* most_in_a_second = nullptr) {
    std::map<std::string, int> heard;
    sense::Answers answers;
    std::vector<int> each;
    atmosphere.set_clock(clock);
    for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
        if (i % 10 == 0) {
            each.push_back(0);
        }
        const sense::Orders orders = atmosphere.step(scene, answers, kStep);
        for (const sense::Sound& s : orders.sounds) {
            CHECK(s.volume > 0 && s.volume <= 16 && s.pitch >= 0.5F && s.pitch <= 2 && std::isfinite(s.at.x + s.at.y + s.at.z));
            ++heard[s.name];
            ++each.back();
        }
        for (const sense::Particles& p : orders.particles) {
            CHECK(p.count > 0 && p.count <= 500 && p.size >= 0.01F && p.size <= 4);
            ++heard["see " + p.type];
        }
        heard["bursts"] += static_cast<int>(orders.bursts.size());
        answers = world.answer(orders);
    }
    if (most_in_a_second != nullptr) {
        *most_in_a_second = *std::ranges::max_element(each);
    }
    return heard;
}

void every_place_has_its_voice() {
    const Atlas atlas(1);
    AirSettings settings;
    settings.weather = false;
    constexpr double kNoon = 6000, kMidnight = 18000;
    const double country_x = 5 * 512 + 256, country_z = 256;  // region 5,0 holds no city, and is far from Melbourne
    CHECK(!atlas.city(5, 0) && !atlas.city(-1, 0));
    // The same place always sounds the same with the same seed.
    FakeWorld wood;
    wood.everywhere[census::leaves] = {120, {{3, 78, 3}, {10, 79, 12}}};
    wood.everywhere[census::water] = {12, {{8, 70, 8}}};
    const Scene stand = scene_at(country_x, 72, country_z);
    Atmosphere first(1, atlas, settings), second(1, atlas, settings);
    CHECK(listen(first, wood, stand, kNoon, 60) == listen(second, wood, stand, kNoon, 60));

    Atmosphere day(1, atlas, settings), night(1, atlas, settings);
    auto heard = listen(day, wood, stand, kNoon, 180);
    std::println("a wood at noon: {} notes of birds, {} insects, {} frogs, {} of magpies or owls", heard["entity.parrot.ambient"], heard["block.firefly_bush.idle"], heard["entity.frog.ambient"], heard["block.note_block.flute"]);
    CHECK(heard["entity.parrot.ambient"] > 15 && heard["block.firefly_bush.idle"] == 0 && heard["entity.frog.ambient"] == 0 && heard["block.note_block.flute"] == 0);
    CHECK(heard["block.note_block.trumpet"] == 0 && heard["bursts"] == 0);
    heard = listen(night, wood, stand, kMidnight, 180);
    CHECK(heard["entity.parrot.ambient"] == 0 && heard["entity.frog.ambient"] > 10 && heard["block.note_block.flute"] >= 3);
    CHECK(atlas.climate(country_x, country_z) == Climate::cold || heard["block.firefly_bush.idle"] > 5);

    // Round Melbourne: magpies and kookaburras at first light, cicadas on a fine afternoon, neither at night.
    const Scene bush = scene_at(-256, 72, country_z);
    Atmosphere dawn(1, atlas, settings), afternoon(1, atlas, settings), dark(1, atlas, settings);
    heard = listen(dawn, wood, bush, 0, 180);
    CHECK(heard["block.note_block.flute"] > 40 && heard["entity.parrot.ambient"] > 30 && heard["block.firefly_bush.idle"] == 0);
    CHECK(listen(afternoon, wood, bush, 8000, 180)["block.firefly_bush.idle"] > 10);
    CHECK(listen(dark, wood, bush, kMidnight, 180)["block.note_block.flute"] < 15);  // an owl

    // A sound that somebody else makes is passed on, once.
    Scene stop = stand;
    stop.noises = {{"block.bell.use", {country_x + 8, 72, country_z}, 0.8, 1.7, 31}};
    Atmosphere tram(1, atlas, settings);
    const sense::Orders rung = tram.step(stop, {}, kStep);
    CHECK(std::ranges::count_if(rung.sounds, [](const sense::Sound& one) { return one.name == "block.bell.use" && one.follows == 31; }) == 1);

    // A clock strikes the hour: from 11:55 to 12:05 it is twelve strokes, at three at night none.
    FakeWorld tower;
    tower.everywhere[census::bells] = {1, {{8, 110, 8}}};
    Atmosphere church(1, atlas, settings), asleep(1, atlas, settings);
    CHECK(listen(church, tower, stand, 5700, 60)["block.bell.use"] == 12);
    CHECK(listen(asleep, tower, stand, 20900, 60)["block.bell.use"] == 0);

    // A city street in the rush, with everything at once, keeps to the limit.
    const auto site = atlas.city(2, 0);
    CHECK(site.has_value());
    Scene street = scene_at(site->x, site->ground + 1, site->z);
    for (int i = 0; i < 40; ++i) {
        const double at = i * 2.0 - 40;
        street.movers.push_back({static_cast<ThingId>(i + 10), {site->x + at, site->ground + 1.0, site->z + 5}, 1, 0, i % 3 == 0 ? 0.0 : 8.0, i % 5 == 0 ? Engine::heavy : i % 7 == 0 ? Engine::hooves : Engine::car});
        street.people.push_back({site->x + at / 3, site->ground + 1.0, site->z - 6});
    }
    street.movers.front().siren = true;
    street.crossings.push_back({{site->x + 6, site->ground + 1.0, site->z + 6}, true});
    FakeWorld city;
    city.everywhere[census::hearths] = {3, {{4, site->ground + 1, 4}}};
    city.everywhere[census::cakes] = {2, {{12, site->ground + 1, 4}}};
    city.everywhere[census::scaffolds] = {30, {{2, site->ground + 9, 2}}};
    city.everywhere[census::soft_floor] = {90, {{9, site->ground, 9}}};
    city.everywhere[census::falls] = {40, {{8, site->ground + 4, 8}}};
    city.everywhere[census::leaves] = {40, {{6, site->ground + 6, 12}}};
    Atmosphere rush(1, atlas, settings);
    int most = 0;
    heard = listen(rush, city, street, kNoon, 300, &most);
    int all = 0;
    std::string line;
    for (const auto& [name, count] : heard) {
        all += name.starts_with("see ") || name == "bursts" ? 0 : count;
        line += std::format("\n  {:4} {}", count, name);
    }
    std::println("a busy street for 300 s: {:.2f} sounds a second, at most {} in one:{}", all / 300.0, most, line);
    CHECK(all / 300.0 <= settings.sounds_per_second + 0.05 && most <= 17);
    for (const char* name : {"entity.minecart.riding", "entity.minecart.inside", "block.note_block.trumpet", "block.note_block.hat", "entity.villager.ambient", "block.water.ambient", "see splash", "see white_smoke"}) {
        CHECK(heard[name] > 0);
    }

    // Fireworks every third day, in towns, and only for some minutes.
    Atmosphere evening(1, atlas, settings);
    CHECK(listen(evening, city, scene_at(site->x, site->ground + 1, site->z), 2 * kTicksPerDay + 14500, 60)["bursts"] > 15);
    CHECK(listen(evening, city, scene_at(site->x, site->ground + 1, site->z), 3 * kTicksPerDay + 14500, 60)["bursts"] == 0);

    settings.volume = 0;
    Atmosphere mute(1, atlas, settings);
    for (const auto& [name, count] : listen(mute, city, street, kNoon, 60)) {
        CHECK(name.starts_with("see ") || name == "bursts");
    }
}

void vehicles_light_up_at_dusk() {
    const Atlas atlas(1);
    AirSettings settings;
    settings.weather = false;
    Atmosphere atmosphere(1, atlas, settings);
    Scene scene = scene_at(0, 80, 0);
    scene.lamps_at_dusk = {5, 6};
    scene.always_lit = {9};
    atmosphere.set_clock(6000);
    CHECK(atmosphere.step(scene, {}, kStep).shine == (std::vector<ThingId>{9}));
    atmosphere.set_clock(16000);
    CHECK(atmosphere.step(scene, {}, kStep).shine == (std::vector<ThingId>{5, 6}));
    CHECK(atmosphere.step(scene, {}, kStep).shine.empty());
    scene.lamps_at_dusk = {6};  // one is gone: nothing may be said about it any more
    atmosphere.set_clock(6000);
    CHECK(atmosphere.step(scene, {}, kStep).dim == (std::vector<ThingId>{6}));
    for (const auto& [name, length, engine] : std::initializer_list<std::tuple<const char*, double, Engine>>{
             {"saloon", 4.2, Engine::car}, {"fire engine", 8, Engine::heavy}, {"bicycle", 2.1, Engine::none}, {"donkey cart", 5.2, Engine::hooves}, {"tractor", 3.6, Engine::tractor}, {"freighter", 30, Engine::ship}, {"fishing boat", 10, Engine::boat}, {"tanker", 14, Engine::heavy}, {"motorcycle", 2.3, Engine::motorcycle}}) {
        CHECK(engine_of(name, length) == engine);
    }
}

}  // namespace

int main() {
    mixer_keeps_to_its_rules();
    weather_suits_the_climate();
    windows_go_dark_bit_by_bit();
    lamps_follow_the_hour();
    every_place_has_its_voice();
    vehicles_light_up_at_dusk();
}
