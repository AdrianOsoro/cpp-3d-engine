// Pets that go out with a passer-by. Life decides who has one and walks the owner; here the animals keep up with them,
// stop to sniff, sit down at a crossing, and meet each other.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include "core/noise.hpp"
#include "life/companion.hpp"
#include "life/part.hpp"
#include "life/puppet.hpp"

struct Passerby;

namespace pets {

struct Walked {
    Puppet self;
    Companion what;
    ThingId rider = 0;
};

// An owner and all that they have with them.
struct Party {
    std::vector<Walked> pets;
    enum class Doing : std::uint8_t { walks, sniffs, meets } doing = Doing::walks;
    double until = 0;       // for the last two
    Spot goal;              // where the first dog goes meanwhile
    float goal_yaw = 0;
    double urge = 10;       // seconds until it wants to sniff at something
    bool has_smell = false; // it knows something ahead: `smell` is where to stand for it
    Spot smell;
    float smell_yaw = 0;
    double shy = 0;         // until then it does not look for company
    double still = 0;       // seconds that the owner has stood
    Spot owner_was;
    int way = -1, side = 0; // on which side of its owner a dog walks here: 1 right, -1 left
};

class WalkedPets {
public:
    explicit WalkedPets(std::uint64_t seed) : rng_(seed) {}

    // `room` says whether so many more pets may be near a place.
    void step(Scene& scene, const std::function<bool(const Spot&, int)>& room);
    void heard(int tag, const GroundQuestion& question, const Ground& ground, Scene& scene);

    const std::map<ThingId, Party>& parties() const { return parties_; }  // by owner
    int count() const;
    int riders() const;

private:
    struct Smell {
        ThingId owner;
        Spot line;  // the point of the owner's way that is nearest
    };
    void join(Scene& scene, const Passerby& owner);
    void leave(Scene& scene, Party& party);
    void follow(Scene& scene, const Passerby& owner, Party& party);
    Spot place_beside(Scene& scene, const Passerby& owner, Party& party, std::size_t number) const;
    void look_for_smells(Scene& scene, const Passerby& owner, Party& party);
    void meet(Scene& scene, const std::map<ThingId, const Passerby*>& owners);

    Rng rng_;
    std::map<ThingId, Party> parties_;
    std::set<ThingId> alone_;          // owners that had to leave theirs at home, as there are enough
    std::map<int, Smell> smells_;      // questions on their way, by tag
    int next_tag_ = 0;
};

}  // namespace pets
