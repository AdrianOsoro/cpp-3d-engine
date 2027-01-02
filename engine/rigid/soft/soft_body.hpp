// What bends, stretches and wobbles: cloth, flags, nets, jelly, rubber, cushions. It is made of points with weight. What holds them together are ties
// between two of them and pieces between four, both with the stiffness of a true material.
//
//   SoftBody flag(cloth({.wide = 3, .high = 2}), {{0, 5, 0}, {}});
//   flag.hold(0);
//   each step:   flag.act(world, seconds);   world.step(seconds);
//
// It rests on bodies and ground, and pushes back: a crate lies in a hammock and makes it sag. Its points feel all of them, and its skin the corners of
// boxes. A ball smaller than the way from one point to the next slips through, and it feels neither itself nor another soft body.
//
// Each step is cut into many small ones, and each of these looks once at every tie and piece ("extended position based dynamics": Macklin et al., "Small
// Steps in Physics Simulation", 2019; Macklin and Mueller, "A Constraint-based Formulation of Stable Neo-Hookean Materials", 2021).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/rigid/soft/eights.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct SoftPlan {
    std::vector<Vec3> points;   // at rest
    std::vector<float> weighs;  // kg each
    struct Tie {
        std::uint32_t one = 0, two = 0;
        float gives = 0;    // metres for each newton: 0 is a wire
        bool pulls = false; // only: as a rope, which does not push
    };
    std::vector<Tie> ties;
    struct Bend {  // three points that want to lie in one line, the middle one halfway
        std::uint32_t one = 0, middle = 0, two = 0;
        float gives = 0;  // metres for each newton with which the middle is pushed out
    };
    std::vector<Bend> bends;
    std::vector<std::array<std::uint32_t, 4>> pieces;  // tetrahedra: seen from the fourth corner the first three go clockwise
    float stiff = 1e5f;      // of the pieces, in pascal (Young's modulus): jelly 1e4, soft rubber 1e6
    float squeezes = 0.45f;  // Poisson's ratio: 0 cork, 0.5 keeps its volume whatever happens. Below 0.5
    float brakes = 0.01f;    // seconds: how strongly its insides brake each other. More: it wobbles less
    std::vector<std::uint32_t> skin;  // three points for each triangle of its surface, anticlockwise as seen from outside
    float thick = 0.02f;     // metres that a point keeps from what it touches
    float friction = 0.5f;
    float air = 1.2f;        // kg a cubic metre, for the wind. Only the skin feels it
    int parts = 16;          // each step is cut into so many. What is stiff and light needs more, or it looks softer than it is
};

class SoftBody {
public:
    // Throws std::invalid_argument if a number of a point is wrong, a point weighs nothing, or a piece is flat or inside out.
    SoftBody(SoftPlan plan, const Transform& where);

    // A point that stays where it is, or on a body, wherever that goes: a flag on its pole. The body feels the pull.
    void hold(std::uint32_t point);
    void hold(std::uint32_t point, const World& world, BodyId body);
    void put(std::uint32_t point, Place at);  // one that is held, but on no body: a hand that pulls
    void let_go(std::uint32_t point);
    void push(std::uint32_t point, Vec3 push);  // newton seconds. Wakes it
    void push_all(Vec3 speed);                  // metres a second, for each point
    void wake() { still_ = 0, asleep_ = false; }

    // Before each step of the world, with the same seconds.
    void act(World& world, float seconds, Vec3 wind = {});
    // The same in two halves, for many at once: the first only reads the world, the second gives the bodies there their pushes.
    void move(const World& world, float seconds, Vec3 wind = {});
    void push_back(World& world, float seconds);

