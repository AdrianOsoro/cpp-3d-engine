// What the simulation wants heard and seen besides the things that move, and what it hears back. Plain data, like
// orders.hpp: the network code sends it, tests read it.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace sense {

struct Place {
    double x = 0, y = 0, z = 0;
};

// The sliders in the game's sound settings, in the protocol's order.
enum class Slider : std::uint8_t { master, music, records, weather, blocks, hostile, neutral, players, ambient, voice };

struct Sound {
    std::string player;
    std::string name;
    Slider slider = Slider::ambient;
    float volume = 1, pitch = 1;
    Place at;
    std::uint32_t follows = 0;  // the id of a moving thing, or 0
};

struct Particles {
    std::string player;
    std::string type;
    int count = 1;
    Place at;
    float spread_x = 0, spread_y = 0, spread_z = 0, speed = 0;
    std::uint32_t colour = 0xffffffff;  // alpha, red, green, blue; for particles that have one
    float size = 1;
};

struct Clock {
    long long time;  // game ticks, 24000 a day, 0 is six in the morning; below 0 leaves it as it is
    float rate;      // times the usual speed
};

enum class Shown : std::uint8_t { as_world, clear, rain };
struct Rain {
    std::string player;
    Shown shown;
};

struct Burst {
    Place at;
    std::uint8_t shape;  // ball, large ball, star, burst, creeper
    std::uint32_t colour, fade;
    bool flicker = false, trail = false;
};

using ChunkKey = std::pair<int, int>;

struct Cell {
    int x = 0, y = 0, z = 0;
    friend auto operator<=>(const Cell&, const Cell&) = default;
};

// Blocks that look different to one player. An empty name shows what is really there.
struct Look {
    std::string player;
    std::string block;
    std::vector<Cell> cells;
};

struct Orders {
    std::optional<Clock> clock;
    std::vector<Rain> rain;
    std::vector<Sound> sounds;
    std::vector<Particles> particles;
    std::vector<Burst> bursts;
    std::vector<Place> lightning;
    std::vector<ChunkKey> searches;  // for the blocks in census.hpp
    std::vector<Look> looks;
    std::vector<std::uint32_t> shine, dim;  // things whose lamps go on or off
};

// The answer to one search: for each kind of block, how many there are and where some of them lie.
struct Found {
    ChunkKey chunk;
    bool loaded = false;
    struct Kind {
        std::uint32_t total = 0;
        std::vector<Cell> cells;
    };
    std::vector<Kind> kinds;
};

struct Answers {
    std::optional<long long> time;  // if the clock was set
    std::vector<Found> found;
};

}  // namespace sense
