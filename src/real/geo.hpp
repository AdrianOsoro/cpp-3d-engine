// Where a real place lies in the world of blocks: one block is one metre and 0, 0 lies just inside the corner of
// Flinders Street Station in Melbourne; the middle of the crossing with Swanston Street is near 22, -32. The map is turned by kTurned: x runs 8 degrees south of east, z 8 degrees west of south.
// Measured on the City of Melbourne's building outlines, the suburbs' streets and walls run that way and so follow the
// blocks; the city's own grid is 20 degrees off north to the other side, so 28 degrees off the blocks.
#pragma once

#include <cmath>
#include <numbers>

namespace real {

struct Degrees {
    double lat, lon;  // WGS 84; south is negative
};
struct Metres {
    double x, z;
};

// A transverse Mercator projection round one meridian through the middle of Victoria. Shapes and angles are true everywhere;
// lengths are true at the meridian and about 0.2 % too long at the borders of the state.
inline constexpr double kTurned = 8.0;  // degrees, clockwise as seen on a map

class Projection {
public:
    static Metres to_blocks(Degrees place) {
        const Metres here = project(place), origin = project(kOrigin);
        const double turned = kTurned * std::numbers::pi / 180, along = std::cos(turned), across = std::sin(turned);
        const double east = here.x - origin.x, south = here.z - origin.z;
        return {east * along + south * across, south * along - east * across};
    }

    // The way back. The map is so nearly a plain turned plane that a few corrections by the error left over reach the
    // millimetre.
    static Degrees to_degrees(Metres place) {
        const double turned = kTurned * std::numbers::pi / 180, along = std::cos(turned), across = std::sin(turned);
        constexpr double kPerDegree = std::numbers::pi / 180 * kRadius;
        const double by_lon = kPerDegree * std::cos(kOrigin.lat * std::numbers::pi / 180);
        Degrees guess = kOrigin;
        for (int step = 0; step < 12; ++step) {
            const Metres there = to_blocks(guess);
            const double x = place.x - there.x, z = place.z - there.z;
            if (std::abs(x) + std::abs(z) < 1e-4) {
                break;
            }
            guess.lon += (x * along - z * across) / by_lon;
            guess.lat -= (x * across + z * along) / kPerDegree;
        }
        return guess;
    }

private:
    static constexpr Degrees kOrigin{-37.81785, 144.96715};
    static constexpr double kMeridian = 145.0;
    static constexpr double kRadius = 6378137.0;               // of the equator
    static constexpr double kFlattening = 1 / 298.257223563;

    // Krueger's series to the third order: better than a millimetre this close to the meridian.
    static Metres project(Degrees place) {
        constexpr double n = kFlattening / (2 - kFlattening);
        const double e = 2 * std::sqrt(n) / (1 + n);
        const double lat = place.lat * std::numbers::pi / 180, lon = (place.lon - kMeridian) * std::numbers::pi / 180;
        const double t = std::sinh(std::atanh(std::sin(lat)) - e * std::atanh(e * std::sin(lat)));
        const double xi = std::atan2(t, std::cos(lon)), eta = std::atanh(std::sin(lon) / std::sqrt(1 + t * t));
        const double a = kRadius / (1 + n) * (1 + n * n / 4 + n * n * n * n / 64);
        const double alpha[]{n / 2 - 2 * n * n / 3 + 5 * n * n * n / 16, 13 * n * n / 48 - 3 * n * n * n / 5, 61 * n * n * n / 240};
        double east = eta, north = xi;
        for (int j = 1; j <= 3; ++j) {
            east += alpha[j - 1] * std::cos(2 * j * xi) * std::sinh(2 * j * eta);
            north += alpha[j - 1] * std::sin(2 * j * xi) * std::cosh(2 * j * eta);
        }
        return {a * east, -a * north};
    }
};

}  // namespace real
