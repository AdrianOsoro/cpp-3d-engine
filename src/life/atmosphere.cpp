#include "life/atmosphere.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "core/world.hpp"
#include "life/census.hpp"
#include "life/network.hpp"

namespace sense {

namespace {

constexpr double kUsualDayMinutes = 20;
constexpr double kAskClock = 60;            // seconds between looks at the server's clock
constexpr int kSearchReach = 5;             // chunks round a player that are known
constexpr int kForgetReach = 9;
constexpr std::size_t kSearchesAtOnce = 2;  // in one step
constexpr double kSearchAgain = 180;        // somebody may have built something
constexpr double kNotLoadedYet = 4;
constexpr double kShortestSpell = 20;       // seconds between two changes of the weather a player sees
constexpr double kDusk = 0.35;              // how dark it is when lamps go on
constexpr double kSameEar = 60;             // a player who moved further than this at once starts afresh

double apart(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

sense::ChunkKey chunk_of(double x, double z) { return {static_cast<int>(std::floor(x / 16)), static_cast<int>(std::floor(z / 16))}; }

// Where Victoria's birds are heard. src/aussie/area.hpp decides where the land is Australian; once that is here, its
// share() can take the place of this.
double australian(double x, double z) {
    constexpr int kMelbourneX = -2, kMelbourneZ = 0;
    const double away = std::hypot(x - (kMelbourneX + 0.5) * region_size, z - (kMelbourneZ + 0.5) * region_size);
    return Network::is_old_town(region_of(x, z)) ? 0 : smoothstep(4.4 * region_size, 3.3 * region_size, away);
}

}  // namespace

Engine engine_of(std::string_view kind, double length) {
    const auto has = [&](std::initializer_list<std::string_view> words) { return std::ranges::any_of(words, [&](std::string_view word) { return kind.contains(word); }); };
    if (has({"bicycle", "scooter", "trailer"})) {
        return Engine::none;
    }
    if (has({"donkey", "wagon", "rider", "horse", "carriage"})) {
        return Engine::hooves;
    }
    if (has({"train", "tram", "metro", "locomotive"})) {
        return Engine::train;
    }
    if (has({"tractor", "harvester", "digger", "excavator", "bulldozer"})) {
        return Engine::tractor;
    }
    if (has({"motorcycle", "moped", "motorbike"})) {
        return Engine::motorcycle;
    }
    if (has({"freighter", "ship", "ferry", "tanker ship"})) {
        return Engine::ship;
    }
    if (has({"boat", "yacht"})) {
        return Engine::boat;
    }
    return length > 6 || has({"lorry", "truck", "bus", "coach", "tanker", "fire engine"}) ? Engine::heavy : Engine::car;
}

Atmosphere::Atmosphere(std::uint64_t seed, const Atlas& atlas, AirSettings settings)
    : atlas_(atlas), settings_(settings), seed_(stream_seed(seed, "atmosphere")), rng_(seed_), fronts_(seed) {}

void Atmosphere::set(const AirSettings& settings) { settings_ = settings; }

Weather Atmosphere::weather_at(double x, double z) const { return settings_.weather ? fronts_.at(x, z, clock_, atlas_.climate(x, z)) : Weather{}; }

sense::Orders Atmosphere::step(const Scene& scene, const sense::Answers& answers, double seconds) {
    out_ = {};
    now_ += seconds;
    ++steps_;
    hear(answers);
    run_clock(seconds);
    meet(scene);
    search(scene);
    for (Ear& ear : ears_) {
        if (due(ear, -1, 1)) {
            look_around(ear);
            show_weather(ear);
        }
        // What was begun earlier: the rest of a birdsong, the strokes of a bell.
        for (std::size_t i = 0; i < later_.size();) {
            if (later_[i].player != ear.name || later_[i].due > now_) {
                ++i;
                continue;
            }
            const Later ready = std::move(later_[i]);
            later_.erase(later_.begin() + static_cast<std::ptrdiff_t>(i));
            const sense::Place& at = ready.sound.at;
            const double away = std::hypot(at.x - ear.at.x, at.y - ear.at.y, at.z - ear.at.z);
            if (ear.mixer.offer(ready.sound, away, ready.rank, now_)) {
                out_.sounds.push_back(ready.sound);
            }
        }
        if (settings_.sounds) {
            bells(ear);
            traffic(ear, scene);
            town_life(ear, scene);
            nature(ear);
            waters(ear);
            backdrop(ear);
        }
        if (settings_.sights) {
            ear.grains = std::min(settings_.particles_per_second * 1.5, ear.grains + settings_.particles_per_second * seconds);
            sights(ear, scene);
            fireworks(ear);
        }
        if (settings_.windows) {
            ear.windows.step(ear.name, {ear.at.x, ear.at.y, ear.at.z}, hour(), steps_, lamps_, out_.looks);
        }
    }
    last_hour_ = static_cast<int>(hour());
    std::erase_if(later_, [&](const Later& l) { return l.due < now_ - 1; });  // for players who left
    run_lamps(scene);
    sent_ += static_cast<long>(out_.sounds.size() + out_.particles.size());
    return out_;
}

void Atmosphere::hear(const sense::Answers& answers) {
    if (answers.time) {
        clock_ = static_cast<double>(*answers.time);
        knows_the_time_ = true;
    }
    for (const sense::Found& found : answers.found) {
        look_again_[found.chunk] = now_ + (found.loaded ? kSearchAgain * rng_.range(0.8, 1.2) : kNotLoadedYet);
        if (!found.loaded || found.kinds.size() != census::kinds) {
            continue;
        }
        census_.insert_or_assign(found.chunk, found);
        // Its windows may belong to a room next door.
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                const sense::ChunkKey near{found.chunk.first + dx, found.chunk.second + dz};
                if (census_.contains(near)) {
                    lamps_.insert_or_assign(near, lamps_behind_windows(census_, near, seed_));
                }
            }
        }
    }
}

