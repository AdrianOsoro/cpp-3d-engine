// An animal or person that a part moves step by step, and the few orders it takes to do so.
#pragma once

#include <string>

#include "life/orders.hpp"

namespace pets {

struct Puppet {
    ThingId id = 0;
    Spot at;
    float yaw = 0, pitch = 0;
    Posture posture = Posture::stand;
    ThingId holder = 0;  // of its lead

    void appear(const std::string& type, const std::string& options, Orders& orders) const;
    // Goes towards `goal`, at most so far; faces where it goes, or `rest_yaw` once it hardly moves. True when it is there.
    bool go(const Spot& goal, double most, float rest_yaw, float look, Orders& orders);
    void turn_to(float to, float look, Orders& orders);
    void hold(Posture how, ThingId by, Orders& orders);  // sends nothing if that is how it is already
};

double distance(const Spot& a, const Spot& b);  // on the flat

}  // namespace pets
