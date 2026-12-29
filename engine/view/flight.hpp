// Flying about freely, through walls too: for looking at a world before anyone can walk in it.
#pragma once

#include "engine/platform/actions.hpp"
#include "engine/view/camera.hpp"

namespace engine {

// Where the head points. Yaw 0 looks north and grows to the right, so a quarter turn looks east; pitch is positive upwards.
struct Gaze {
    double yaw = 0, pitch = 0;  // in radians

    static Gaze towards(Place from, Place to);
    void turn(const Actions& actions);  // never quite straight up or down, where left and right would swap
    // `degrees` is the angle of view from left to right.
    Camera camera(Place eye, float degrees, int width, int height) const;
};

struct Flight {
    Place eye;
    Gaze gaze;
    double speed = 20;  // metres a second; five times as much when fast
    Vec3 velocity{};    // follows the player's wish softly

    // `rise`: straight up, -1 to 1.
    void step(const Actions& actions, float rise, bool fast, double seconds);  // gets to the same place at any number of frames a second
};

}  // namespace engine
