// A car against what the textbooks of vehicle dynamics say (Gillespie, Fundamentals of Vehicle Dynamics; Milliken, Race Car Vehicle Dynamics): how it
// stands, starts, stops, turns, holds on a slope and tips over; over kerbs and bridges; and what it costs.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <numbers>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/rigid/vehicles/car.hpp"
#include "engine/rigid/vehicles/tyre.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kPi = std::numbers::pi_v<float>, kG = 9.81f;
constexpr float kFront = 1.2f, kRear = 1.3f, kHigh = 0.57f, kTrack = 1.5f;  // of small_car(): the axles from its middle, that above the road, and across
Vec3 seen(const Transform& t, Vec3 v) { return turned(back(t.turn), v); }

struct Drive {
    World world;
    BodyId road, body;
    Car car;

    static BodyId lay(World& world, Quat slope) {
        Setup s;
        s.solid.half = {3000, 0.5f, 3000}, s.where = {Place{} + turned(slope, {0, -0.5f, 0}), slope}, s.density = 0;
        return world.add(s);
    }
    static BodyId put(World& world, Quat turn, Vec3 half) {
        Setup s;
        s.solid.half = half, s.where = {Place{} + turned(turn, {0, kHigh, 0}), turn}, s.density = 1200 / (8 * half.x * half.y * half.z);
        return world.add(s);
    }
    explicit Drive(const CarPlan& plan = small_car(), Quat slope = {}, Vec3 half = {0.8f, 0.35f, 2}) : road(lay(world, slope)), body(put(world, slope, half)), car(world, body, plan) {}

    void go(const Controls& controls, float seconds, const std::function<void()>& after = {}) {
        for (int i = 0; i < static_cast<int>(std::lround(seconds / kStep)); ++i) {
            car.drive(world, controls, kStep);
            world.step(kStep);
            if (after) {
                after();
            }
        }
    }
    void start_with(float speed) {
        world.push(body, turned(world.where(body).turn, {0, 0, -speed * world.mass(body)}));
        go({}, 0.5f);
    }
    float load(std::size_t wheel) const { return car.wheels()[wheel].load; }
};
CarPlan with_grip(CarPlan plan, float grip) {
    for (WheelPlan& w : plan.wheels) {
        w.grip = grip * grip / 0.6f;
    }
    return plan;
}

void test_tyre() {
    float best = 0, at = 0;
    for (float slip = 0; slip < 1; slip += 0.001f) {
        if (tyre_holds(slip) > best) {
            best = tyre_holds(slip), at = slip;
        }
    }
    CHECK(std::abs(best - 1) < 1e-3f && std::abs(at - 0.12f) < 0.003f && std::abs(tyre_holds(100) - 0.809f) < 0.002f);
    // What it answers is what the curve says for the slip that is left, whatever the stiffness.
    for (const float gives : {1e-4f, 1e-2f}) {
        for (const float along : {-8.0f, 0.02f, 3.0f}) {
            const Pull p = tyre_pull({along, 1, gives, 1e-3f}, 60, 20);
            const float left = std::hypot(along - p.along * gives, 1 - p.across * 1e-3f);
            CHECK(std::abs(std::hypot(p.along, p.across) - 60 * tyre_holds(left / 20)) < 0.1f);
        }
    }
    const Pull stands = tyre_pull({0, 0.1f, 1e-3f, 1e-3f}, 1e6f, 0);
    CHECK(std::abs(0.1f - stands.across * 1e-3f) < 1e-4f);  // with grip enough nothing is left
}

void test_stands() {
    Drive d;
    d.go({}, 3);
    const float mg = d.world.mass(d.body) * kG, front = d.load(0) + d.load(2);
    std::println("stands {:.2f} mm from where it should, {:.1f} % of its weight in front, the lever's law says {:.1f}", (static_cast<float>(d.world.where(d.body).at.y) - kHigh) * 1000, front / mg * 100, kRear / (kFront + kRear) * 100);
    CHECK(std::abs(d.world.where(d.body).at.y - 0.57) < 5e-4 && std::abs(front / mg - kRear / (kFront + kRear)) < 0.005f && d.world.asleep(d.body));
    d.go({.gas = 0.3f}, 1);
    CHECK(!d.world.asleep(d.body) && d.car.speed(d.world) > 1);
}

