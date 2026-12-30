// Someone who walks among rigid bodies and over ground of any triangles: a capsule that always stands upright. No body of the world itself, since a body
// gets nowhere by wishing: it goes where it wants to as far as it is let, climbs steps, and pushes what is loose.
//
// (physics/walker.hpp is its counterpart in a world of cells.) The way it moves is that of Jolt's CharacterVirtual: whatever is near is a plane that it may not
// pass, and it slides along those that it meets.
#pragma once

#include <vector>

#include "engine/rigid/world.hpp"

namespace engine::rigid {

struct WalkerRules {
    float radius = 0.3f, height = 1.8f;  // metres
    float steepest = 0.87f;              // radians, 50 degrees: steeper ground is a wall going up, and one slides down it
    float step = 0.45f;                  // metres: so high a step is climbed, and so low a one walked down and not fallen from
    float grip = 14, grip_in_air = 2.5f; // how quickly the speed becomes the wished one, by 1/e in 1/grip seconds
    float gravity = 9.81f;
    float mass = 75;                     // kg, with which it stands on things
    float strength = 500;                // newtons, with which it pushes
};

struct WalkerWish {
    Vec3 velocity{};    // metres a second, on the flat; y does not count
    float jump = 0;     // metres high, if it stands
};

class Walker {
public:
    explicit Walker(Place feet, WalkerRules rules = {});

    void step(World& world, const WalkerWish& wish, float seconds);

    Place feet() const;
    Vec3 velocity() const { return velocity_; }
    bool on_ground() const { return on_ground_; }
    Vec3 ground_side() const { return side_; }  // where the ground looks on which it stands

private:
    struct Wall {
        Vec3 out;
        float gap;
    };

    void look(const World& world, float reach);
    bool too_steep(Vec3 out) const { return out.y < level_; }
    // At what is in the way: along it; along it, but over ground without getting slower; or no farther.
    enum class How { slides, walks, straight };
    // From where it is, as far along `way` as it can get.
    void move(const World& world, Vec3 way, How how);
    Vec3 slide(Vec3 way, How how) const;
    bool find_ground(const World& world, float deep);
    bool floor_below(const World& world, float deep);
    bool climb(const World& world, Vec3 way);
    void push_others(World& world, Vec3 wished, float seconds);

    WalkerRules rules_;
    Solid solid_;
    float level_;                   // the cosine of the steepest
    Transform where_;               // of its middle
    Vec3 velocity_, side_{0, 1, 0}, carried_;  // carried_: how fast that on which it stands moves
    bool on_ground_ = false;
    BodyId under_;                  // the loose body on which it stood
    std::vector<Meeting> near_;     // these only save asking for memory
    std::vector<Wall> walls_;
};

}  // namespace engine::rigid
