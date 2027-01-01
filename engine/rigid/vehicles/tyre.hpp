// What holds a wheel to the road. Only arithmetic: no world, no car.
#pragma once

namespace engine::rigid {

// How hard a tyre holds, as a part of the most it can, when its tread moves over the road with `slip` of the speed at which it rolls: 1 at a slip of
// 0.12, and 0.81 when it slides (Pacejka's "magic formula", with numbers that fit a road tyre on tar).
float tyre_holds(float slip);

// The tread's speed over the road, along the wheel and across it, and what a push of 1 changes about each.
struct Tread {
    float along = 0, across = 0;            // metres a second, if the tyre did nothing
    float along_gives = 0, across_gives = 0;  // metres a second for each newton second
};
struct Pull {
    float along = 0, across = 0;  // newton seconds, against the tread's way over the road
    float wrong = 0;              // by what part, if the search for it ended too early
};
// The push with which the tyre answers within a step. It fits the slip that is left at the end of the step, not that of its beginning: a wheel is so
// light and a tyre so stiff that it would else spin and stand in turns. `most`: newton seconds; `rolls`: metres a second.
Pull tyre_pull(const Tread& tread, float most, float rolls);

}  // namespace engine::rigid
