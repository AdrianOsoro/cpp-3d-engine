#include "engine/rigid/vehicles/car.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

#include "engine/base/trig.hpp"
#include "engine/rigid/shapes/ray.hpp"
#include "engine/rigid/vehicles/tyre.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr int kRounds = 10;            // how often the wheels take turns within a step at most, until what one does to the others is settled:
constexpr int kRoundsExact = 1000;
constexpr float kSettled = 1e-3f;      // when no push changes by more than this part of the car's weight
constexpr float kWheelWeighs = 260;    // kg a cubic metre: tyre, rim and brake of a car's wheel come to 17
constexpr float kStop = 10;            // times as stiff as the spring is what a wheel meets at the end of its travel
constexpr float kReachesOn = 0.3f;      // metres farther than its wheels a car looks for what lies on the road
constexpr float kFlattest = 0.2f;      // how much of its push a road has to turn upwards to carry a wheel. What is steeper is a wall
constexpr float kBestSlip = 0.12f;     // where a tyre holds hardest, see tyre.hpp
constexpr float kHandBrake = 2;         // times as strong as the foot's, on the wheels that it holds
constexpr float kCreeps = 0.5f;         // metres a second: of a slower wheel the slip is reckoned as if it rolled so fast
constexpr float kSlow = 2;             // metres a second: slower than that brakes may hold a wheel fast
constexpr std::array<float, 5> kFeels{0, -0.45f, 0.45f, -0.9f, 0.9f};  // radians round the wheel's lower half: where it feels for the road

}  // namespace

// One wheel within one step. The pushes are newton seconds, on the car.
struct Car::Hold {
    std::size_t wheel = 0;
    Vec3 arm{}, out{}, forward{}, side{};  // to where it touches, from the car's middle; along the road and across; and out of the road
    Vec3 road{};                        // how fast the road itself moves there
    float up_gives = 0, along_gives = 0, side_gives = 0;  // what a push of 1 does to the speed there
    float free = 0;                     // how fast the wheel would turn at the end of the step, if neither the road nor the brake held it
    float slack = 0, wanted = 0;        // of the spring, see below
    float grip = 0, rolls = 0;
    float careful = 1;
    float up = 0, along = 0, across = 0;
};

// The car within one step: how fast it would be at its end, with all pushes so far.
struct Car::Moving {
    const World& world;
    BodyId body;
    Vec3 velocity, spin, force{}, turning{};  // force and turning: newton seconds, newton metre seconds
    float wrong = 0;  // of the push of a tyre, see Pull

    void push(Vec3 arm, Vec3 by) {
        const Vec3 turns = cross(arm, by);
        velocity = velocity + by * (1 / world.mass(body)), spin = spin + world.spun_by(body, turns);
        force = force + by, turning = turning + turns;
    }
    Vec3 over_road(const Hold& h) const { return velocity + cross(spin, h.arm) - h.road; }
};

namespace {

// How much of what the tyre can hold a careful driver asks for: almost all, and less once it slips more than is good.
float careful(float slips) { return std::clamp(0.97f - 5 * (slips - kBestSlip), 0.2f, 0.97f); }

}  // namespace

CarPlan small_car() {
    CarPlan plan;
    // The rear holds a little better than the front: so a car that is driven too hard goes straight on, and does not turn round its own nose.
    for (const float side : {-1.0f, 1.0f}) {
        plan.wheels.push_back({.at = {0.75f * side, -0.25f, -1.2f}, .grip = 1.55f, .brakes = 1900, .steers = true});
        plan.wheels.push_back({.at = {0.75f * side, -0.25f, 1.3f}, .grip = 1.8f, .brakes = 1100, .driven = true, .parks = true});
    }
    return plan;
}

