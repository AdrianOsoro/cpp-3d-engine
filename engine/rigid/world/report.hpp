// What the world could not reckon as it should. It has to end a search somewhere, slow what whirls too fast and keep what lies in something from being
// shot out, and in a game that is right; but nobody should have to guess whether it happened. Each kind is counted here, with its worst case.
//
//   if (world.report().of(Limit::spin).last > 0) { ... }
//
// With Rules::exact those limits are lifted where that is possible, and the others throw LimitHit at the end of the step.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/rigid/world/joint.hpp"

namespace engine::rigid {

enum class Limit : std::uint8_t {
    // These change the result. Exact: what stands behind the value.
    spin,         // radians a second with which something would have turned, and was slowed. Exact: lifted, but for what has joints
    push_out,     // metres a second with which two bodies should have left each other, and did so more slowly. Exact: lifted
    layers,       // bodies that lie on each other, more than it was followed through how much rests on each. Exact: lifted, unless they lie on each other in a ring
    way,          // places at which something fast should have been looked at on its way, and were farther apart. Exact: lifted to a million, then it throws
    outline,      // corners that an outline of contact should have had. Exact: throws
    not_finite,   // something is nowhere, or infinitely fast. Exact: throws
    walker,       // metres that a walker should still have gone, after as many walls as it looks at in one step. Exact: throws
    tyre,         // by what part the push of a tyre was still wrong when the search for it ended. Exact: throws
    wheels,       // newton seconds that the wheels of a car still changed when they stopped taking turns. Exact: lifted to a thousand rounds, then it throws
    breaking,     // the part of the loads that no seam had taken yet when something was asked whether it breaks. Exact: throws
    // These only say how good the result is, or what was done on purpose; they never throw.
    deep,         // metres that two bodies lie in each other, where more than four times what they may
    joint_open,   // metres that a joint gapes, where more than a centimetre
    burdened,     // kilos by which something was made more sluggish, since so much lies on it (World::find_loads)
    fell_asleep,  // joules that were taken away when something fell asleep
    kCount
};
std::string_view name_of(Limit limit);

struct Told {
    std::size_t last = 0, all = 0;  // how often in the last step, and since the world began
    double most = 0;                // the worst of all, in the unit that stands beside the limit,
    BodyId body{};                  // and whose it was; that body may be gone by now
    double sum = 0;                 // of all of them
};

class Report {
public:
    const Told& of(Limit limit) const { return told_[static_cast<std::size_t>(limit)]; }
    bool clean() const;  // nothing so far has changed a result
    std::string text() const;  // a line for each kind that came up, for a log

private:
    friend class World;
    void begin_step();
    void tell(Limit limit, double value, BodyId body);
    std::array<Told, static_cast<std::size_t>(Limit::kCount)> told_;
};

// The step that threw it is done, and the world can be looked at; what it says is no longer exact.
class LimitHit : public std::runtime_error {
public:
    LimitHit(Limit limit, const Report& report);
    Limit limit;
    Report report;
};

}  // namespace engine::rigid
