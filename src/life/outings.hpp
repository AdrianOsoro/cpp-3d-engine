// Who goes out with a pet, and which: joggers, children with a puppy, old people with a small dog, dog walkers ...
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/noise.hpp"
#include "life/companion.hpp"
#include "life/walkways.hpp"

namespace pets {

struct Outing {
    std::string person;  // options of the mannequin that goes with it
    double pace = 1.3;
    std::vector<Companion> pets;
};

// `share` is how many walkers in a hundred have a pet with them on a fine day. Nothing for the others, and hardly ever
// anything in the rain or at night.
std::optional<Outing> pick_outing(Setting setting, double hour, bool raining, int share, Rng& rng);

// A dog of any coat with a collar of any colour. `size` is a factor on the ordinary wolf.
std::string dog_options(double size, bool puppy, Rng& rng);
std::string cat_options(bool kitten, Rng& rng);
std::string parrot_options(Rng& rng);
// Somebody in ordinary clothes, as options of a mannequin.
std::string person_options(double scale, Rng& rng);

// Is it a time at which pets are out of doors?
constexpr bool is_day(double hour) { return hour >= 6.5 && hour < 20.5; }

}  // namespace pets
