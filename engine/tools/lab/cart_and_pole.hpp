// A pole on a cart that runs on a rail: the exercise on which control engineers try their methods ("inverted pendulum"). The cart runs on a slider, the
// pole hangs on a hinge, and a motor pushes the cart. Whoever keeps the pole upright gets only what sensors would tell and says how hard to push, so it
// can be something in this program or something outside it.
#pragma once

#include <array>

#include "engine/rigid/world/world.hpp"

namespace lab {

// x to the east, and the pole's angle from straight up, more than 0 when it leans to the east.
struct Seen {
    float at = 0, speed = 0;    // metres and metres a second, of the cart from the middle of its rail
    float angle = 0, spin = 0;  // radians, from -pi to pi, and radians a second
};

// Weights and lengths, as someone would measure them who wants to keep the pole upright.
struct CartNumbers {
    float cart, pole;        // kilograms, the pole with its ball
    float to_middle;         // metres from the hinge to the middle of the pole's weight
    float inertia;           // kg m2, of the pole about its hinge
    float gravity = 9.81F;
};

class CartAndPole {
public:
    static constexpr float kReach = 1.7F;                                                       // how far the cart gets from the middle, metres
    static constexpr engine::Vec3 kCart{0.2F, 0.07F, 0.13F}, kPole{0.014F, 0.5F, 0.014F};     // half of each edge
    static constexpr float kBall = 0.05F, kBefore = 0.21F;                                      // its radius, and how far the pole is before the rail
    static constexpr float kStrongest = 80;                                                     // newtons that the motor can push

    // The pole hangs down. `middle`: of the rail. The rail itself never moves and is for the scene to draw.
    CartAndPole(engine::rigid::World& world, engine::Place middle);

    Seen seen() const;
    // For the next step: newtons, to the east. 0: the motor lets go.
    void push(float newtons);
    // The motor holds the cart, as when it gets no answer.
    void brake();

    const CartNumbers& numbers() const { return numbers_; }
    engine::rigid::BodyId cart() const { return cart_; }
    engine::rigid::BodyId pole() const { return pole_; }  // a whole: the rod, and the ball at its end
    engine::rigid::BodyId ball() const;

private:
    engine::rigid::World& world_;
    engine::rigid::BodyId cart_, pole_;
    engine::rigid::JointId runs_, turns_;
    CartNumbers numbers_{};
};

// Keeps the pole upright. If it falls it waits until the pole has calmed down a little, swings it up again and goes on.
class PoleKeeper {
public:
    enum class Does { rests, swings_up, balances, fallen };

    PoleKeeper(const CartNumbers& numbers, float seconds);  // `seconds`: how long each push lasts

    float push(const Seen& seen);  // newtons, for the next step
    Does does() const { return does_; }
    int since() const { return since_; }  // steps
    const std::array<double, 4>& gains() const { return gains_; }

private:
    void now(Does does) { does_ = does, since_ = 0; }
    float swing_up(const Seen& seen) const;

    CartNumbers numbers_;
    std::array<double, 4> gains_{};  // newtons for each metre, metre a second, radian and radian a second
    Does does_ = Does::rests;
    int since_ = 0;
};

}  // namespace lab