// Parked in a steady wind it sleeps, and stays asleep: that its wheels hold it up no more then is no change of what pushes it. A storm wakes it.
void test_parked_in_wind() {
    Drive d;
    const auto awake = [&](float seconds, Vec3 wind) {
        int steps = 0;
        for (int i = 0; i < static_cast<int>(std::lround(seconds / kStep)); ++i) {
            d.car.drive(d.world, {.brake = 1, .hand_brake = true}, kStep);
            d.world.carry(d.body, wind, {});
            d.world.step(kStep);
            steps += d.world.asleep(d.body) ? 0 : 1;
        }
        return steps;
    };
    awake(5, {400, 0, 0});
    CHECK(d.world.asleep(d.body));
    const int woken = awake(20, {400, 0, 0});
    std::println("a car that is parked in a wind of 400 N is awake for {} of 1200 steps once it sleeps", woken);
    CHECK(woken == 0);
    CHECK(awake(0.2f, {4000, 0, 0}) == 12);
}

// While it sleeps its wheels are not reckoned, but they still hold it up: what strikes it does not find it falling.
void test_struck_while_parked() {
    Drive d;
    d.go({.hand_brake = true}, 5);
    CHECK(d.world.asleep(d.body));
    Setup s;
    s.solid = {.shape = Shape::ball, .half = {0.1f, 0, 0}}, s.where = {{-1.5, kHigh, 0}, {}}, s.density = 1000, s.velocity = {8, 0, 0}, s.friction = 0;
    d.world.add(s);
    float falls = 0;
    int steps = 0;
    for (int i = 0; i < 30 && steps < 3; ++i) {
        d.go({.hand_brake = true}, kStep);
        steps += d.world.asleep(d.body) ? 0 : 1;
        falls = std::max(falls, std::abs(d.world.velocity(d.body).y));
    }
    std::println("a parked car that a ball strikes: {:.4f} m/s up or down in its first steps; without its wheels one step makes 0.1635", falls);
    CHECK(steps == 3 && falls < 0.02f);
}

// A lower half with a cabin behind its middle, looking east: such a whole has axes of its own, askew in the car. It stands and drives like any other.
void test_whole() {
    World world;
    Drive::lay(world, {});
    const Quat east = turn_about({0, 1, 0}, -kPi / 2);
    std::array<Setup, 2> parts;
    parts[0].solid.half = {0.8f, 0.3f, 2}, parts[0].density = 1000 / (8 * 0.8f * 0.3f * 2);
    parts[1].solid.half = {0.7f, 0.3f, 0.9f}, parts[1].density = 200 / (8 * 0.7f * 0.3f * 0.9f);
    const Vec3 lower{0, 0.5f, 0}, cabin{0, 1.1f, 0.6f}, middle = lower * (1000.0f / 1200) + cabin * (200.0f / 1200);
    parts[0].where = {Place{} + turned(east, lower), east}, parts[1].where = {Place{} + turned(east, cabin), east};
    const BodyId body = world.add_whole(parts);
    CarPlan plan = small_car();
    for (WheelPlan& w : plan.wheels) {
        w.at = {w.at.x, 0.32f - middle.y, w.at.z - middle.z};
    }
    plan.lies = back(world.where(body).turn) * east;
    CHECK(std::abs(plan.lies.w) < 0.9999f);  // or this test would show nothing
    Car car(world, body, plan);
    const auto go = [&](const Controls& controls, int steps) {
        for (int i = 0; i < steps; ++i) {
            car.drive(world, controls, kStep), world.step(kStep);
        }
    };
    go({}, 180);
    const Place at = world.where(body).at;
    const float front = (car.wheels()[0].load + car.wheels()[2].load) / (1200 * kG), lever = (kRear - middle.z) / (kFront + kRear);
    const Vec3 up = turned(car.stands(world.where(body)).turn, {0, 1, 0});
    std::println("a car of two solids stands {:.2f} mm from where it should, {:.1f} % in front, the lever's law says {:.1f}", (static_cast<float>(at.y) - middle.y) * 1000, front * 100, lever * 100);
    CHECK(std::abs(static_cast<float>(at.y) - middle.y) < 1e-3f && std::abs(front - lever) < 0.005f && up.y > 0.9999f);
    go({.gas = 0.5f}, 120);
    const Vec3 way = world.where(body).at - at;
    CHECK(car.speed(world) > 3 && way.x > 3 && std::abs(way.z) < 0.05f && std::abs(way.y) < 0.05f);
}

