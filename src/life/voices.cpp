// Every sound and sight of the atmosphere: when it is heard, how loud, and which sound of the game stands for it. The
// game has no city sounds, so many are chosen for how they were recorded, not for what they are called.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "life/atmosphere.hpp"

namespace sense {

namespace {

using sense::Place;
using sense::Slider;

// Numbers that tell the voices apart in Ear::next.
enum VoiceId : long {
    hum = 1, wind, rustle, birds, crickets, grass_insects, owl, frogs, desert,
    surf, surf_hiss, falling_water, gulls, ship_horn, paddles,
    horn, crossing, murmur, playground, stall, cafe, site, thunder, lightning,
    mist, steam, tower_steam, breath, snowfall, leaf_fall, fireflies, spray, rocket,
    magpie, kookaburra, cicadas,
    engines = 1'000'000, sirens = 2'000'000'000L, dust = 6'000'000'000L,  // plus the id of the vehicle
};

double away(const Place& a, const Spot& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
Place place(const Spot& s, double up = 0) { return {s.x, s.y + up, s.z}; }

// The nearest few, so that one of them can be picked.
const Place* nearest(const std::vector<Place>& places, const Spot& to, double within) {
    const Place* best = nullptr;
    for (const Place& p : places) {
        if (away(p, to) < within) {
            within = away(p, to);
            best = &p;
        }
    }
    return best;
}

const Place* any_within(const std::vector<Place>& places, const Spot& to, double within, Rng& rng) {
    const Place* chosen = nullptr;
    int seen = 0;
    for (const Place& p : places) {
        if (away(p, to) < within && rng.pick(0, seen++) == 0) {
            chosen = &p;
        }
    }
    return chosen;
}

// The game lets a quiet sound die away within 16 blocks, so a bird three gardens on could only be heard by being loud. What
// is farther away than this is played from this close instead, in the same direction, and softer the farther it is.
struct Carried {
    Place at;
    double share;  // of the volume
};

Carried carry(const Place& from, const Spot& to, double reach) {
    constexpr double kClose = 8;
    const double d = away(from, to);
    if (d <= kClose) {
        return {from, 1};
    }
    const double t = kClose / d;
    return {{lerp(to.x, from.x, t), lerp(to.y, from.y, t), lerp(to.z, from.z, t)}, std::max(0.0, 1 - (d - kClose) / (reach - kClose))};
}

double semitones(double steps) { return std::exp2(steps / 12); }

// A kookaburra begins low and slow, bursts out laughing, and runs down again: length and pitch of each note.
constexpr std::array<std::array<double, 2>, 13> kLaugh{{{0.3, 0.62}, {0.3, 0.64}, {0.2, 0.7}, {0.2, 0.8}, {0.2, 1.05}, {0.2, 0.92}, {0.2, 1.12}, {0.2, 0.96}, {0.2, 1.14}, {0.2, 0.9}, {0.2, 0.78}, {0.3, 0.7}, {0.3, 0.62}}};

bool is_sunday(long day) { return day % 7 == 6; }

}  // namespace

// ---- What is always there: the hum of a city, wind ----

void Atmosphere::backdrop(Ear& ear) {
    const Around& a = ear.around;
    const double night = dark();
    if (a.town > 0.12 && due(ear, hum, 9)) {
        // The inside of a rolling minecart at half speed: a low rumble from nowhere in particular.
        say(ear, "entity.minecart.inside", Slider::ambient, 0.075 * a.town * lerp(1, 0.55, night), 0.5, place(ear.at), Rank::backdrop);
    }
    const double height = smoothstep(105, 170, ear.at.y);
    const double blow = a.weather.wind * (0.05 + 0.2 * std::max(height, a.rock)) * lerp(1, 0.6, a.town);
    if (blow > 0.02 && due(ear, wind, 8)) {
        say(ear, "item.elytra.flying", Slider::weather, blow, rng_.range(0.5, 0.75), place(ear.at), Rank::backdrop);
    }
}

// ---- Birds, insects, leaves ----

void Atmosphere::nature(Ear& ear) {
    const Around& a = ear.around;
    const double night = dark(), h = hour();
    const bool calm = !a.weather.wet(), mild = a.climate != Climate::cold;
    if (!a.trees.empty() && a.weather.wind > 0.25 && due(ear, rustle, 4 / a.weather.wind)) {
        if (const Place* tree = any_within(a.trees, ear.at, 26, rng_)) {
            const Carried c = carry(*tree, ear.at, 34);
            say(ear, "block.poplar_leaves.ambient", Slider::ambient, 0.12 * a.weather.wind * c.share, rng_.range(0.85, 1.1), c.at, Rank::backdrop);
        }
    }
    if (a.australia > 0.5) {
        bush(ear);
    }
    if (night < 0.4 && calm && !a.trees.empty()) {
        const double chorus = h < 8.5 ? 1.8 : h > 16.5 ? 1.2 : 0.7;  // loudest at dawn
        if (due(ear, birds, 7 / (chorus * (0.35 + a.woods) * lerp(1, 0.6, a.town)))) {
            if (const Place* tree = any_within(a.trees, ear.at, 34, rng_)) {
                // One bird: a few short notes that rise or fall, then silence.
                const double base = rng_.range(1.45, 1.9), slope = rng_.range(-0.07, 0.07);
                const int notes = rng_.pick(2, 5);
                const Carried c = carry(*tree, ear.at, 45);
                double when = 0;
                for (int i = 0; i < notes; ++i) {
                    say_later(ear, when, "entity.parrot.ambient", Slider::ambient, 0.4 * c.share, base + slope * i, c.at, Rank::ordinary);
                    when += rng_.range(0.16, 0.42);
                }
            }
        }
    }
    if (night > 0.6 && calm && mild && a.town < 0.75 && due(ear, crickets, 10)) {
        // The sound of a firefly bush is a recording of night insects.
        say(ear, "block.firefly_bush.idle", Slider::ambient, 0.055 * (1 - a.town), rng_.range(0.95, 1.05), about(ear.at, 5, 11, -1.5), Rank::backdrop);
    }
    if (night < 0.3 && calm && a.climate == Climate::dry && a.town < 0.5 && due(ear, grass_insects, 16)) {
        say(ear, "block.dry_grass.ambient", Slider::ambient, 0.12, rng_.range(0.95, 1.05), place(ear.at), Rank::backdrop);
    }
    if (a.climate == Climate::dry && a.sandy && a.town < 0.5 && due(ear, desert, 14)) {
        say(ear, "block.sand.idle", Slider::ambient, 0.07 + 0.08 * a.weather.wind, rng_.range(0.85, 1.05), about(ear.at, 4, 12, 0), Rank::backdrop);
    }
    if (night > 0.8 && calm && a.woods > 0.25 && due(ear, owl, 55)) {
        if (const Place* tree = any_within(a.trees, ear.at, 40, rng_)) {
            // Hoo, hoo-hoo.
            const Carried c = carry(*tree, ear.at, 60);
            say_later(ear, 0, "block.note_block.flute", Slider::ambient, 0.8 * c.share, 0.56, c.at, Rank::ordinary);
            say_later(ear, 0.9, "block.note_block.flute", Slider::ambient, 0.8 * c.share, 0.56, c.at, Rank::ordinary);
            say_later(ear, 1.2, "block.note_block.flute", Slider::ambient, 0.7 * c.share, 0.53, c.at, Rank::ordinary);
        }
    }
    if ((night > 0.4 || a.weather.wet()) && mild && !a.ponds.empty() && due(ear, frogs, 4.5)) {
        if (const Place* pond = any_within(a.ponds, ear.at, 28, rng_)) {
            const Carried c = carry(*pond, ear.at, 34);
            say(ear, "entity.frog.ambient", Slider::ambient, 0.7 * c.share, rng_.range(0.85, 1.15), c.at, Rank::ordinary);
        }
    }
}

void Atmosphere::bush(Ear& ear) {
    const Around& a = ear.around;
    const double h = hour();
    if (a.weather.wet() || a.trees.empty()) {
        return;
    }
    // Magpies carol in town and country, most of all in the first hours of the day.
    if (h > 5.2 && h < 19.5 && due(ear, magpie, h < 9 ? 24 : 70)) {
        if (const Place* tree = any_within(a.trees, ear.at, 36, rng_)) {
            static constexpr std::array<int, 7> kSteps{0, 3, 5, 7, 10, 12, 15};
            const Carried c = carry(*tree, ear.at, 55);
            int step = rng_.pick(1, 4);
            double when = 0;
            const int notes = rng_.pick(6, 11);
            for (int i = 0; i < notes; ++i) {
                // Two notes that slide into each other sound like the warble; one alone would be a tune.
                const double note = semitones(kSteps[static_cast<std::size_t>(step)] - 4);
                say_later(ear, when, "block.note_block.flute", Slider::ambient, 0.6 * c.share, note, c.at, Rank::ordinary);
                say_later(ear, when + 0.2, "block.note_block.flute", Slider::ambient, 0.45 * c.share, std::min(2.0, note * semitones(rng_.chance(0.5) ? 2 : -3)), c.at, Rank::ordinary);
                step = std::clamp(step + rng_.pick(-3, 3), 0, static_cast<int>(kSteps.size()) - 1);
                when += rng_.chance(0.25) ? 0.6 : 0.4;
            }
        }
    }
    // Kookaburras laugh at first and last light, where there are tall trees.
    const bool first_or_last_light = (h > 5 && h < 7.5) || (h > 17.5 && h < 19.5);
    if (a.town < 0.6 && a.woods > 0.1 && h > 5 && h < 19.5 && due(ear, kookaburra, first_or_last_light ? 45 : 240)) {
        if (const Place* tree = any_within(a.trees, ear.at, 44, rng_)) {
            const Carried c = carry(*tree, ear.at, 70);
            double when = 0;
            for (const auto& [length, pitch] : kLaugh) {
                say_later(ear, when, "entity.parrot.ambient", Slider::ambient, 1.3 * c.share, pitch, c.at, Rank::ordinary);
                when += length;
            }
        }
    }
    // Cicadas drone through hot afternoons: the insects of the night, an octave higher.
    if (h > 10 && h < 19 && a.weather.sky == Sky::clear && due(ear, cicadas, 9)) {
        if (const Place* tree = any_within(a.trees, ear.at, 18, rng_)) {
            const Carried c = carry(*tree, ear.at, 26);
            say(ear, "block.firefly_bush.idle", Slider::ambient, 0.07 * lerp(1, 0.4, a.town) * c.share, rng_.range(1.85, 2.0), c.at, Rank::backdrop);
        }
    }
}

// ---- The sea, ponds and falls ----

void Atmosphere::waters(Ear& ear) {
    const Around& a = ear.around;
    const Place* shore = nearest(a.sea, ear.at, 46);
    if (shore != nullptr) {
        const double swell = lerp(0.7, 1.5, a.weather.wind);
        if (due(ear, surf, 5.5 / swell)) {
            // A splash at half speed is a wave that breaks; rain at half speed is the foam that runs back.
            const Carried c = carry({shore->x + rng_.range(-7, 7), shore->y, shore->z + rng_.range(-7, 7)}, ear.at, 60);
            say(ear, "entity.generic.splash", Slider::ambient, 0.4 * swell * c.share, rng_.range(0.5, 0.62), c.at, Rank::ordinary);
            say_later(ear, 1.1, "weather.rain.above", Slider::ambient, 0.4 * swell * c.share, 0.5, c.at, Rank::backdrop);
        }
        if (dark() < 0.4 && a.weather.sky != Sky::storm && due(ear, gulls, 13)) {
            const Carried c = carry(about({shore->x, shore->y, shore->z}, 3, 16, rng_.range(8, 18)), ear.at, 75);
            const double base = rng_.range(1.25, 1.55);
            const int cries = rng_.pick(2, 4);
            for (int i = 0; i < cries; ++i) {
                say_later(ear, 0.55 * i, "entity.dolphin.play", Slider::ambient, 0.7 * c.share, base - 0.05 * i, c.at, Rank::ordinary);
            }
        }
    }
    if (const Place* fall = nearest(a.falls, ear.at, 46)) {
        // A fountain trickles, a waterfall roars.
        const double size = clamp01(a.fall_blocks / 160.0);
        const Carried c = carry(*fall, ear.at, lerp(20, 48, size));
        if (due(ear, falling_water, 2.2)) {
            say(ear, "block.water.ambient", Slider::ambient, lerp(0.5, 1, size) * c.share, lerp(1.1, 0.7, size), c.at, Rank::ordinary);
            if (size > 0.3) {
                say(ear, "weather.rain", Slider::ambient, lerp(0.3, 1, size) * c.share, 0.6, c.at, Rank::backdrop);
            }
        }
    }
}

// ---- Vehicles and ships ----

void Atmosphere::traffic(Ear& ear, const Scene& scene) {
    const Around& a = ear.around;
    std::vector<std::pair<double, const Mover*>> near;
    const Mover* waiting = nullptr;
    for (const Noise& n : scene.noises) {
        say(ear, n.sound, Slider::neutral, n.volume, n.pitch, place(n.at), Rank::signal, n.from);
    }
    for (const Mover& m : scene.movers) {
        const double d = flat(m.at, ear.at);
        if (m.siren && d < 150 && due(ear, sirens + static_cast<long>(m.id), 1.0)) {
            // High, low, high, low.
            ear.next[sirens + static_cast<long>(m.id)] = now_ + 1.2;
            say(ear, "block.note_block.trumpet", Slider::neutral, 7, semitones(5), place(m.at, 2), Rank::signal, m.id);
            say_later(ear, 0.6, "block.note_block.trumpet", Slider::neutral, 7, 1, place(m.at, 2), Rank::signal, m.id);
        }
        if (m.engine == Engine::none || d > 60) {
            continue;
        }
        if ((m.engine == Engine::ship || m.engine == Engine::boat) && d > 25) {
            continue;
        }
        near.emplace_back(d, &m);
        if ((m.engine == Engine::car || m.engine == Engine::heavy) && m.speed < 1.2 && d < 45 && (waiting == nullptr || rng_.chance(0.3))) {
            waiting = &m;
        }
    }
    for (const Mover& m : scene.movers) {
        if (m.engine == Engine::ship && flat(m.at, ear.at) < 140 && due(ear, ship_horn + static_cast<long>(m.id % 7) * 1000, 110)) {
            say(ear, "item.goat_horn.sound.0", Slider::neutral, 9, 0.5, place(m.at, 6), Rank::signal, m.id);
        }
    }
    std::ranges::sort(near, {}, &std::pair<double, const Mover*>::first);
    constexpr std::size_t kHeardApart = 3;  // more of them are the hum
    for (std::size_t i = 0; i < std::min(kHeardApart, near.size()); ++i) {
        const Mover& m = *near[i].second;
        double volume = 0, pitch = 1, every = 1.9;
        std::string_view name = "entity.minecart.riding";
        const bool rolls = m.speed > 0.5;
        switch (m.engine) {
            case Engine::car: volume = rolls ? 0.42 : 0.12; pitch = 0.6 + m.speed * 0.022; break;
            case Engine::heavy: volume = rolls ? 0.85 : 0.3; pitch = 0.5 + m.speed * 0.012; break;
            case Engine::motorcycle: volume = rolls ? 0.6 : 0.2; pitch = 1.0 + m.speed * 0.045; break;
            case Engine::tractor: volume = 0.7; pitch = 0.52; break;
            case Engine::train: volume = rolls ? 2.2 : 0.3; pitch = 0.55 + m.speed * 0.01; break;
            case Engine::ship: volume = 1.2; pitch = 0.5; break;
            case Engine::boat: name = "entity.boat.paddle_water"; volume = 0.6; pitch = 0.7; every = 1.8; break;
            case Engine::hooves:
                name = "entity.horse.step";
                volume = rolls ? 0.5 : 0;
                pitch = rng_.range(0.92, 1.08);
                every = 0.55;
                break;
            case Engine::none: break;
        }
        if (volume <= 0 || !due(ear, engines + static_cast<long>(m.id), 0.1)) {
            continue;
        }
        // The sound goes along with the vehicle, and the next begins just before it ends.
        ear.next[engines + static_cast<long>(m.id)] = now_ + (m.engine == Engine::hooves ? every : every / pitch * 0.94);
        say(ear, name, Slider::neutral, volume, pitch, place(m.at, 0.5), Rank::ordinary, m.id);
    }
    if (waiting != nullptr && a.town > 0.3 && due(ear, horn, lerp(38, 150, dark()))) {
        const double low = waiting->engine == Engine::heavy ? 0.63 : rng_.range(0.84, 0.95);
        const int times = rng_.chance(0.3) ? 2 : 1;
        for (int i = 0; i < times; ++i) {
            for (const double note : {low, low * semitones(4)}) {
                say_later(ear, 0.35 * i, "block.note_block.trumpet", Slider::neutral, 1.1, note, place(waiting->at, 1), Rank::signal, waiting->id);
            }
        }
    }
    // Vehicles that are gone need no memory.
    if (steps_ % 600 == 0) {
        std::erase_if(ear.next, [&](const auto& entry) { return entry.first >= engines && entry.second < now_ - 30; });
    }
}

// ---- People, shops, work ----

void Atmosphere::town_life(Ear& ear, const Scene& scene) {
    const Around& a = ear.around;
    const double h = hour();
    const Crossing* kerb = nullptr;
    double closest = 9;
    for (const Crossing& c : scene.crossings) {
        // The posts stand at the corners, not in the middle of the road.
        const double d = std::abs(flat(c.at, ear.at) - 9);
        if (d < closest) {
            closest = d;
            kerb = &c;
        }
    }
    if (kerb != nullptr && due(ear, crossing, 0.1)) {
        ear.next[crossing] = now_ + (kerb->walk ? 0.4 : 1.4);
        const double d = std::max(1.0, flat(kerb->at, ear.at)), t = std::min(1.0, 9 / d);
        const Place post{lerp(kerb->at.x, ear.at.x, t), kerb->at.y + 1.2, lerp(kerb->at.z, ear.at.z, t)};
        say(ear, "block.note_block.hat", Slider::blocks, 0.16, kerb->walk ? 1.5 : 1.1, post, Rank::backdrop);
    }

    std::vector<const Spot*> crowd;
    for (const Spot& p : scene.people) {
        if (flat(p, ear.at) < 22 && std::abs(p.y - ear.at.y) < 8) {
            crowd.push_back(&p);
        }
    }
    constexpr std::size_t kCrowd = 7;  // fewer people do not murmur
    if (crowd.size() >= kCrowd && due(ear, murmur, std::max(0.7, 11.0 / static_cast<double>(crowd.size())))) {
        static constexpr std::array<std::string_view, 4> kWords{"entity.villager.ambient", "entity.villager.ambient", "entity.villager.yes", "entity.villager.trade"};
        say(ear, rng_.of(kWords), Slider::voice, rng_.range(0.1, 0.22), rng_.range(0.8, 1.2), place(*rng_.of(crowd), 1.6), Rank::backdrop);
    }
    if (h > 8 && h < 19 && !a.weather.wet() && due(ear, playground, 2.6)) {
        if (const Place* at = any_within(a.playgrounds, ear.at, 34, rng_)) {
            const Carried c = carry(*at, ear.at, 45);
            say(ear, rng_.chance(0.7) ? "entity.villager.celebrate" : "entity.villager.yes", Slider::voice, 0.5 * c.share, rng_.range(1.55, 1.95), c.at, Rank::ordinary);
        }
    }
    if (h > 7 && h < 22.5 && due(ear, stall, 7)) {
        if (const Place* at = nearest(a.hearths, ear.at, 9)) {
            say(ear, "block.smoker.smoke", Slider::blocks, 0.5, 1, *at, Rank::backdrop);
        }
    }
    if (h > 8 && h < 23 && due(ear, cafe, 26)) {
        if (const Place* at = nearest(a.cakes, ear.at, 15)) {
            // A phrase on a guitar in a scale without wrong notes; every cafe plays in its own key.
            static constexpr std::array<int, 8> kScale{-12, -10, -8, -5, -3, 0, 2, 4};
            const double key = static_cast<double>(hash_at(seed_, static_cast<int>(at->x), static_cast<int>(at->z), 3) % 5);
            const std::string_view with = hash_at(seed_, static_cast<int>(at->x), static_cast<int>(at->z), 4) % 2 == 0 ? "block.note_block.guitar" : "block.note_block.harp";
            int step = rng_.pick(2, 5);
            double when = 0;
            const int notes = rng_.pick(9, 15);
            for (int i = 0; i < notes; ++i) {
                say_later(ear, when, with, Slider::records, rng_.range(0.16, 0.24), semitones(kScale[static_cast<std::size_t>(step)] + key), *at, Rank::ordinary);
                step = std::clamp(step + rng_.pick(-2, 2), 0, static_cast<int>(kScale.size()) - 1);
                when += rng_.chance(0.3) ? 0.9 : 0.45;
            }
        }
    }
    if (h > 7 && h < 17 && !a.weather.wet() && !is_sunday(day()) && due(ear, site, 6)) {
        if (const Place* at = any_within(a.scaffolds, ear.at, 44, rng_)) {
            const Carried c = carry(*at, ear.at, 60);
            static constexpr std::array<std::string_view, 3> kHammers{"block.wood.hit", "block.metal.hit", "block.stone.hit"};
            if (rng_.chance(0.25)) {
                say(ear, "block.grindstone.use", Slider::blocks, 1.3 * c.share, rng_.range(0.8, 1.1), c.at, Rank::ordinary);
            } else {
                const std::string_view hammer = rng_.of(kHammers);
                const double pitch = rng_.range(0.7, 1), beat = rng_.range(0.3, 0.45);
                const int blows = rng_.pick(3, 6);
                for (int i = 0; i < blows; ++i) {
                    say_later(ear, beat * i, hammer, Slider::blocks, 0.8 * c.share, pitch, c.at, Rank::ordinary);
                }
            }
        }
    }
    if (a.weather.sky == Sky::storm && !a.weather.snow) {
        if (due(ear, lightning, 28)) {
            strike(ear);  // the game adds the thunder
        }
        if (due(ear, thunder, 19)) {
            say(ear, "entity.lightning_bolt.thunder", Slider::weather, 9, rng_.range(0.5, 0.65), about(ear.at, 70, 120, 30), Rank::signal);
        }
    }
}

void Atmosphere::strike(const Ear& ear) {
    const Place at = about(ear.at, 45, 75, 0);
    out_.lightning.push_back(at);
}

void Atmosphere::bells(Ear& ear) {
    const int h = static_cast<int>(hour());
    if (h == last_hour_ || last_hour_ < 0 || h < 7 || h > 22 || ear.around.bells.empty()) {
        return;
    }
    // The highest bell is the clock tower's; the others are silent, so that they do not strike in confusion.
    const auto tower = std::ranges::max_element(ear.around.bells, {}, [](const Place& p) { return p.y; });
    const Place at = *tower;
    const double tone = 0.7 + 0.2 * unit_at(seed_, static_cast<int>(at.x), 1, static_cast<int>(at.z));
    constexpr double kBetweenStrokes = 1.7;
    const int strokes = (h + 11) % 12 + 1;
    for (int i = 0; i < strokes; ++i) {
        say_later(ear, kBetweenStrokes * i, "block.bell.use", Slider::blocks, 0.8, tone, at, Rank::signal);
    }
    constexpr int kChurchTime = 10;
    if (h == kChurchTime && is_sunday(day())) {
        for (int i = 0; i < 24; ++i) {
            say_later(ear, kBetweenStrokes * strokes + 2 + 0.75 * i, "block.bell.use", Slider::blocks, 0.7, tone * (i % 2 == 0 ? 1.12 : 1), at, Rank::signal);
        }
    }
}

// ---- For the eyes ----

void Atmosphere::sights(Ear& ear, const Scene& scene) {
    const Around& a = ear.around;
    const double night = dark();
    if (!a.falls.empty() && due(ear, mist, 0.3)) {
        if (const Place* fall = any_within(a.falls, ear.at, 40, rng_)) {
            show(ear, "splash", 6, *fall, 0.6, 0.3, 0.6, 0.1);
            if (a.fall_blocks > 90) {
                show(ear, "white_smoke", 2, {fall->x, fall->y - 1, fall->z}, 1.6, 0.6, 1.6, 0.01);
            }
        }
    }
    if (!a.hearths.empty() && hour() > 6.5 && hour() < 22.5 && due(ear, steam, 0.9)) {
        if (const Place* stove = any_within(a.hearths, ear.at, 20, rng_)) {
            show(ear, "white_smoke", 2, {stove->x, stove->y + 0.8, stove->z}, 0.15, 0.1, 0.15, 0.015);
        }
    }
    if (!a.towers.empty() && due(ear, tower_steam, 0.8)) {
        const Place& mouth = rng_.of(a.towers);
        show(ear, "cloud", 7, {mouth.x, mouth.y + 9, mouth.z}, 3, 1.5, 3, 0.03);
    }
    if (a.weather.snow && due(ear, snowfall, 0.2)) {
        show(ear, "snowflake", static_cast<int>(6 + 16 * a.weather.fall), {ear.at.x, ear.at.y + 5, ear.at.z}, 8, 3, 8, 0.02);
    }
    if (a.weather.wind > 0.35 && !a.trees.empty() && due(ear, leaf_fall, 0.5 / a.weather.wind)) {
        if (const Place* tree = any_within(a.trees, ear.at, 26, rng_)) {
            static constexpr std::array<std::uint32_t, 4> kLeafColours{0xff6a8f3a, 0xff7c9a42, 0xffa9983d, 0xffb07a35};
            show(ear, "tinted_leaves", 1, {tree->x, tree->y - 0.7, tree->z}, 1.2, 0.1, 1.2, 0, rng_.of(kLeafColours));
        }
    }
    if (night > 0.7 && !a.weather.wet() && a.climate == Climate::mild && a.town < 0.5 && a.woods > 0.12 && due(ear, fireflies, 0.8)) {
        show(ear, "firefly", 2, {ear.at.x, ear.at.y + 0.5, ear.at.z}, 8, 1.2, 8, 0);
    }
    const bool frosty = a.climate == Climate::cold && (night > 0.2 || a.weather.snow);
    if (frosty && due(ear, breath, 0.6)) {
        std::vector<const Spot*> close;
        for (const Spot& p : scene.people) {
            if (flat(p, ear.at) < 11) {
                close.push_back(&p);
            }
        }
        if (!close.empty()) {
            const Spot& who = *rng_.of(close);
            show(ear, "white_smoke", 1, place(who, 1.6), 0.12, 0.02, 0.12, 0.005);
        }
    }
    if (!a.weather.wet()) {
        for (const Mover& m : scene.movers) {
            if (m.raises_dust && m.speed > 1.2 && flat(m.at, ear.at) < 55 && due(ear, dust + static_cast<long>(m.id), 0.25)) {
                show(ear, "dust", 3, {m.at.x - m.along_x * 2.2, m.at.y + 0.3, m.at.z - m.along_z * 2.2}, 0.6, 0.15, 0.6, 0, 0xffb59a6c, 2.6);
            }
        }
    }
}

void Atmosphere::fireworks(Ear& ear) {
    const double h = hour();
    constexpr double kBegins = 20.5, kEnds = 21.2;
    if (settings_.fireworks_every <= 0 || h < kBegins || h > kEnds || ear.around.town < 0.3 || ear.around.weather.wet()) {
        return;
    }
    if (day() % settings_.fireworks_every != settings_.fireworks_every - 1 || &ear != &ears_.front() || !due(ear, rocket, 1.6)) {
        return;  // two players side by side must not have two shows
    }
    // Always to the same side, as from a park, and too high to touch anyone.
    const double side = 2 * std::numbers::pi * unit_at(seed_, static_cast<int>(day()), 0, 0) + rng_.range(-0.35, 0.35), far = rng_.range(42, 58);
    const Place at{ear.at.x + std::cos(side) * far, std::min(300.0, ear.at.y + rng_.range(30, 46)), ear.at.z + std::sin(side) * far};
    static constexpr std::array<std::uint32_t, 7> kColours{0xe8453c, 0xf2b134, 0x5fd068, 0x4aa3f0, 0xc26be8, 0xf5f0e0, 0xff8fb2};
    const double roll = rng_.unit();
    out_.bursts.push_back({at, static_cast<std::uint8_t>(roll < 0.6 ? 1 : roll < 0.8 ? 3 : roll < 0.95 ? 0 : 2), rng_.of(kColours), rng_.of(kColours), rng_.chance(0.35), rng_.chance(0.5)});
    say(ear, "entity.firework_rocket.launch", Slider::ambient, 3, rng_.range(0.9, 1.1), {at.x, ear.at.y, at.z}, Rank::signal);
}

}  // namespace sense
