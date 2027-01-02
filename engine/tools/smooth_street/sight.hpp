// What stands beside what: which walls of the measured slices anybody can see, and how far down.
#pragma once

#include <unordered_map>
#include <vector>

#include "engine/tools/smooth_street/map_cut.hpp"

namespace street {

class Neighbours {
public:
    explicit Neighbours(const MapCut& cut);  // which has to stay as long as this
    // The top of the highest slice that stands over this point, in metres above the sea; far below the sea if it lies in the open.
    double covered_to(Point at) const;

private:
    struct Stands {
        const Slice* slice;
        Point least, most;
    };
    static std::int64_t key(double x, double z);
    std::vector<Stands> all_;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> fields_;  // only looked up, never looped over
};

// A number from 0 to 1 that is the same for the same two numbers.
float chance(std::uint32_t a, std::uint32_t b);

}  // namespace street