// The driven axle carries more the harder it pushes: a = g * grip * front / (length - grip * height). And with all wheels braking a = g * grip.
void test_starts_and_stops() {
    Drive d(with_grip(small_car(), 1));
    d.go({}, 1);
    d.go({.gas = 1}, 0.5f);
    const float before = d.car.speed(d.world);
    d.go({.gas = 1}, 1);
    const float starts = d.car.speed(d.world) - before, formula = kG * kFront / (kFront + kRear - kHigh);
    float to_hundred = 1.5f;
    while (d.car.speed(d.world) < 100 / 3.6f && to_hundred < 30) {
        d.go({.gas = 1}, kStep), to_hundred += kStep;
    }
    d.go({.gas = 1}, 40);
    // Then the motor's power goes into the air, into the tyres, and what is left into more speed.
    const float then = d.car.speed(d.world);
    d.go({.gas = 1}, 1);
    const float top = d.car.speed(d.world), turns = d.car.revolutions(), power = motor_turning(small_car().motor, turns) * turns * kPi / 30;
    const float needs = (0.4f * top * top + 0.012f * 1200 * kG + 1200 * (top - then)) * top;
    std::println("starts with {:.2f} m/s2, the formula says {:.2f} at most; 100 km/h after {:.1f} s; after 40 s it goes {:.0f} km/h, and of the motor's {:.1f} kW {:.1f} can be seen in air, tyres and speed", starts, formula, to_hundred, top * 3.6f, power / 1000, needs / 1000);
    CHECK(starts < formula && starts > 0.9f * formula && to_hundred > 4 && to_hundred < 9 && std::abs(needs / power - 1) < 0.05f);

    for (const bool careful : {true, false}) {
        CarPlan plan = with_grip(small_car(), 1);
        plan.keeps_grip = careful, plan.drag = 0;
        for (WheelPlan& w : plan.wheels) {
            w.brakes = 4000;
        }
        Drive b(plan);
        b.start_with(30);
        const float from = b.car.speed(b.world);
        const Place at = b.world.where(b.body).at;
        b.go({.brake = 1}, 6);
        const float took = length(b.world.where(b.body).at - at), best = from * from / (2 * kG);
        std::println("from {:.0f} km/h it stands after {:.1f} m {}; with all grip it would be {:.1f}, sliding {:.1f}", from * 3.6f, took, careful ? "with ABS" : "with wheels locked", best, best / 0.809f);
        CHECK(b.car.speed(b.world) < 0.01f && took > best && (careful ? took < 1.12f * best : took > 1.1f * best && took < 1.28f * best));
    }
}

// Slowly it follows its wheels: a circle of length / tan(angle). Fast it can hold no more than its grip.
void test_turns() {
    for (const float steer : {-1.0f, 0.4f}) {
        Drive d;
        d.start_with(3);
        d.go({.gas = 0.06f, .steer = steer}, 4);
        std::vector<Place> way;
        d.go({.gas = 0.06f, .steer = steer}, 6, [&] { way.push_back(d.world.where(d.body).at + turned(d.world.where(d.body).turn, {0, 0, kRear})); });  // the middle of the rear axle
        const Vec3 a = way[120] - way[0], b = way[240] - way[0];
        const float radius = length(a) * length(b) * length(a - b) / (2 * length(cross(a, b))), formula = 2.5f / std::tan(std::abs(steer) * 0.6f);
        std::println("steering {:.1f}: a circle of {:.2f} m, the formula says {:.2f}", steer, radius, formula);
        CHECK(std::abs(radius / formula - 1) < 0.04f && (cross(a, b).y > 0) == (steer < 0));
    }
    Drive d(with_grip(small_car(), 1));
    d.start_with(20);
    d.go({.gas = 0.5f, .steer = 0.2f}, 2);
    const Vec3 before = d.world.velocity(d.body);
    d.go({.gas = 0.5f, .steer = 0.2f}, 1);
    const Vec3 after = d.world.velocity(d.body);
    const float most = std::acos(dot(unit(before), unit(after))) * length(before + after) / 2;  // how fast its way bends, times its speed
    const Transform t = d.world.where(d.body);
    const Vec3 v = seen(t, d.world.velocity(d.body));
    std::println("too fast into a bend: {:.2f} m/s2 to the side, its grip is {:.2f}; it goes {:.0f} degrees aside of where it looks", most, kG, std::abs(std::atan(v.x / v.z)) * 180 / kPi);
    CHECK(most > 0.8f * kG && most < 1.06f * kG && std::abs(v.x) < 0.3f * std::abs(v.z));
    // A knock at the wheel at 110 km/h dies out.
    Drive e;
    e.start_with(30);
    e.go({.gas = 0.3f, .steer = 0.1f}, 0.3f);
    const float knocked = std::abs(e.world.spin(e.body).y);
    e.go({.gas = 0.3f}, 1.5f);
    std::println("knocked aside at 110 km/h it turns with {:.2f} rad/s, and {:.4f} after 1.5 s", knocked, std::abs(e.world.spin(e.body).y));
    CHECK(knocked > 0.1f && std::abs(e.world.spin(e.body).y) < 0.01f);
}

