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

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"

namespace engine {

struct Hangs {
    Thing on;
    Local where;
};

// So many times as large as it was modelled, each way above 0. Without it: as it was modelled. Whatever hangs on a thing grows with it and moves outward as much,
// so Hangs::where is measured as if the parent had its own size. Therefore `by` has to be the same each way for whoever carries others: turned within a parent
// that is wider than high, a child would have to be skewed, and no turn and size can say that. Its Pose is right all the same; bodies and the like do not grow.
struct Sized {
    Vec3 by{1, 1, 1};
};
inline constexpr double kSmallestSize = 1.0 / 65536, kLargestSize = 65536;  // whole powers of two, so that a float holds them as they are
constexpr bool is_even(const Sized& size) { return size.by.x == size.by.y && size.by.y == size.by.z; }
inline constexpr const char* kSkewed = "its size is not the same each way, so what hangs on it and is turned would have to be skewed: only what carries nothing may have such a size";

// How many times larger all becomes that hangs on `carrier`: its own size and that of all those on whom it hangs. 1 for what is gone. Throws std::logic_error if
// one of them has a size that is not the same each way, or if they hang on each other in a ring.
float carried_size(Things& things, Thing carrier);
// Where a thing belongs that hangs so on a parent that stands there and makes all it carries so many times larger.
Pose carried_pose(const Pose& parent, const Local& where, float larger);

// Not inside a loop over the things. False, and nothing is changed, if one of them is gone or has no Pose, if `on` has a size that is not the same each way,
// or if it hangs on `child` itself, directly or through others. The child is at its place at once; its Before stays as it is.
bool hang(Things& things, Thing child, Thing on, const Local& where);
// The same, but it stays where it is now, and as large.
bool hang_as_it_is(Things& things, Thing child, Thing on);

// Keeps its lists between calls, so that it need not ask for memory in each step.
class Family {
public:
    // Puts every thing that hangs where it belongs: those first on whom others hang. What has lost its parent stays where it was and
    // hangs on nobody from then on; it then has only its own size. Not inside a loop over the things. Throws std::logic_error as carried_size() does.
    void follow(Things& things, Jobs& jobs);

private:
    struct Child {
        Thing self;
        const Hangs* hangs;
        Pose* pose;
        const Pose* parent;
        std::uint32_t depth;
        float larger;  // carried_size() of the parent
    };
    std::vector<Child> children_, by_depth_;
    std::vector<std::uint32_t> of_slot_;    // where in children_ a thing is
    std::vector<std::uint32_t> way_, from_;  // from_: where in by_depth_ each depth begins
};

}  // namespace engine
