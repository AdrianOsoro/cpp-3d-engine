// Who and what lives where: the people of each place, and the animals that fit the ground and the weather.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "country/atlas.hpp"
#include "life/orders.hpp"
#include "life/walkways.hpp"

struct Being {
    std::string type, options;
};

// Anyone, with empty hands: like a player, and like a villager.
Being person_of(bool child, Rng& rng);
Being people_of(Climate climate, Rng& rng);

// Someone who walks along the ways, perhaps with animals behind them.
struct Stroller {
    Being who;
    std::vector<Being> followers;
    double pace;  // blocks a second
};
Stroller pick_stroller(Setting setting, Climate climate, Rng& rng);

enum class Moves : std::uint8_t { walks, swims, flies };

// Animals or people that keep together round one place, sent about by WALK_MOBS.
struct Band {
    std::vector<Being> members;
    Moves moves = Moves::walks;
    double reach = 12;       // how far they stray
    double pace = 1;         // times their own speed
    double least_rest = 3, longest_rest = 14;
    bool people = false;
};

struct Surroundings {
    Setting setting;
    Climate climate;
    double woods;  // 0 open country, 1 thick forest
    Ground ground;
};
// Nothing, if this is no place to live.
std::optional<Band> pick_band(const Surroundings& here, Rng& rng);

// May this member of a band go there?
bool suits(Moves moves, bool people, const Ground& ground);