void test_slopes() {
    for (const float degrees : {20.0f, 60.0f}) {
        const Quat slope = turn_about(unit({1, 0, 0.3f}), degrees * kPi / 180);
        Drive d(with_grip(small_car(), 1.1f), slope);
        const Place at = d.world.where(d.body).at;
        d.go({.brake = 1, .hand_brake = true}, 10);
        const float slid = length(d.world.where(d.body).at - at);
        std::println("on a slope of {:.0f} degrees with the brakes on it slides {:.4f} m in 10 s", degrees, slid);
        CHECK(degrees < 40 ? slid < 0.03f && d.world.asleep(d.body) : slid > 50);
    }
    Drive d(small_car(), turn_about({1, 0, 0}, 20 * kPi / 180));  // uphill to the north
    d.go({.gas = 1}, 5);
    CHECK(d.car.speed(d.world) > 8);
    d.go({}, 12);
    CHECK(d.car.speed(d.world) < -2);  // rolls back
    Drive back;
    back.go({.gas = 0.5f, .backwards = true}, 3);
    CHECK(back.car.speed(back.world) < -3 && back.car.gear() == -1);
}

// On its side before it slides: when its grip is more than half its track over its height.
void test_tips_over() {
    for (const float high : {0.0f, 0.75f}) {
        CarPlan plan = with_grip(small_car(), 1);
        for (WheelPlan& w : plan.wheels) {
            w.at.y -= high;
        }
        World world;
        Drive::lay(world, {});
        Setup s;
        s.solid.half = {0.8f, 0.35f, 2}, s.where = {{0, kHigh + static_cast<double>(high), 0}, {}}, s.density = 1200 / (8 * 0.8f * 0.35f * 2);
        const BodyId body = world.add(s);
        Car car(world, body, plan);
        world.push(body, {0, 0, -20 * world.mass(body)});
        float leans = 1;
        for (int i = 0; i < 240; ++i) {
            car.drive(world, {.steer = i < 60 ? 0.0f : 1.0f}, kStep);
            world.step(kStep);
            leans = std::min(leans, turned(world.where(body).turn, {0, 1, 0}).y);
        }
        std::println("its middle {:.2f} m high, so that it tips at {:.2f} g: in a bend at 70 km/h it leans by {:.0f} degrees", kHigh + high, kTrack / 2 / (kHigh + high), std::acos(std::clamp(leans, -1.0f, 1.0f)) * 180 / kPi);
        CHECK(high > 0 ? leans < 0.3f : leans > 0.97f);
    }
}