    // Its points now, counted from origin().
    std::span<const Vec3> points() const { return at_; }
    std::span<const Vec3> speeds() const { return speed_; }
    Place origin() const { return origin_; }
    Place at(std::uint32_t point) const { return origin_ + at_[point]; }
    const SoftPlan& plan() const { return plan_; }
    bool asleep() const { return asleep_; }
    float volume() const;  // of all pieces

private:
    // Each of these is eight that share no point (eights.hpp).
    struct Ties {
        std::array<Which, 2> points;
        Eight length, from, gives;  // from: so long it has to be before it does anything
    };
    struct Bends {
        std::array<Which, 3> points;  // one, middle, two
        Eight gives;
    };
    struct Pieces {
        std::array<Which, 4> points;
        Eight33 back;  // from its edges as they are to how it is bent
        Eight shape_gives, volume_gives;
    };
    struct Faces {  // of the skin
        std::array<Which, 3> points;
    };
    struct Holder {
        std::uint32_t point;
        BodyId body;   // or none
        Vec3 on_body;  // as the body sees it
    };
    struct Near {  // a body in this step, as its points feel it
        BodyId body;
        Vec3 middle, velocity, spin;
        Vec3 moved, turned;  // since the step began
        Vec3 push, turning;  // newton seconds, newton metre seconds: what it gets
        bool moves = false, sleeps = false;
    };
    struct Contact {  // between a body and a point, or a triangle of the skin
        std::array<std::uint32_t, 3> points;
        std::array<float, 3> shares;  // how much of the push each gets; of a single point 1, 0, 0
        std::uint32_t near;
        Vec3 out, on_body;  // out: away from the body, of length 1. on_body: from its middle
        float gives;        // what a push of 1 along `out` does to the body's speed there
        float grip, gap;    // friction; how far the point was from the body when the step began, below 0: in it
    };
    void find_contacts(const World& world, float seconds);
    void touch_corners(const World& world, const Standing& body, Vec3 middle, float reach);
    Vec3 middle_of(const Contact& contact, const std::vector<Vec3>& of) const;
    void part(const World& world, Vec3 wind, float seconds, bool forwards);
    void blow(Vec3 wind, float seconds);
    void lay_ties();
    void lay_pieces();
    void hold_together(float seconds, bool forwards, bool braking);  // braking: not where they are, but how fast
    void solve(const Ties& ties, float seconds, bool braking);
    void solve(const Pieces& pieces, float seconds);
    void solve(const World& world, const Contact& contact, float seconds);
    void solve(const World& world, const Holder& holder, float seconds);
    void solve(const Bends& bends, float seconds, bool braking);
    std::uint32_t near_of(const World& world, BodyId body);
    void push_near(const World& world, Near& near, Vec3 arm, Vec3 push, float seconds);
    template <std::size_t kPoints>
    void settle(const std::array<Which, kPoints>& points, const std::array<Eight3, kPoints>& ways, const Eight& wrong, const Eight& gives, const Eight::Truths& which, float seconds, bool braking);
    void fall_asleep(const World& world, float seconds);

    SoftPlan plan_;
    Place origin_;
    std::vector<Vec3> at_, was_, speed_, began_, rests_;  // was_: before this part; began_: before this step; rests_: since it is still
    std::vector<float> per_kilo_;                 // 0: held by no body
    std::vector<Ties> ties_;
    std::vector<Bends> bends_;
    std::vector<Pieces> pieces_;
    std::vector<Ties> brakes_;  // along the edges of the pieces: they only brake
    std::vector<Faces> faces_;
    std::vector<Holder> holders_;
    std::vector<Near> near_;
    std::vector<World::Carried> held_up_;  // what it did to bodies in the last step that it was awake: for when something strikes them
    std::vector<Contact> contacts_;
    std::vector<Standing> standing_;
    float shear_ = 0, bulk_ = 0;  // of the material, in pascal
    unsigned parts_ = 0;  // so far
    float still_ = 0, passed_ = 0;  // seconds; passed_: of this step
    bool asleep_ = false, disturbed_ = false, moved_ = false;  // disturbed_: someone has let go of it, or taken hold
};

// act() for all of them, on as many threads as there are. The result is the same on any number.
void act(World& world, std::span<SoftBody> bodies, float seconds, Vec3 wind = {}, Jobs* jobs = nullptr);

}  // namespace engine::rigid
