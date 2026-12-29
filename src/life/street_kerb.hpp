// Rubbish trucks and parcel vans stop at the kerb now and then, where nobody has to wait for them for long.
#pragma once

#include <map>

#include "core/noise.hpp"
#include "life/part.hpp"

class StreetKerb {
public:
    explicit StreetKerb(std::uint64_t seed) : rng_(seed) {}
    void step(Scene& scene);
    ThingId held() const { return held_; }
    int stops() const { return stops_; }

private:
    Rng rng_;
    ThingId held_ = 0;             // one at a time
    double until_ = 0;
    std::map<ThingId, double> next_;  // when each of them stops again
    int stops_ = 0;
    long steps_ = 0;
};
