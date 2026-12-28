// What people say when a player speaks to them.
#pragma once

#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/walkways.hpp"
#include "play/guide.hpp"
#include "play/scene.hpp"

namespace play {

struct Moment {
    Setting setting = Setting::city;
    double hour = 12;
    bool raining = false;
    Spot at;
    const std::vector<KnownPlace>* places = nullptr;  // nearest first; may be null
};

// One or two short sentences that fit the person, the place, the hour and the weather. Sometimes it is directions.
std::string line_for(const Somebody& who, const Moment& moment, Rng& rng);

}  // namespace play
