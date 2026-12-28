// The shape of the land as one continuous function of the seed, so every region of the endless world joins the next.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "terrain/peaks.hpp"

struct RiverPoint {
    double x, z, level;
};

struct RiverHere {
    double distance = 1e9;  // to the middle of the river
    double half_width = 0;
    int level = 0;  // height of the water surface
};

class Land {
public:
    explicit Land(std::uint64_t seed);

    // Height of the ground before rivers, roads and buildings change it.
    double height(double x, double z) const;
    // The river through the capital. Falls are where the level drops quickly from one point to the next.
    RiverHere river(double x, double z) const;
    std::optional<nature::Volcano> volcano(double x, double z) const;

private:
    double capital(double x, double z) const;
    double wilderness(double x, double z) const;

    std::uint64_t seed_;
    std::vector<RiverPoint> river_;
};