Car::Car(const World& world, BodyId body, CarPlan plan) : body_(body), plan_(std::move(plan)), wheels_(plan_.wheels.size()), gears_(plan_.motor) {
    if (plan_.wheels.empty() || std::ranges::any_of(plan_.wheels, [](const WheelPlan& w) { return !(w.radius > 0) || !(w.wide > 0); }) || !(plan_.hertz > 0) || plan_.motor.gears.empty()) {
        throw std::invalid_argument("a car needs wheels that are round, springs, and a gear");
    }
    find_loads(world.mass(body));
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        beside_.push_back(i);
        for (std::size_t k = 0; k < wheels_.size(); ++k) {
            const Vec3 one = plan_.wheels[i].at, two = plan_.wheels[k].at;
            if (one.x * two.x < 0 && std::abs(one.z - two.z) < 0.01f) {
                beside_[i] = k;
            }
        }
    }
}

// How the weight is shared out: evenly along and across, so that its middle lies below the body's. For four wheels that is the lever's law.
void Car::find_loads(float mass) {
    Mat3 all{{Vec3{}, Vec3{}, Vec3{}}};
    const auto as_row = [](const WheelPlan& w) { return Vec3{1, w.at.x, w.at.z}; };
    for (const WheelPlan& wheel : plan_.wheels) {
        const Vec3 one = as_row(wheel);
        all = {{all.row[0] + one * one.x, all.row[1] + one * one.y, all.row[2] + one * one.z}};
    }
    all.row[0].x += 1e-4f, all.row[1].y += 1e-4f, all.row[2].z += 1e-4f;  // wheels in one line, as of a motorcycle, leave it open who carries what
    const Vec3 share = inverse(all) * Vec3{mass, 0, 0};
    for (const WheelPlan& wheel : plan_.wheels) {
        carries_.push_back(std::max(dot(share, as_row(wheel)), 0.01f * mass));
    }
}

float Car::inertia(std::size_t wheel) const {
    const WheelPlan& w = plan_.wheels[wheel];
    return 0.5f * kWheelWeighs * std::numbers::pi_v<float> * w.radius * w.radius * w.wide * w.radius * w.radius;
}

float Car::speed(const World& world) const { return -dot(world.velocity(body_), turned(stands(world.where(body_)).turn, {0, 0, 1})); }

Transform Car::hub(const Transform& body, std::size_t wheel) const {
    const Wheel& w = wheels_[wheel];
    const Vec3 at = plan_.wheels[wheel].at + Vec3{0, w.up, 0};
    const Quat turn = stands(body).turn;
    return {body.at + turned(turn, at), turn * turn_about({0, 1, 0}, -w.steers) * turn_about({1, 0, 0}, -w.angle)};
}

// All wheels roll round one point, on the line through those that do not steer: so the inner one steers more (Ackermann).
void Car::steer_wheels(float wanted, float seconds) {
    const float most = seconds / std::max(plan_.steers_in, 1e-3f);
    steer_ += std::clamp(std::clamp(wanted, -1.0f, 1.0f) - steer_, -most, most);
    float front = 0, rear = 0, steering = 0, fixed = 0;
    for (const WheelPlan& w : plan_.wheels) {
        (w.steers ? front : rear) += w.at.z, (w.steers ? steering : fixed) += 1;
    }
    front /= std::max(steering, 1.0f), rear = fixed > 0 ? rear / fixed : -front;
    const float angle = steer_ * plan_.most_steer;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        const WheelPlan& w = plan_.wheels[i];
        const bool turns = w.steers && std::abs(angle) > 1e-4f;
        wheels_[i].steers = turns ? trig::atan((rear - w.at.z) / ((rear - front) / trig::tan(angle) - w.at.x)) : 0;
    }
}