// Kerbs, a bridge of loose planks that feels its weight, a jump, and the same to the last bit once more.
void test_rough() {
    std::vector<Transform> ends;
    for (int again = 0; again < 2; ++again) {
        Drive d;
        const auto box = [&](Place at, Vec3 half, float density) {
            Setup s;
            s.solid.half = half, s.where = {at, {}}, s.density = density;
            return d.world.add(s);
        };
        box({0, 0.06, -14}, {5, 0.06f, 2}, 0);  // a kerb of 12 cm, up and down again
        d.start_with(8);
        float hop = 0, hardest = 0;
        Vec3 before = d.world.velocity(d.body);
        d.go({.gas = 0.2f}, 2.5f, [&] {
            const Vec3 now = d.world.velocity(d.body);
            hop = std::max(hop, static_cast<float>(d.world.where(d.body).at.y) - kHigh), hardest = std::max(hardest, length(now - before) / kStep), before = now;
        });
        if (again == 0) {
            std::println("over a kerb of 12 cm at 30 km/h: its middle rises {:.3f} m, the hardest knock is {:.1f} g", hop, hardest / kG);
        }
        CHECK(hop > 0.08f && hop < 0.3f && hardest < 6 * kG && d.world.where(d.body).at.z < -18 && std::abs(d.world.where(d.body).at.x) < 0.2);
        ends.push_back(d.world.where(d.body));
    }
    CHECK(ends[0].at == ends[1].at && ends[0].turn == ends[1].turn);

    // A plate on springs of its own, as a scale would be: it feels the weight of the car.
    World world;
    Drive::lay(world, {});
    Setup plate;
    plate.solid.half = {2, 0.1f, 3}, plate.where = {{0, 1, 0}, {}}, plate.density = 300;
    const BodyId floats = world.add(plate);
    const Setup pillar{.solid = {.half = {0.1f, 0.1f, 0.1f}}, .where = {{0, 3, 0}, {}}, .density = 0};
    const BodyId hook = world.add(pillar);
    JointSetup spring{.kind = JointKind::slider, .a = hook, .b = floats, .at = {0, 1, 0}, .axis = {0, 1, 0}};
    spring.spring = {.hertz = 2, .damping = 0.5f};
    const JointId scale = world.connect(spring);
    for (int i = 0; i < 300; ++i) {
        world.step(kStep);
    }
    const float empty = world.measure(scale);
    Setup s;
    s.solid.half = {0.8f, 0.35f, 2}, s.where = {{0, 1.1 + empty + kHigh, 0}, {}}, s.density = 1200 / (8 * 0.8f * 0.35f * 2);
    const BodyId body = world.add(s);
    Car car(world, body, small_car());
    for (int i = 0; i < 600; ++i) {
        car.drive(world, {.brake = 1, .hand_brake = true}, kStep);
        world.step(kStep);
    }
    const float omega = 4 * kPi, wanted = 1200 * kG / (world.mass(floats) * omega * omega), sunk = empty - world.measure(scale);
    std::println("on a plate that hangs on a spring: {:.4f} m lower, the formula says {:.4f}", sunk, wanted);
    // What swings falls asleep in its last slow millimetres: up to 5 cm/s / (2 pi 2 Hz) = 4 mm from where it would end. But both at once.
    CHECK(std::abs(sunk - wanted) < 0.004f && world.asleep(body) && world.asleep(floats));
    world.push(floats, {0, 1440, 0});
    CHECK(!world.asleep(body));
    // Taken away from below it, the car notices.
    world.step(kStep), car.drive(world, {}, kStep), world.step(kStep);
    world.remove(floats);
    for (int i = 0; i < 300; ++i) {
        car.drive(world, {}, kStep);
        world.step(kStep);
    }
    CHECK(std::abs(world.where(body).at.y - 0.57) < 0.01);
}

void test_wrong_and_cost() {
    World world;
    Drive::lay(world, {});
    const BodyId body = Drive::put(world, {}, {0.8f, 0.35f, 2});
    CHECK(throws<std::invalid_argument>([&] { Car(world, body, {}); }));
    std::vector<Car> cars;
    std::vector<BodyId> bodies;
    for (int i = 0; i < 100; ++i) {
        Setup s;
        s.solid.half = {0.8f, 0.35f, 2}, s.where = {{10.0 + i % 10 * 4, 0.57, i / 10 * 8.0}, {}}, s.density = 270;
        cars.emplace_back(world, world.add(s), small_car());
    }
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < 200; ++i) {
        for (Car& car : cars) {
            car.drive(world, {.gas = 0.5f, .steer = 0.2f}, kStep);
        }
        world.step(kStep);
    }
    std::println("100 cars that drive: {:.2f} ms a step", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 200);
}

}  // namespace

int main() {
    test_tyre();
    test_stands();
    test_parked_in_wind();
    test_struck_while_parked();
    test_whole();
    test_starts_and_stops();
    test_turns();
    test_slopes();
    test_tips_over();
    test_rough();
    test_wrong_and_cost();
    std::println("car_test: all good");
}