void Atmosphere::run_clock(double seconds) {
    const double rate = kUsualDayMinutes / settings_.day_minutes;
    clock_ += seconds * 20 * rate;
    if (now_ >= ask_clock_) {
        ask_clock_ = now_ + kAskClock;
        out_.clock = sense::Clock{-1, static_cast<float>(rate)};
    }
}

// Players who came, went or moved.
void Atmosphere::meet(const Scene& scene) {
    std::vector<Ear> now;
    for (const Viewer& viewer : scene.viewers) {
        const Spot head{viewer.at.x, viewer.at.y + 1.6, viewer.at.z};
        const auto known = std::ranges::find(ears_, viewer.name, &Ear::name);
        if (known != ears_.end()) {
            // Someone who was carried far away hears a new place, but what their game was shown still counts.
            if (apart(known->at, head) > kSameEar) {
                known->next.clear();
                known->since = now_;
                std::erase_if(later_, [&](const Later& l) { return l.player == viewer.name; });
            }
            known->at = head;
            now.push_back(std::move(*known));
            continue;
        }
        Ear ear;
        ear.name = viewer.name;
        ear.at = head;
        ear.since = now_;
        Mixer::Rules rules;
        rules.per_second = settings_.sounds_per_second;
        ear.mixer = Mixer(rules);
        now.push_back(std::move(ear));
        look_around(now.back());
    }
    ears_ = std::move(now);
}

void Atmosphere::search(const Scene& scene) {
    std::vector<std::pair<double, sense::ChunkKey>> wanted;
    for (const Ear& ear : ears_) {
        const sense::ChunkKey middle = chunk_of(ear.at.x, ear.at.z);
        for (int dx = -kSearchReach; dx <= kSearchReach; ++dx) {
            for (int dz = -kSearchReach; dz <= kSearchReach; ++dz) {
                const sense::ChunkKey chunk{middle.first + dx, middle.second + dz};
                const auto again = look_again_.find(chunk);
                if ((again != look_again_.end() && now_ < again->second) || !scene.is_built(chunk.first * 16 + 8, chunk.second * 16 + 8)) {
                    continue;
                }
                // Those never seen before those that may have changed, near before far.
                wanted.emplace_back(dx * dx + dz * dz + (census_.contains(chunk) ? 1000 : 0), chunk);
            }
        }
    }
    const std::size_t count = std::min(kSearchesAtOnce, wanted.size());
    std::ranges::partial_sort(wanted, wanted.begin() + static_cast<std::ptrdiff_t>(count));
    for (std::size_t i = 0; i < count; ++i) {
        if (i > 0 && wanted[i].second == wanted[i - 1].second) {
            continue;  // two players stand near it
        }
        out_.searches.push_back(wanted[i].second);
        look_again_[wanted[i].second] = now_ + kNotLoadedYet;
    }
    if (steps_ % 50 == 0) {
        const auto far = [&](const auto& entry) {
            return std::ranges::all_of(ears_, [&](const Ear& ear) {
                const sense::ChunkKey middle = chunk_of(ear.at.x, ear.at.z);
                return std::max(std::abs(entry.first.first - middle.first), std::abs(entry.first.second - middle.second)) > kForgetReach;
            });
        };
        std::erase_if(census_, far);
        std::erase_if(lamps_, far);
        std::erase_if(look_again_, far);
    }
}

