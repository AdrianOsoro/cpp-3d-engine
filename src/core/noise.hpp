// Random numbers and noise. Everything derives from the seed, never from time or memory addresses.
#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

constexpr std::uint64_t mix_bits(std::uint64_t v) {
    v += 0x9e3779b97f4a7c15u;
    v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9u;
    v = (v ^ (v >> 27)) * 0x94d049bb133111ebu;
    return v ^ (v >> 31);
}

// Gives each system its own seed, so changing how one uses random numbers does not disturb the others.
constexpr std::uint64_t stream_seed(std::uint64_t seed, std::string_view name) {
    std::uint64_t h = mix_bits(seed);
    for (const char c : name) {
        h = mix_bits(h ^ static_cast<std::uint64_t>(static_cast<unsigned char>(c)));
    }
    return h;
}

constexpr std::uint64_t hash_at(std::uint64_t seed, int x, int y, int z) {
    const auto a = static_cast<std::uint64_t>(static_cast<std::uint32_t>(x));
    const auto b = static_cast<std::uint64_t>(static_cast<std::uint32_t>(y));
    const auto c = static_cast<std::uint64_t>(static_cast<std::uint32_t>(z));
    return mix_bits(mix_bits(seed ^ (a | (b << 32))) ^ c);
}

// 0 up to but not including 1.
constexpr double unit_at(std::uint64_t seed, int x, int y, int z) {
    return static_cast<double>(hash_at(seed, x, y, z) >> 11) * 0x1.0p-53;
}

class Rng {
public:
    explicit Rng(std::uint64_t seed) : state_(seed) {}
    std::uint64_t bits() { return mix_bits(state_ += 0x9e3779b97f4a7c15u); }
    double unit() { return static_cast<double>(bits() >> 11) * 0x1.0p-53; }
    double range(double low, double high) { return low + (high - low) * unit(); }
    // Both ends included.
    int pick(int low, int high) {
        return low + static_cast<int>(bits() % static_cast<std::uint64_t>(high - low + 1));
    }
    bool chance(double probability) { return unit() < probability; }
    template <typename Container>
    const auto& of(const Container& items) {
        return items[static_cast<std::size_t>(bits() % std::size(items))];
    }

private:
    std::uint64_t state_;
};

inline double smooth(double t) { return t * t * (3 - 2 * t); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double clamp01(double t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
inline double smoothstep(double low, double high, double v) { return smooth(clamp01((v - low) / (high - low))); }

// Smooth noise from 0 to 1 that varies over about one unit of distance.
inline double noise3(std::uint64_t seed, double x, double y, double z) {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const int iz = static_cast<int>(std::floor(z));
    const double fx = smooth(x - ix);
    const double fy = smooth(y - iy);
    const double fz = smooth(z - iz);
    const auto corner = [&](int dx, int dy, int dz) { return unit_at(seed, ix + dx, iy + dy, iz + dz); };
    const auto layer = [&](int dy) {
        return lerp(lerp(corner(0, dy, 0), corner(1, dy, 0), fx), lerp(corner(0, dy, 1), corner(1, dy, 1), fx), fz);
    };
    return lerp(layer(0), layer(1), fy);
}

inline double noise2(std::uint64_t seed, double x, double z) {
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const double fx = smooth(x - ix);
    const double fz = smooth(z - iz);
    return lerp(lerp(unit_at(seed, ix, 0, iz), unit_at(seed, ix + 1, 0, iz), fx),
                lerp(unit_at(seed, ix, 0, iz + 1), unit_at(seed, ix + 1, 0, iz + 1), fx), fz);
}

// Several octaves of noise2, still 0 to 1.
inline double fbm2(std::uint64_t seed, double x, double z, int octaves) {
    double sum = 0;
    double weight = 0.5;
    double total = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += weight * noise2(seed + static_cast<std::uint64_t>(i), x, z);
        total += weight;
        weight *= 0.5;
        x = x * 2 + 17.3;
        z = z * 2 - 9.1;
    }
    return sum / total;
}
