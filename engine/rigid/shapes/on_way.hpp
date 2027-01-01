// Does something that moves far in one step touch something else on its way? Only geometry, like touch.hpp.
#pragma once

#include "engine/rigid/shapes/touch.hpp"

namespace engine::rigid {

// Half as thick as it is where it is thinnest.
float thinnest(const Solid& solid);

// Is some point of `b` nearer to `a` than `reach`? With 0: are they inside each other?
bool touches(const Solid& a, const Transform& at, const Solid& b, const Transform& where, float reach);

struct Places {
    float most = 1000, wanted = 0;  // wanted: so many it would take, if that is more they were farther apart
};
// The same anywhere on the way of `b`, a straight one that ends at `end` and is `way` long. It is asked at places that overlap by half, a thousand
// at most unless `places` says otherwise, and only where the two are near each other at all. `b` does not turn on the way.
bool touches_on_way(const Solid& a, const Transform& at, const Solid& b, const Transform& end, Vec3 way, float reach, Places* places = nullptr);

}  // namespace engine::rigid