// The wheel comes down from above until some part of its lower half meets something. A line from its middle would find a kerb only when the middle is
// over it, and then the wheel would hop up at once.
void Car::find_road(const World& world, std::size_t wheel, const Transform& body) {
    const WheelPlan& plan = plan_.wheels[wheel];
    Wheel& w = wheels_[wheel];
    const float quick = 2 * std::numbers::pi_v<float> * plan_.hertz;
    const float sinks = length(world.rules().gravity) / (quick * quick);  // of the spring under the car's weight
    const float above = plan_.travel + plan.radius, way = above + sinks;
    const Vec3 up = turned(body.turn, {0, 1, 0}), forward = turned(body.turn, {trig::sin(w.steers), 0, -trig::cos(w.steers)});
    const Vec3 hub = turned(body.turn, plan.at) + up * above;
    const float round = std::min(plan.wide / 2, plan.radius / 2);
    float first = 1;
    w.stands = false;
    for (const float angle : kFeels) {
        const Vec3 from = hub + (forward * trig::sin(angle) - up * trig::cos(angle)) * (plan.radius - round);
        for (const Standing& s : near_) {
            const Vec3 start = body.at - s.where.at + from;
            Vec3 out;
            float part = 1;
            if (s.ground != nullptr) {
                const Quat in = back(s.where.turn);
                part = s.ground->stops_ball(turned(in, start), turned(in, up * -way), round, &out);
                out = part < 1 ? turned(s.where.turn, out) : out;
            } else {
                part = ball_enters(s.solid, s.where.turn, start, up * -way, round, &out);
            }
            if (part < first && dot(out, up) > kFlattest) {
                first = part;
                w.stands = true, w.on = s.body, w.out = out;
                w.at = body.at + (from - up * (way * part) - out * round);
            }
        }
    }
    w.up = above - way * first;
}

// The motor's turning goes to all driven wheels alike, and the two of an axle even out their speeds a little.
void Car::share_turning(const World& world, float turning, float seconds) {
    const auto driven = static_cast<float>(std::ranges::count_if(plan_.wheels, &WheelPlan::driven));
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        if (!plan_.wheels[i].driven) {
            continue;
        }
        Wheel& w = wheels_[i];
        float gets = turning / driven;
        if (plan_.keeps_grip && w.stands && gets * w.turns >= 0) {
            const float most = careful(std::abs(w.slips)) * w.load * std::sqrt(plan_.wheels[i].grip * world.friction(w.on)) * plan_.wheels[i].radius;
            gets = std::clamp(gets, -most, most);
        }
        w.turns += gets * seconds / inertia(i);
    }
    for (std::size_t i = 0; i < wheels_.size(); ++i) {  // only now, when both have got their part
        if (const std::size_t k = beside_[i]; k > i && plan_.wheels[i].driven) {
            const float moves = (wheels_[i].turns - wheels_[k].turns) * plan_.shares / 2;
            wheels_[i].turns -= moves, wheels_[k].turns += moves;
        }
    }
}

