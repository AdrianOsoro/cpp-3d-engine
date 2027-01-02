// Something on wheels: a car, a truck, a tractor with a trailer. Its body is any body of the world, and may lie on its roof like any other; the wheels
// are no bodies. Each one feels for the road below it, holds the body up with a spring, and pushes along the road as hard as its tyre holds.
//
//   Car car(world, chassis, small_car());
//   each step:   car.drive(world, {.gas = 1, .steer = -0.3f}, seconds);   world.step(seconds);
//
// The body looks north (-z), and its middle is the car's centre of mass: the lower, the harder it is to tip over. A whole of several solids gets axes
// of its own from World::add_whole(); then CarPlan::lies says how the car lies in them.
#pragma once

#include <cstddef>
#include <vector>

#include "engine/rigid/vehicles/gearbox.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct WheelPlan {
    Vec3 at;                    // the hub, from the body's middle, when the car stands on level ground
    float radius = 0.32f, wide = 0.2f;
    float grip = 1.67f;         // as Setup::friction: on a road with 0.6 that makes 1, a good tyre on dry tar
    float brakes = 1500;        // newton metres
    bool steers = false, driven = false, parks = false;  // parks: the hand brake holds it
};

struct CarPlan {
    std::vector<WheelPlan> wheels;
    MotorPlan motor;
    Quat lies{};                         // from the car's axes (x right, y up, z back) to the body's: back(world.where(body).turn) * how the car stands
    float hertz = 1.5f, damping = 0.4f;  // of the springs: how often the car would bob in a second, and how soon that ends (1: at once)
    float travel = 0.12f;                // metres that a wheel can go up from where it is at rest
    float anti_roll = 0.5f;              // of the springs' stiffness: how much the two wheels of an axle hold each other level
    float most_steer = 0.6f, steers_in = 0.25f;  // radians, and seconds from straight on until there
    float drag = 0.4f;                   // newtons at 1 m/s, with the square of the speed: half of air's 1.2 times the front (2.2 m2) times 0.3
    float rolls_hard = 0.012f;           // of the load: what the tyres take away by being pressed flat
    float shares = 0.3f;                 // how much of the difference in speed the two driven wheels of an axle give each other each step. 0: a plain differential
    bool keeps_grip = true;              // brakes let go before a wheel stands, and the motor before one spins (ABS and traction control)
};
CarPlan small_car();  // front wheels steer, rear wheels drive: 1.2 t, 2.5 m from axle to axle

struct Controls {
    float gas = 0, brake = 0;  // 0 to 1
    float steer = 0;           // -1: left, 1: right
    bool backwards = false, hand_brake = false;
};

class Car {
public:
    // Throws std::invalid_argument if there is no wheel, or one that cannot be.
    Car(const World& world, BodyId body, CarPlan plan);

    // Before each step of the world. Asks for the body to be alive.
    void drive(World& world, const Controls& controls, float seconds);

    struct Wheel {
        float turns = 0;      // radians a second, forwards
        float angle = 0;      // how far it has turned, for the picture
        float steers = 0;     // radians to the right
        float up = 0;         // metres from where it is at rest
        bool stands = false;  // on something:
        BodyId on{};
        Place at;             // there
        Vec3 out;             // which faces that way
        float load = 0;       // newtons
        float slides = 0;     // metres a second of the tread over the road: for the noise, the smoke and the marks
        float slips = 0;      // the same along the road only, as a part of how fast it rolls: below 0 it brakes
    };
    const std::vector<Wheel>& wheels() const { return wheels_; }
    const CarPlan& plan() const { return plan_; }
    BodyId body() const { return body_; }
    Transform hub(const Transform& body, std::size_t wheel) const;  // where to draw it: its axle is the turn's x
    Transform stands(const Transform& body) const { return {body.at, body.turn * plan_.lies}; }  // the car in its own axes: x right, y up, z back
    float speed(const World& world) const;                          // metres a second, forwards
    int gear() const { return gears_.gear(); }
    float revolutions() const { return gears_.revolutions(); }

private:
    struct Hold;
    struct Moving;
    void find_loads(float mass);
    void steer_wheels(float wanted, float seconds);
    void find_road(const World& world, std::size_t wheel, const Transform& body);
    void find_roads(const World& world);
    void run_motor(const World& world, const Controls& controls, float seconds);
    void share_turning(const World& world, float turning, float seconds);
    float inertia(std::size_t wheel) const;
    Hold hold_of(const World& world, std::size_t wheel, float seconds) const;
    float brakes_with(std::size_t wheel, const Controls& controls, float load, float grip, float careful) const;
    float push_up(Moving& car, Hold& hold) const;
    float push_along(Moving& car, Hold& hold, const Controls& controls, float seconds);
    void press_on_road(World& world, const Moving& car, const Hold& hold, float seconds);

    BodyId body_;
    CarPlan plan_;
    std::vector<Wheel> wheels_;
    std::vector<float> carries_;     // kilos that rest on each wheel when it stands level
    std::vector<std::size_t> beside_;  // the other wheel of its axle, or itself
    std::vector<Standing> near_;
    std::vector<World::Carried> held_up_;  // what it did in the last step that it was awake, to itself and to the road: for when something strikes it
    Gearbox gears_;
    float steer_ = 0, goes_ = 0;  // -1 to 1; metres a second at the beginning of this step
};

}  // namespace engine::rigid
