// What lies beyond the scene: the sun as the disc it is, the sky, land under it, and the air between. All of it is the Daylight that the card gets too.
//
// A Daylight says of the sky what one sees of it, and beside that how much light comes from it: for then houses and trees stand before its lower part, which nobody
// sees in a picture. So that both are as it says, a look that is wide (from a dull surface) meets the houses, one that is narrow (from a mirror, or from the eye) the
// clear sky, and between them it is mixed, as soften() in view/daylight.cpp does.
#pragma once

#include <optional>

#include "engine/base/maths.hpp"
#include "engine/view/daylight.hpp"

namespace engine::still {

class Beyond {
public:
    // `even`: nothing but the same light from all sides, and no air.
    explicit Beyond(const Daylight& day, std::optional<Vec3> even = {});

    Vec3 seen(Vec3 way) const;              // by the eye
    Vec3 arrives(Vec3 way, Vec3 wide) const;  // `wide`: see Scatter::Sent, each colour by itself

    bool has_sun() const { return has_sun_; }
    Vec3 to_sun() const { return day_.to_sun; }
    Vec3 sun_disc() const { return disc_; }  // what each point of it sends
    bool on_sun(Vec3 way) const;
    Vec3 to_sun(float a, float b) const;     // to some point of the disc; both from 0 to 1
    static float sun_chance();               // of each such way, per part of a whole sphere

    bool has_air() const { return air_metres_ > 0; }
    float air_metres() const { return air_metres_; }  // after so many, two thirds of the light are gone
    // What the air sends along `way` to the eye, if the sky shines on it, and if the sun does.
    struct Air {
        Vec3 of_sky, of_sun;
    };
    Air air(Vec3 way) const;

private:
    Daylight day_, without_sun_;
    std::optional<Vec3> even_;
    bool has_sun_;
    float air_metres_;
    Vec3 disc_, right_, up_;
};

}  // namespace engine::still