void Car::drive(World& world, const Controls& controls, float seconds) {
    if (world.asleep(body_)) {
        const bool gone = std::ranges::any_of(wheels_, [&](const Wheel& w) { return w.stands && !world.alive(w.on); });  // the bridge below it, say
        if (controls.gas == 0 && !gone) {
            world.carry_awake(held_up_);
            return;
        }
        world.wake(body_);
    }
    steer_wheels(controls.steer, seconds);
    find_roads(world);
    run_motor(world, controls, seconds);

    // The step as it would end if no wheel touched anything. The wheels then push until what they want is so.
    const Vec3 was = world.velocity(body_), air = was * (-plan_.drag * length(was));
    Moving car{.world = world, .body = body_, .velocity = was + (world.rules().gravity + air * (1 / world.mass(body_))) * seconds, .spin = world.spin(body_)};
    std::vector<Hold> holds;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        if (wheels_[i].stands) {
            holds.push_back(hold_of(world, i, seconds));
        }
    }
    const float settled = kSettled * world.mass(body_) * length(world.rules().gravity) * seconds;
    float changes = settled + 1;
    const int most_rounds = world.rules().exact ? kRoundsExact : kRounds;
    for (int round = 0; round < most_rounds && changes > settled; ++round) {
        changes = 0;
        for (std::size_t k = 0; k < holds.size(); ++k) {
            Hold& h = holds[round % 2 == 0 ? k : holds.size() - 1 - k];  // there and back, so that no side of the car always comes first
            changes = std::max({changes, push_up(car, h), push_along(car, h, controls, seconds)});
        }
    }
    held_up_.assign(1, {body_, car.force * (1 / seconds) + air, car.turning * (1 / seconds)});
    for (const Hold& h : holds) {
        press_on_road(world, car, h, seconds);
    }
    world.carry_awake(held_up_);
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        Wheel& w = wheels_[i];
        if (!w.stands) {
            w.load = 0, w.slides = 0, w.slips = 0;
            const float most = brakes_with(i, controls, 0, 0, 0) * seconds / inertia(i);
            w.turns -= std::clamp(w.turns, -most, most);
        }
        w.angle = std::remainder(w.angle + w.turns * seconds, 2 * std::numbers::pi_v<float>);
    }
    if (changes > settled) {
        world.tell(Limit::wheels, static_cast<double>(changes), body_);
    }
    if (car.wrong > 0) {
        world.tell(Limit::tyre, static_cast<double>(car.wrong), body_);
    }
}

void Car::find_roads(const World& world) {
    const Transform body = stands(world.where(body_));
    float farthest = 0;
    for (const WheelPlan& w : plan_.wheels) {
        farthest = std::max(farthest, length(w.at) + 2 * w.radius + plan_.travel + kReachesOn);
    }
    near_.clear();
    world.around(body.at, farthest, near_, {.but = body_});
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        find_road(world, i, body);
    }
}

void Car::run_motor(const World& world, const Controls& controls, float seconds) {
    goes_ = speed(world);
    float turns = 0, rolls = 0, driven = 0;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        if (plan_.wheels[i].driven) {
            turns += wheels_[i].turns, rolls += goes_ / plan_.wheels[i].radius, driven += 1;
        }
    }
    if (driven > 0) {
        share_turning(world, gears_.drive(turns / driven, rolls / driven, std::clamp(controls.gas, 0.0f, 1.0f), controls.backwards, seconds), seconds);
    }
}

Car::Hold Car::hold_of(const World& world, std::size_t wheel, float seconds) const {
    const Wheel& w = wheels_[wheel];
    const WheelPlan& plan = plan_.wheels[wheel];
    const Transform body = stands(world.where(body_));
    Hold h{.wheel = wheel, .arm = w.at - body.at, .out = w.out};
    const Vec3 ahead = turned(body.turn, {trig::sin(w.steers), 0, -trig::cos(w.steers)});
    h.side = unit(cross(ahead, h.out));  // to the right
    h.forward = cross(h.out, h.side);
    const Vec3 on_road = w.at - world.where(w.on).at;
    h.road = world.velocity(w.on) + cross(world.spin(w.on), on_road);
    const auto gives = [&](Vec3 way) { return world.gives(body_, h.arm, way) + world.gives(w.on, on_road, way); };
    h.up_gives = gives(h.out), h.along_gives = gives(h.forward), h.side_gives = gives(h.side);
    // The spring pushes by how far it will be pressed together at the end of the step, as a joint's does (soft() in world_parts.hpp).
    const float omega = 2 * std::numbers::pi_v<float> * plan_.hertz, sinks = length(world.rules().gravity) / (omega * omega);
    float stiff = carries_[wheel] * omega * omega, pushes = stiff * (w.up + sinks);
    if (const std::size_t other = beside_[wheel]; other != wheel) {
        pushes += stiff * plan_.anti_roll * (w.up - wheels_[other].up);
    }
    if (w.up > plan_.travel) {
        stiff *= kStop, pushes += stiff * (w.up - plan_.travel);
    }
    h.slack = 1 / (seconds * (2 * plan_.damping * carries_[wheel] * omega + seconds * stiff));
    h.wanted = pushes * seconds * h.slack;
    h.grip = std::sqrt(plan.grip * world.friction(w.on));
    const Vec3 moves = world.velocity(body_) + cross(world.spin(body_), h.arm) - h.road;
    h.rolls = std::max(std::abs(dot(moves, h.forward)), std::abs(w.turns * plan.radius));
    h.careful = careful(-w.slips), h.free = w.turns;
    return h;
}

