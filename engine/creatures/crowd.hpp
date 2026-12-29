// Who stands where, so that bodies do not pass through each other.
//
// Everybody moves at once, on all threads, so nobody can know where the others will be. But two boxes that do not touch have
// a gap between them along at least one axis. If along the widest gap each goes no further than half of it, they cannot meet,
// whatever else they do. So before a step each body gets a room of its own: up to the middle of the gap to each one near.
// Rooms never overlap, and a body never leaves its room; no speed is too high, and the order of the threads means nothing.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/physics/bodies.hpp"
#include "engine/things/near.hpp"
#include "engine/things/things.hpp"

namespace engine {

struct Elbow {
    Span3 room;
    int axis = 0;     // where two stand in each other all the same, because one was put there: the way out,
    int push = 0;     // to the lower side (-1), to the higher one (1), or no need
};

class Crowd {
public:
    // Takes the places of all things that have a Walker. Again whenever they have moved.
    void look(Things& things, Jobs& jobs, float seconds);

    // For one of them, while all the others move as well. `still` is one more body that stands still meanwhile, or nullptr.
    Elbow elbow(const Body& body, Thing self, const Body* still, float seconds) const;
    // For somebody else, while all of them stand still.
    Span3 room(const Body& body, float seconds) const;
    bool is_free(const Span3& box) const;

    // visit(Thing, const Span3& box) for all whose boxes may be less than `way` from this body, and some a little further away.
    template <typename Visit>
    void each_near(const Body& body, Grains way, Visit&& visit) const {
        // The grid knows the middles of the feet, so the reach is that between two of those.
        const auto metres = [](Grains grains) { return static_cast<double>(grains) / static_cast<double>(kGrains); };
        const double flat = metres(body.half_width + widest_ + way), up = metres(std::max<Grains>(body.height, highest_) + way);
        grid_.each_within(place_of(body.at), std::sqrt(2 * flat * flat + up * up) + 0.001, [&](const NearGrid::Entry& entry, double) { visit(entry.thing, boxes_[entry.thing.slot]); });
    }
    std::size_t size() const { return grid_.size(); }

private:

    NearGrid grid_{4};
    std::vector<Span3> boxes_;  // by the slot of the thing
    // Of all together: the furthest that anybody can go in a step, and the largest body.
    Grains furthest_ = 0, widest_ = 0, highest_ = 0;
};

}  // namespace engine
