// Now and then an ambulance, a fire engine or a police car hurries through with its lights on, past somebody who plays, and on.
#pragma once

#include "core/noise.hpp"
#include "life/part.hpp"

class StreetAlarm {
public:
    explicit StreetAlarm(std::uint64_t seed) : rng_(seed) {}
    void step(Scene& scene);
    ThingId vehicle() const { return id_; }
    ThingId light() const { return light_; }
    int runs() const { return runs_; }

private:
    void set_out(Scene& scene);
    void shine(Scene& scene, bool is_new);

    Rng rng_;
    ThingId id_ = 0, light_ = 0;
    std::size_t sort_ = 0;
    double next_ = -1, since_ = 0;
    bool passed_ = false;
    Spot goal_;
    int runs_ = 0;
};