// Newton metres with which the brake, and the tyre's own stiffness, can hold a wheel at most.
float Car::brakes_with(std::size_t wheel, const Controls& controls, float load, float grip, float careful) const {
    const WheelPlan& plan = plan_.wheels[wheel];
    float most = std::clamp(controls.brake, 0.0f, 1.0f) * plan.brakes;
    if (plan_.keeps_grip && std::abs(goes_) > kSlow) {
        most = std::min(most, careful * grip * load * plan.radius);
    }
    return std::max(most, controls.hand_brake && plan.parks ? kHandBrake * plan.brakes : 0.0f) + plan_.rolls_hard * load * plan.radius;
}

// Both of these give back by how much a push has changed.
float Car::push_up(Moving& car, Hold& h) const {
    const float now = std::max(h.up + (h.wanted - dot(car.over_road(h), h.out) - h.slack * h.up) / (h.up_gives + h.slack), 0.0f), by = now - h.up;
    car.push(h.arm, h.out * by);
    h.up = now;
    return std::abs(by);
}

// Either the brake can hold the wheel still while the road pulls at it, or it brakes with all it has. To let the two take turns instead would need
// hundreds of rounds, because the wheel is so much lighter than the car.
float Car::push_along(Moving& car, Hold& h, const Controls& controls, float seconds) {
    const float radius = plan_.wheels[h.wheel].radius, heavy = inertia(h.wheel);
    const float most = brakes_with(h.wheel, controls, h.up / seconds, h.grip, h.careful) * seconds;
    const Vec3 moves = car.over_road(h);
    const float along = dot(moves, h.forward) + h.along * h.along_gives, across = dot(moves, h.side) + h.across * h.side_gives;
    Pull pull = tyre_pull({along, across, h.along_gives, h.side_gives}, h.grip * h.up, h.rolls);
    const float holds_still = -(h.free * heavy + pull.along * radius);
    float turns = 0;
    if (std::abs(holds_still) > most) {
        const float braked = h.free + std::copysign(most, holds_still) / heavy;
        pull = tyre_pull({along - braked * radius, across, h.along_gives + radius * radius / heavy, h.side_gives}, h.grip * h.up, h.rolls);
        turns = braked + pull.along * radius / heavy;
    }
    car.wrong = std::max(car.wrong, pull.wrong);
    wheels_[h.wheel].turns = turns;
    const float ahead = h.along - pull.along, aside = h.across - pull.across;
    car.push(h.arm, h.forward * ahead + h.side * aside);
    h.along = pull.along, h.across = pull.across;
    return std::max(std::abs(ahead), std::abs(aside));
}

void Car::press_on_road(World& world, const Moving& car, const Hold& h, float seconds) {
    Wheel& w = wheels_[h.wheel];
    const Vec3 moves = car.over_road(h);
    const float along = w.turns * plan_.wheels[h.wheel].radius - dot(moves, h.forward);
    w.load = h.up / seconds;
    w.slides = trig::hypot(along, dot(moves, h.side));
    w.slips = along / std::max(h.rolls, kCreeps) * (w.turns < 0 ? -1.0f : 1.0f);
    if (world.mass(w.on) > 0) {
        const Vec3 back = (h.forward * h.along + h.side * h.across - h.out * h.up) * (1 / seconds);
        world.lean(body_, w.on);
        held_up_.push_back({w.on, back, cross(w.at - world.where(w.on).at, back)});
    }
}

}  // namespace engine::rigid
