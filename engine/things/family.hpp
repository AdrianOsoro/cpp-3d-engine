// Things that hang on other things: a wheel on a car, a lamp in a hand, a hat on whoever walks. Each says on whom it hangs and where it
// is as seen from there; its Pose then follows from the other's.
//
//   Family family;
//   hang(things, wheel, car, {{0.8F, 0.3F, -1.2F}, {}});
//   ... all that moves by itself moves ...
//   family.follow(things, jobs);         // once in each step, after that
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"

namespace engine {

struct Hangs {
    Thing on;
    Local where;
};

// Not inside a loop over the things. False, and nothing is changed, if one of them is gone or has no Pose, or if `on` hangs on `child`
// itself, directly or through others. The child is at its place at once; its Before stays as it is.
bool hang(Things& things, Thing child, Thing on, const Local& where);
// The same, but it stays where it is now.
bool hang_as_it_is(Things& things, Thing child, Thing on);

// Keeps its lists between calls, so that it need not ask for memory in each step.
class Family {
public:
    // Puts every thing that hangs where it belongs: those first on whom others hang. What has lost its parent stays where it was and
    // hangs on nobody from then on. Not inside a loop over the things.
    void follow(Things& things, Jobs& jobs);

private:
    struct Child {
        Thing self;
        const Hangs* hangs;
        Pose* pose;
        const Pose* parent;
        std::uint32_t depth;
    };
    std::vector<Child> children_, by_depth_;
    std::vector<std::uint32_t> of_slot_;    // where in children_ a thing is
    std::vector<std::uint32_t> way_, from_;  // from_: where in by_depth_ each depth begins
};

}  // namespace engine
