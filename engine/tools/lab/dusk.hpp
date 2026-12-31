// The light after the sun is gone, for scenes about lamps.
#pragma once

#include "engine/view/daylight.hpp"

namespace lab {

// `left`: of the light of the sky; of the sun much less.
inline engine::Daylight dusk(float left) {
    using namespace engine;
    Daylight day = daylight_at(unit({-0.8F, 0.06F, 0.5F}));
    day.sun_light = day.sun_light * (left * 0.4F);
    for (Vec3& sky : day.sky_light) {
        sky = sky * left;
    }
    for (std::array<float, 4>& sky : day.sky) {
        for (float& part : sky) {
            part *= left;
        }
    }
    day.exposure = Daylight{}.exposure;  // the lamps are to be bright here, and the rest dark
    return day;
}

}  // namespace lab
