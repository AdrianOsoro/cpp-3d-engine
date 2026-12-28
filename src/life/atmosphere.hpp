// Sound, sight, weather and light: what makes the world feel real to eyes and ears. Life steps it and tells it what
// moves; where the still things are (bells, trees, water, lamps) it asks the server. It knows nothing about the network.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "country/atlas.hpp"
#include "life/senses.hpp"
#include "life/mixer.hpp"
#include "life/night.hpp"
#include "life/orders.hpp"
#include "life/weather.hpp"

namespace sense {

// What a player can change in config/atmosphere.txt.
struct AirSettings {
    double day_minutes = 40;
    double sounds_per_second = 5;  // for one player, on average at most
    double volume = 1;             // of everything the simulation plays
    double particles_per_second = 160;
    int fireworks_every = 3;       // days; 0 for never
    bool sounds = true, sights = true, weather = true, windows = true;
};

enum class Engine : std::uint8_t { none, car, heavy, motorcycle, tractor, hooves, boat, ship, train };
Engine engine_of(std::string_view kind, double length);

// Something that moves and can be heard.
struct Mover {
    ThingId id;
    Spot at;
    double along_x, along_z;
    double speed;
    Engine engine;
    bool raises_dust = false;
    bool siren = false;
};

struct Crossing {
    Spot at;
    bool walk;  // may people cross?
};

// A single sound that somebody makes, such as a tram's bell.
struct Noise {
    std::string sound;
    Spot at;
    double volume, pitch;
    ThingId from = 0;
};

struct Scene {
    std::vector<Viewer> viewers;
    std::vector<Mover> movers;
    std::vector<Crossing> crossings;
    std::vector<Noise> noises;
    std::vector<Spot> people;
    std::vector<ThingId> lamps_at_dusk;  // vehicles, whose lamps go on when it gets dark
    std::vector<ThingId> always_lit;     // signals
    std::function<bool(double, double)> is_built;
};

class Atmosphere {
public:
    Atmosphere(std::uint64_t seed, const Atlas& atlas, AirSettings settings = {});

    void set(const AirSettings& settings);
    sense::Orders step(const Scene& scene, const sense::Answers& answers, double seconds);

    // For everything that depends on the hour or the weather.
    double hour() const { return hour_of(clock_); }
    bool knows_the_time() const { return knows_the_time_; }  // has the server told it yet?
    long day() const { return day_of(clock_); }
    double dark() const { return darkness(hour()); }
    Weather weather_at(double x, double z) const;
    // 1 on a fine day, less in bad weather: how many of the usual people are outdoors. Those who are, carry an umbrella
    // if this is below 0.7 and it does not snow.
    double outdoors(double x, double z) const { return knows_the_time_ ? weather_at(x, z).outdoors() : 1; }

    std::string summary() const;
    const Census& census() const { return census_; }
    void set_clock(double time) { clock_ = time; }  // for tests

private:
    struct Around {  // one player's surroundings, looked at once a second
        double town = 0, woods = 0, rock = 0, australia = 0;
        Climate climate = Climate::mild;
        Weather weather;
        std::vector<sense::Place> trees, sea, ponds, falls, bells, hearths, cakes, scaffolds, playgrounds, towers;
        std::uint32_t fall_blocks = 0;
        bool sandy = false;
    };
    struct Ear {
        std::string name;
        Spot at;
        double since = 0;
        Mixer mixer;
        Windows windows;
        Around around;
        std::map<long, double> next;  // by voice: when it may be heard again
        std::optional<sense::Shown> shown;
        double shown_since = 0;
        double grains = 0;            // particles it may still be sent
    };
    struct Later {
        double due;
        std::string player;
        sense::Sound sound;
        Rank rank;
    };

    void hear(const sense::Answers& answers);
    void run_clock(double seconds);
    void meet(const Scene& scene);
    void search(const Scene& scene);
    void look_around(Ear& ear) const;
    void show_weather(Ear& ear);
    void run_lamps(const Scene& scene);
    void strike(const Ear& ear);

    // Voices. Each decides for itself when it is time.
    void backdrop(Ear& ear);
    void nature(Ear& ear);
    void bush(Ear& ear);  // the birds and insects of Victoria
    void waters(Ear& ear);
    void traffic(Ear& ear, const Scene& scene);
    void town_life(Ear& ear, const Scene& scene);
    void bells(Ear& ear);
    void sights(Ear& ear, const Scene& scene);
    void fireworks(Ear& ear);

    bool due(Ear& ear, long voice, double every);
    bool say(Ear& ear, std::string_view name, sense::Slider slider, double volume, double pitch, const sense::Place& at, Rank rank, ThingId follows = 0);
    void say_later(const Ear& ear, double delay, std::string_view name, sense::Slider slider, double volume, double pitch, const sense::Place& at, Rank rank, ThingId follows = 0);
    void show(Ear& ear, std::string_view type, int count, const sense::Place& at, double sx, double sy, double sz, double speed, std::uint32_t colour = 0xffffffff, double size = 1);
    sense::Place about(const Spot& at, double near, double far, double up);

    const Atlas& atlas_;
    AirSettings settings_;
    std::uint64_t seed_;
    Rng rng_;
    Fronts fronts_;
    double now_ = 0;           // seconds since it began
    double clock_ = 2000;      // game ticks; eight in the morning until the server says otherwise
    bool knows_the_time_ = false;
    double ask_clock_ = 0;
    int last_hour_ = -1;
    long steps_ = 0;
    std::vector<Ear> ears_;
    std::deque<Later> later_;
    Census census_;
    std::map<sense::ChunkKey, double> look_again_;
    std::map<sense::ChunkKey, std::vector<WindowLamp>> lamps_;
    std::set<ThingId> shining_;
    sense::Orders out_;
    long sent_ = 0;            // sounds and particles, for the summary
};

}  // namespace sense
