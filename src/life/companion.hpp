// An animal that somebody takes along. Life only knows that it belongs to a passer-by; src/life/pets.* moves it.
#pragma once

#include <cstdint>
#include <string>

namespace pets {

enum class Manner : std::uint8_t {
    lead,      // a dog, beside its owner or a little ahead
    led,       // a horse or pony, behind
    shoulder   // a parrot
};

struct Companion {
    std::string type, options;
    Manner manner = Manner::lead;
    double shoulder = 0;       // for a parrot: how high it sits
    std::string rider = {};    // options of the child that sits on a pony; empty for none
};

}  // namespace pets