void Atmosphere::look_around(Ear& ear) const {
    Around a;
    const Spot& at = ear.at;
    a.climate = atlas_.climate(at.x, at.z);
    a.weather = weather_at(at.x, at.z);
    a.australia = australian(at.x, at.z);
    // How much of a town this is: full in a city, fading at its edge.
    const RegionKey region = region_of(at.x, at.z);
    if (Network::is_old_town(region)) {
        a.town = 0.35;  // no traffic to speak of
    } else if (const auto site = atlas_.city(region.first, region.second)) {
        a.town = 1 - smoothstep(170, 270, std::hypot(at.x - site->x, at.z - site->z));
    }
    const sense::ChunkKey middle = chunk_of(at.x, at.z);
    double leaves = 0, rock = 0;
    int chunks = 0;
    const auto add = [](std::vector<sense::Place>& to, const std::vector<sense::Cell>& cells) {
        for (const sense::Cell& c : cells) {
            to.push_back({c.x + 0.5, c.y + 0.5, c.z + 0.5});
        }
    };
    constexpr std::uint32_t kPlayground = 25, kBuildingSite = 6, kCoolingTower = 5;
    for (int dx = -kSearchReach; dx <= kSearchReach; ++dx) {
        for (int dz = -kSearchReach; dz <= kSearchReach; ++dz) {
            const auto found = census_.find({middle.first + dx, middle.second + dz});
            if (found == census_.end()) {
                continue;
            }
            const auto& kinds = found->second.kinds;
            add(a.bells, kinds[census::bells].cells);
            for (const sense::Cell& c : kinds[census::water].cells) {
                const bool sea = c.y == sea_level && kinds[census::water].total > 60;
                (sea ? a.sea : a.ponds).push_back({c.x + 0.5, c.y + 1.0, c.z + 0.5});
            }
            if (kinds[census::big_smoke].total >= kCoolingTower) {
                add(a.towers, kinds[census::big_smoke].cells);
            }
            if (std::abs(dx) > 2 || std::abs(dz) > 2) {
                continue;  // the rest is not heard from there
            }
            ++chunks;
            leaves += kinds[census::leaves].total;
            rock += kinds[census::stones].total;
            add(a.trees, kinds[census::leaves].cells);
            add(a.falls, kinds[census::falls].cells);
            add(a.hearths, kinds[census::hearths].cells);
            add(a.cakes, kinds[census::cakes].cells);
            a.fall_blocks += kinds[census::falls].total;
            a.sandy = a.sandy || kinds[census::sand].total > 40;
            if (kinds[census::scaffolds].total >= kBuildingSite) {
                add(a.scaffolds, kinds[census::scaffolds].cells);
            }
            if (kinds[census::soft_floor].total >= kPlayground) {
                add(a.playgrounds, kinds[census::soft_floor].cells);
            }
        }
    }
    if (chunks > 0) {
        a.woods = clamp01(leaves / chunks / 55);
        a.rock = clamp01(rock / chunks / 120);
    }
    ear.around = std::move(a);
}

// The sky a player sees. The game shows rain or none; clouds without rain cannot be shown. Snow would need another kind
// of biome, so it is drawn with particles under a clear sky instead.
void Atmosphere::show_weather(Ear& ear) {
    if (!settings_.weather) {
        return;
    }
    const Weather& weather = ear.around.weather;
    const sense::Shown wanted = weather.wet() && !weather.snow ? sense::Shown::rain : sense::Shown::clear;
    if (ear.shown == wanted || (ear.shown && now_ - ear.shown_since < kShortestSpell)) {
        return;
    }
    ear.shown = wanted;
    ear.shown_since = now_;
    out_.rain.push_back({ear.name, wanted});
}

