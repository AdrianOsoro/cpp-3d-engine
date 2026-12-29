// Creatures: things in the store that walk by themselves, with the same legs as the player. A creature has a Walker (its body),
// a Head (what it wants), a Pose (where it is, for whoever asks) and a Before (where it was a step ago, for a smooth picture).
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/creatures/crowd.hpp"
#include "engine/physics/walker.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"

namespace engine {

// The plainest one: straight on, now and then another way, and round whatever stands in the way.
struct Head {
    std::uint32_t dice = 1;  // its own, so that what it does never hangs on what others do; not 0
    float turning = 0;       // radians still to go
};
Wishes wishes_of(Head& head, const Walker& walker);

struct CreatureRules {
    Pace pace{.walk = 1.4F, .run = 4, .swim = 1.2F};
    Nature nature{};
    double farthest = 160;  // metres from the player: who is further away is taken out
};

class Creatures {
public:
    static constexpr float kStep = 1.0F / 60;

    Creatures(Things& things, Jobs& jobs, const CreatureRules& rules = {}) : things_(things), jobs_(jobs), rules_(rules) {}

    // Not inside a loop over the things.
    Thing make(Place feet, float yaw, std::uint32_t seed);
    void remove(Thing creature);
    // Somewhere else at once: the picture does not show it flying there. False if it is gone.
    bool put(Thing creature, Place feet);
    // Tries one place by chance, so far from the middle: on open ground, not in the water, where nobody stands. Nothing if it
    // is no good, or if the land there is not loaded.
    std::optional<Thing> settle(const CellMap& map, const SolidTable& solids, const Body& player, double nearest, double farthest);

    // One step of the world: all walk, and then, at this one point, those that are too far away are taken out. `player` has
    // made its own step already.
    void step(const CellMap& map, const SolidTable& solids, const Body& player);

    // For the player's own step: how far it may go, and the bodies near it.
    Span3 room(const Body& body);
    void near(const Body& body, double metres, std::vector<Body>& out);
    std::size_t size() const { return things_.count<Head, Walker>(); }

    // Stands for all of them, with all that their next step depends on. Two runs that did the same have the same.
    std::uint64_t fingerprint();
    double farthest() const { return rules_.farthest; }

private:
    void look();

    Things& things_;
    Jobs& jobs_;
    CreatureRules rules_;
    Crowd crowd_;
    bool looked_ = false;  // false when somebody has come, gone or been moved since crowd_ was told
    std::uint64_t steps_ = 0;
    std::uint32_t dice_ = 2463534242;
};

// Land as a Player walks on it, with these creatures there.
template <WalkedLand Land>
struct LandWithCreatures {
    const Land& land;
    Creatures& creatures;
    const CellMap& cells() const { return land.cells(); }
    const SolidTable& solids() const { return land.solids(); }
    Span3 room(const Body& body) const { return creatures.room(body); }
};

}  // namespace engine
