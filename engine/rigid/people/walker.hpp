// Someone who walks among rigid bodies and over ground of any triangles: a capsule that always stands upright. No body of the world itself, since a body
// gets nowhere by wishing: it goes where it wants to as far as it is let, climbs steps, and pushes what is loose.
//
// (physics/walker.hpp is its counterpart in a world of cells.) The way it moves is that of Jolt's CharacterVirtual: whatever is near is a plane that it may not
// pass, and it slides along those that it meets.
//
// It crouches, climbs ladders and swims as well. Ladders and water are no bodies, so whoever moves it says in each step which are Nearby. What stands on
// something that moves goes with it: a sledge, a lift, a turntable.
#pragma once

#include <span>
#include <vector>

#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct PoolSetup;

struct WalkerRules {
    float radius = 0.3f, height = 1.8f;  // metres
    float crouched = 1.1f;               // metres: its height then, at least twice the radius
    float steepest = 0.87f;              // radians, 50 degrees: steeper ground is a wall going up, and one slides down it
    float step = 0.45f;                  // metres: so high a step is climbed, and so low a one walked down and not fallen from
    float grip = 14, grip_in_air = 2.5f; // how quickly the speed becomes the wished one, by 1/e in 1/grip seconds
    float gravity = 9.81f;
    float mass = 75;                     // kg, with which it stands on things
    float strength = 500;                // newtons, with which it pushes
    float climb = 1.6f, swim = 1.2f;     // metres a second at most, on a ladder and in the water
    float floats = 0.88f;                // the share of its height that is under water when it does nothing: the eyes look out
    float size() const { return radius / 0.3f; }  // against the walker that the lengths in walker.cpp and way_map.cpp are for
};

struct WalkerWish {
    Vec3 velocity{};    // metres a second, on the flat; y does not count
    float jump = 0;     // metres high, if it stands. On a ladder: leap off
    float up = 0;       // -1 to 1, on a ladder and in the water. Whoever walks against a ladder goes up by that alone
    bool crouch = false;
};

// Something to climb, such as a ladder, a rope or vines: an upright strip.
struct Ladder {
    Place foot;            // in the middle of its lower end
    float height = 3, width = 0.6f;
    Vec3 out{0, 0, 1};     // to the side from which it is climbed: level, length 1
    Vec3 velocity{};       // if it hangs on something that moves
};

struct Nearby {
    std::span<const Ladder> ladders{};
    const PoolSetup* water = nullptr;  // see pool.hpp
};

class Walker {
public:
    explicit Walker(Place feet, WalkerRules rules = {});

    void step(World& world, const WalkerWish& wish, float seconds, const Nearby& nearby = {});

    Place feet() const;
    Vec3 velocity() const { return velocity_; }
    bool on_ground() const { return on_ground_; }
    bool climbs() const { return climbs_; }
    bool swims() const { return swims_; }
    float height() const { return height_; }  // lower while it crouches, and for as long as there is no room to stand up
    Vec3 ground_side() const { return side_; }  // where the ground looks on which it stands

    // For who is as wide as WalkerRules has it at first, times WalkerRules::size().
    static constexpr float kApart = 0.01f;    // metres that it keeps from everything. Without it a wall that it slides along would stop it now and then
    static constexpr float kTouches = 0.01f;  // metres on top of that, at which it still stands

private:
    struct Wall {
        Vec3 out;
        float gap;
        BodyId body;
    };

    void go(World& world, const WalkerWish& wish, float seconds, const Nearby& nearby);
    void look(const World& world, float reach);
    bool too_steep(Vec3 out) const { return out.y < level_; }
    // At what is in the way: along it; along it, but over ground without getting slower; or no farther.
    enum class How { slides, walks, straight };
    // From where it is, as far along `way` as it can get.
    void move(const World& world, Vec3 way, How how);
    Vec3 slide(Vec3 way, How how);
    bool find_ground(const World& world, float deep);
    bool floor_below(const World& world, float deep);
    bool climb(const World& world, Vec3 way);
    void push_others(World& world, Vec3 wished, float seconds);
    void glide(const World& world, float seconds);

    void crouch(const World& world, bool wanted);
    void walk(World& world, const WalkerWish& wish, Vec3 wished, float seconds);
    const Ladder* ladder_here(std::span<const Ladder> ladders) const;
    bool holds_on(const Ladder& ladder, const WalkerWish& wish) const;
    void climb_ladder(World& world, const Ladder& ladder, const WalkerWish& wish, float seconds);
    float under_water(const PoolSetup* water) const;  // 0 to 1
    bool finds_bank(const World& world, Vec3 way, float high);
    void swim(World& world, const PoolSetup& water, float under, const WalkerWish& wish, float seconds);

    WalkerRules rules_;
    Solid solid_;
    float height_;                  // now
    float level_;                   // the cosine of the steepest
    Transform where_;               // of its middle
    Vec3 velocity_, side_{0, 1, 0}, carried_;  // carried_: how fast that on which it stands moves
    Vec3 bends_, base_;             // how that changes each second by its turning; and what it was in the last step,
    BodyId stands_on_, rode_;       // on this
    bool on_ground_ = false, climbs_ = false, swims_ = false;
    bool blocked_ = false;          // while it swims: something is in its way
    BodyId under_;                  // the loose body on which it stood
    struct Short {
        float by = 0;               // metres
        BodyId wall;                // the last that it met
    };
    Short short_;                   // of where it should have got in this step, when it had met too many walls; World::tell. Not of ways that it only tried
    std::vector<Meeting> near_;     // these only save asking for memory
    std::vector<Wall> walls_;
};

}  // namespace engine::rigid
