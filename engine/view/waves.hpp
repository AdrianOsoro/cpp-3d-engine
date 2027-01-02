// The open water of a lake or a sea: thousands of waves at once, as long, as high and as many of each as the wind makes them, and each as fast as its
// length says. Here on the processor, as the truth for the same on the card; for the small waves of a picture alone there is water.hpp, and for
// water that flows over ground rigid/effects/shallow.hpp.
//
//   const Sea sea({.wind_east = 8, .wind_south = 3, .depth = 12});
//   sea.squares()[0].at(seconds, points);           // 256 x 256 points of a square of 400 m that fits on to itself on all sides
//   for (const SeaWave& w : sea.strongest(32)) ...  // what something that floats may ask for
//
// How much of which wave: JONSWAP (Hasselmann and others, 1973), measured in the North Sea, from the wind and how far it has blown over the water; where
// the ground is near, less of the long ones ("TMA": Bouws and others, 1985). How far they spread from the wind's direction: Mitsuyasu and others, 1975.
// The sum of all waves is a Fourier transform (Tessendorf, "Simulating Ocean Water", 2001).
//
// Three squares lie over each other. Each holds waves of other lengths than the next, and none that goes fewer than six times into it, except for the
// largest: so no wave is there twice, and nobody sees a square repeat in the smaller ones.
// Only + - * / and roots are used, also for sines and powers: so it is the same on every computer.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace engine {

struct SeaSetup {
    float wind_east = 7, wind_south = 0;  // metres a second, 10 m above the water. The waves run with it
    float over = 50'000;                  // metres of water over which it has blown: 2 km a lake, 50 km a bay, 500 km an ocean
    float depth = 30;                     // metres
    float gravity = 9.81F;
    float sharp = 3.3F;                   // how much the strongest waves stand out: 1 an old sea, 3.3 a young one
    float pointed = 1;                    // how far points move sideways towards the crests: 0 round waves, 1 as real ones
    std::uint32_t chance = 1;             // another sea of the same kind
};

// A single wave: height * cos(turn of (east * x + south * z - beat * t + start)), all in radians.
struct SeaWave {
    float east = 0, south = 0;  // radians a metre
    float beat = 0;             // radians a second
    float height = 0;           // metres above the middle
    float start = 0;            // radians
};

// A point of a square. It lies at its own place plus `aside`. What the squares say is added up, and only then reckoned with:
//   the slope to the east is slope_east / (1 + pull_east); the surface folds where (1 + pull_east) * (1 + pull_south) - pull_both^2 falls below 0, and
//   already foams a little before.
// The first four numbers are one picture on the card, the others a second.
struct SeaPoint {
    float aside_east = 0, height = 0, aside_south = 0, pull_both = 0;
    float slope_east = 0, slope_south = 0, pull_east = 0, pull_south = 0;
};

class SeaSquare {
public:
    // Waves with `from` <= radians a metre < `to`. `count` points along each edge, a power of two; waves of two points or fewer are left out.
    SeaSquare(const SeaSetup& setup, float edge, std::size_t count, float from, float to, std::uint32_t kind);

    float edge() const { return edge_; }        // metres
    std::size_t count() const { return count_; }
    std::size_t waves() const { return waves_.size(); }
    double spread() const { return spread_; }   // the mean of the squares of the heights, square metres
    // All points, first those along east. `out` has count x count places.
    void at(double seconds, std::span<SeaPoint> out) const;
    // The same by adding up wave by wave, anywhere.
    SeaPoint plain(double seconds, double east, double south) const;

private:
    friend class Sea;
    struct Wave {
        int east, south;     // so many times round in the square
        float beat;          // turns a second
        float half, start;   // half its height; turns
    };
    SeaWave told(const Wave& wave) const;

    float edge_, pointed_;
    std::size_t count_;
    double spread_ = 0;
    std::vector<Wave> waves_;
    std::vector<float> turn_;  // cosine and sine of each part of a whole turn, for the transform
};

class Sea {
public:
    static constexpr std::size_t kPoints = 256;
    static constexpr std::array<float, 3> kEdges{400, 60, 9};  // metres
    explicit Sea(const SeaSetup& setup);  // throws std::invalid_argument for numbers that make no sense

    std::span<const SeaSquare> squares() const { return squares_; }
    // The highest waves of all squares, the highest first.
    std::vector<SeaWave> strongest(std::size_t count) const;
    double spread() const;  // the mean of the squares of all heights. Four times its root is what sailors call the height of the waves

private:
    std::vector<SeaSquare> squares_;
};

// How much of the mean square of the heights waves with so many radians a metre have, for each radian a metre: metres^3.
double sea_spectrum(const SeaSetup& setup, double radians_a_metre);

// What the squares are made with, and the card has to do in the same way: takes how high each wave is, as complex numbers, first those that go 0, 1, 2 ...
// times round along the row and then ... -2, -1 times, and gives the sum of all of them at each point. No number is divided by how many there are.
// `turn`: see turns_for(). `other`: as long as `re`, for what is between.
struct SeaSums {
    std::vector<float> re, im, other_re, other_im;
};
std::vector<float> turns_for(std::size_t count);
void add_up_waves(SeaSums& sums, std::size_t count, std::span<const float> turn);

}  // namespace engine
