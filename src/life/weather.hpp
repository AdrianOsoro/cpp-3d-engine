// The day and the weather. Both are functions of the clock, the place and the seed: nothing is remembered.
#pragma once

#include <array>
#include <cstdint>

#include "country/atlas.hpp"

namespace sense {

inline constexpr double kTicksPerHour = 1000, kTicksPerDay = 24000;

// The hour of the day, 0 to 24, from the game's clock, which begins its days at six.
double hour_of(double time);
long day_of(double time);
// 0 by day, 1 at night, between them at dusk and dawn.
double darkness(double hour);

enum class Sky : std::uint8_t { clear, cloudy, rain, storm };

struct Weather {
    Sky sky = Sky::clear;
    bool snow = false;     // what falls is snow
    double fall = 0;       // how hard it rains or snows, 0 to 1
    double wind = 0.2;     // 0 to 1

    bool wet() const { return sky == Sky::rain || sky == Sky::storm; }
    // How many of the people who would be outdoors on a fine day still are.
    double outdoors() const;
};

// Fronts that drift over the land. How often it is clear, cloudy, wet or stormy depends on the climate.
class Fronts {
public:
    explicit Fronts(std::uint64_t seed);
    Weather at(double x, double z, double time, Climate climate) const;

    // Shares of the time in each climate: clear, cloudy, rain, storm.
    static constexpr std::array<std::array<double, 4>, 3> kShares{{{0.52, 0.24, 0.19, 0.05}, {0.86, 0.10, 0.03, 0.01}, {0.44, 0.27, 0.24, 0.05}}};

private:
    double front(double x, double z, double time) const;

    std::uint64_t seed_, wind_;
    std::array<std::array<double, 4>, 3> limits_{};  // where rain is hardest comes last
};

}  // namespace sense
