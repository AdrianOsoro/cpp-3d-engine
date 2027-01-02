// Works out the light that surfaces throw on each other (bounced_light.hpp) beside the pictures: when a door opens, a lamp goes out or the sun moves, the old
// light is shown until the new one is there, and no picture waits for it.
//
//   if (beside.update(scene_light, day, number_of_day)) { painter.throw_light(beside.last()); }     in each frame
#pragma once

#include <cstdint>
#include <memory>

#include "engine/base/errands.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/daylight.hpp"

namespace engine {

class LightBeside {
public:
    explicit LightBeside(Errands& errands);  // which must live longer
    ~LightBeside();
    LightBeside(const LightBeside&) = delete;
    LightBeside& operator=(const LightBeside&) = delete;

    // `light`: what stands there now; only read, and only before this returns. `number`: another one for each other day. True: last() is new.
    // What changes while the last errand is still at it is taken up as soon as that is done. If one fails, for want of memory perhaps, the log says so, the old light
    // stays, and it is tried again: after kFirstWait updates, and after twice as many each further time it fails.
    bool update(const BouncedLight& light, const Daylight& day, std::uint64_t number);
    // What is shown already is the light of these, because someone has waited for it.
    void is_known(const BouncedLight& light, std::uint64_t number) { revision_ = light.revision(), number_ = number, asked_ = true; }
    LightProbes last() const;  // stays until the next update()
    static constexpr int kFirstWait = 60, kLongestWait = 60 * 64;
    bool settled() const { return !under_way_; }

private:
    struct Work;
    Errands& errands_;
    std::shared_ptr<Work> work_;
    std::uint64_t revision_ = 0, number_ = 0;  // of what was asked for last
    bool under_way_ = false, asked_ = false;
    int wait_ = kFirstWait, waits_ = 0;  // how long after the next failure, and how long it still is
};

}  // namespace engine