void Atmosphere::run_lamps(const Scene& scene) {
    std::set<ThingId> wanted(scene.always_lit.begin(), scene.always_lit.end());
    std::set<ThingId> all = wanted;
    all.insert(scene.lamps_at_dusk.begin(), scene.lamps_at_dusk.end());
    const bool gloomy = std::ranges::any_of(ears_, [](const Ear& ear) { return ear.around.weather.wet(); });
    if (dark() > kDusk || gloomy) {
        wanted.insert(scene.lamps_at_dusk.begin(), scene.lamps_at_dusk.end());
    }
    for (const ThingId id : wanted) {
        if (shining_.insert(id).second) {
            out_.shine.push_back(id);
        }
    }
    for (auto it = shining_.begin(); it != shining_.end();) {
        if (wanted.contains(*it)) {
            ++it;
            continue;
        }
        if (all.contains(*it)) {
            out_.dim.push_back(*it);
        }
        it = shining_.erase(it);
    }
}

bool Atmosphere::due(Ear& ear, long voice, double every) {
    const auto [when, is_new] = ear.next.try_emplace(voice, now_ + every * rng_.unit());
    if (is_new || now_ < when->second) {
        return false;
    }
    when->second = now_ + every * rng_.range(0.7, 1.35);
    return true;
}

bool Atmosphere::say(Ear& ear, std::string_view name, sense::Slider slider, double volume, double pitch, const sense::Place& at, Rank rank, ThingId follows) {
    const double loud = std::min(16.0, volume * settings_.volume);
    if (loud <= 0) {
        return false;
    }
    sense::Sound sound{ear.name, std::string(name), slider, static_cast<float>(loud), static_cast<float>(std::clamp(pitch, 0.5, 2.0)), at, follows};
    if (!ear.mixer.offer(sound, std::hypot(at.x - ear.at.x, at.y - ear.at.y, at.z - ear.at.z), rank, now_)) {
        return false;
    }
    out_.sounds.push_back(std::move(sound));
    return true;
}

void Atmosphere::say_later(const Ear& ear, double delay, std::string_view name, sense::Slider slider, double volume, double pitch, const sense::Place& at, Rank rank, ThingId follows) {
    const double loud = std::min(16.0, volume * settings_.volume);
    if (loud > 0) {
        later_.push_back({now_ + delay, ear.name, {ear.name, std::string(name), slider, static_cast<float>(loud), static_cast<float>(std::clamp(pitch, 0.5, 2.0)), at, follows}, rank});
    }
}

void Atmosphere::show(Ear& ear, std::string_view type, int count, const sense::Place& at, double sx, double sy, double sz, double speed, std::uint32_t colour, double size) {
    if (count <= 0 || ear.grains < count) {
        return;
    }
    ear.grains -= count;
    const auto f = [](double v) { return static_cast<float>(v); };
    out_.particles.push_back({ear.name, std::string(type), count, at, f(sx), f(sy), f(sz), f(speed), colour, f(size)});
}

sense::Place Atmosphere::about(const Spot& at, double near, double far, double up) {
    const double angle = rng_.range(0, 2 * std::numbers::pi), away = rng_.range(near, far);
    return {at.x + std::cos(angle) * away, at.y + up, at.z + std::sin(angle) * away};
}

std::string Atmosphere::summary() const {
    static constexpr std::array<std::string_view, 4> kSkies{"clear", "cloudy", "rain", "storm"};
    std::string skies;
    long heard = 0, held = 0;
    std::size_t unlit = 0;
    for (const Ear& ear : ears_) {
        skies += std::format("{}{}{}", skies.empty() ? "" : ", ", kSkies[static_cast<std::size_t>(ear.around.weather.sky)], ear.around.weather.snow ? " (snow)" : "");
        heard += ear.mixer.let_through();
        held += ear.mixer.held_back();
        unlit += ear.windows.dark();
    }
    return std::format("day {}, {:02}:{:02}, {}; {} sounds played, {} held back; {} messages of sound and sight; {} chunks known; {} lamps off", day(), static_cast<int>(hour()),
                       static_cast<int>(std::fmod(hour(), 1) * 60), skies.empty() ? "nobody there" : skies, heard, held, sent_, census_.size(), unlit);
}

}  // namespace sense
