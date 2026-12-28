#include "life/weather.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/noise.hpp"

namespace sense {

namespace {

constexpr double kFrontWidth = 2600;   // blocks
constexpr double kFrontSpeed = 340;    // blocks an hour of the day: a front takes about a third of a day to pass
constexpr double kSunrise = 5, kFullDay = 6.4, kSunset = 17.8, kFullNight = 19.2;

}  // namespace

double hour_of(double time) {
    const double hour = std::fmod(time / kTicksPerHour + 6, 24);
    return hour < 0 ? hour + 24 : hour;
}

long day_of(double time) { return static_cast<long>(std::floor((time + 6 * kTicksPerHour) / kTicksPerDay)); }

double darkness(double hour) { return hour < 12 ? 1 - smoothstep(kSunrise, kFullDay, hour) : smoothstep(kSunset, kFullNight, hour); }

double Weather::outdoors() const {
    switch (sky) {
        case Sky::clear: return 1;
        case Sky::cloudy: return 0.95;
        case Sky::rain: return snow ? lerp(0.8, 0.55, fall) : lerp(0.6, 0.35, fall);
        case Sky::storm: return 0.2;
    }
    return 1;
}

Fronts::Fronts(std::uint64_t seed) : seed_(stream_seed(seed, "weather fronts")), wind_(stream_seed(seed, "wind")) {
    // Noise is not spread evenly, so the limits come from a sample: then the shares are right whatever the seed.
    std::vector<double> sample;
    for (int i = 0; i < 90; ++i) {
        for (int k = 0; k < 90; ++k) {
            sample.push_back(front(i * 1731.0, k * 1907.0, 0));
        }
    }
    std::ranges::sort(sample);
    const auto quantile = [&](double share) { return sample[std::min(sample.size() - 1, static_cast<std::size_t>(share * static_cast<double>(sample.size())))]; };
    for (std::size_t c = 0; c < limits_.size(); ++c) {
        double share = 0;
        for (std::size_t i = 0; i < 4; ++i) {
            share += kShares[c][i];
            limits_[c][i] = quantile(share);
        }
    }
}

double Fronts::front(double x, double z, double time) const {
    const double hours = time / kTicksPerHour;
    // They come from the west, and change a little on their way.
    return fbm2(seed_, (x - hours * kFrontSpeed) / kFrontWidth + 0.37, z / kFrontWidth + hours / 60, 3);
}

Weather Fronts::at(double x, double z, double time, Climate climate) const {
    const auto& limit = limits_[static_cast<std::size_t>(climate)];
    const double value = front(x, z, time);
    Weather out;
    out.sky = value < limit[0] ? Sky::clear : value < limit[1] ? Sky::cloudy : value < limit[2] ? Sky::rain : Sky::storm;
    out.snow = climate == Climate::cold && out.wet();
    out.fall = out.wet() ? 0.25 + 0.75 * clamp01((value - limit[1]) / std::max(1e-6, limit[2] - limit[1])) : 0;
    const double gust = fbm2(wind_, x / 1500 - time / kTicksPerHour / 5, z / 1500, 2);
    out.wind = clamp01(0.1 + 0.55 * smoothstep(0.3, 0.75, gust) + (out.sky == Sky::storm ? 0.4 : out.sky == Sky::rain ? 0.12 : 0));
    return out;
}

}  // namespace sense
