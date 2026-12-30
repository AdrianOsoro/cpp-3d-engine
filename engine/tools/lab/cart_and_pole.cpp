#include "engine/tools/lab/cart_and_pole.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace lab {

using namespace engine;
using rigid::JointKind;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kAluminium = 250, kSteel = 500, kBrass = 850;  // kg/m3, less than the solid metal: all of them are hollow

using Four = std::array<double, 4>;
using Table = std::array<Four, 4>;

Table times(const Table& a, const Table& b) {
    Table all{};
    for (std::size_t i = 0; i < 4; ++i) {
        for (std::size_t j = 0; j < 4; ++j) {
            for (std::size_t k = 0; k < 4; ++k) {
                all[i][j] += a[i][k] * b[k][j];
            }
        }
    }
    return all;
}

// How the pole and the cart go on for one step when the pole is nearly upright: next = goes * now + pushed * newtons. It is the motion's formula made
// straight at that point, and followed for a step by a series, of which six members leave nothing that would count.
struct Straight {
    Table goes{};
    Four pushed{};
};
Straight near_upright(const CartNumbers& n, double seconds) {
    const double all = n.cart + n.pole, lever = n.pole * n.to_middle, inertia = n.inertia, falls = lever * n.gravity, under = all * inertia - lever * lever;
    const Table changes{Four{0, 1, 0, 0}, {0, 0, -lever * falls / under, 0}, {0, 0, 0, 1}, {0, 0, all * falls / under, 0}};
    const Four pushes{0, inertia / under, 0, -lever / under};
    Table member{Four{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    Straight s;
    for (int k = 1; k <= 6; ++k) {
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t j = 0; j < 4; ++j) {
                s.goes[i][j] += member[i][j];
                s.pushed[i] += member[i][j] * pushes[j] * seconds / k;
            }
        }
        member = times(member, changes);
        for (Four& row : member) {
            std::ranges::for_each(row, [&](double& x) { x *= seconds / k; });
        }
    }
    return s;
}

// The best straight rule there is: what of position, speed, angle and spin to answer with how many newtons, so that what is off, squared and added up over
// all time, costs least together with the pushes. It is worked out backwards from the end until nothing changes any more ("LQR", Riccati's equation).
Four best_gains(const Straight& s) {
    constexpr Four kCosts{12, 1, 40, 2};  // of a metre, a metre a second, a radian and a radian a second, each squared
    constexpr double kPush = 0.004;       // and of a newton, squared
    Table worth{};
    Four gains{};
    for (int round = 0; round < 3000; ++round) {
        const Table later = times(worth, s.goes);
        double under = kPush;
        Four across{};
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t j = 0; j < 4; ++j) {
                under += s.pushed[i] * worth[i][j] * s.pushed[j];
                across[j] += s.pushed[i] * later[i][j];
            }
        }
        for (std::size_t j = 0; j < 4; ++j) {
            gains[j] = across[j] / under;
        }
        Table next{};
        for (std::size_t i = 0; i < 4; ++i) {
            next[i][i] = kCosts[i];
            for (std::size_t j = 0; j < 4; ++j) {
                for (std::size_t k = 0; k < 4; ++k) {
                    next[i][j] += s.goes[k][i] * later[k][j];
                }
                next[i][j] -= across[i] * gains[j];
            }
        }
        for (std::size_t i = 0; i < 4; ++i) {  // both halves are the same but for rounding, and that would grow from round to round
            for (std::size_t j = 0; j < 4; ++j) {
                worth[i][j] = (next[i][j] + next[j][i]) / 2;
            }
        }
    }
    return gains;
}

}  // namespace

CartAndPole::CartAndPole(rigid::World& world, Place middle) : world_(world) {
    rigid::Setup rail{.solid = {.half = {kReach + 0.3F, 0.02F, 0.05F}}, .where = {middle + Vec3{0, -kCart.y - 0.02F, 0}, {}}, .density = 0};
    const rigid::BodyId fixed = world.add(rail);
    cart_ = world.add({.solid = {.half = kCart}, .where = {middle, {}}, .density = kAluminium});
    const Place hinge = middle + Vec3{0, 0, kBefore}, end = hinge + Vec3{0, -2 * kPole.y - kBall, 0};
    const std::array parts{rigid::Setup{.solid = {.half = kPole}, .where = {hinge + Vec3{0, -kPole.y, 0}, {}}, .density = kSteel},
                           rigid::Setup{.solid = {.shape = rigid::Shape::ball, .half = {kBall, kBall, kBall}}, .where = {end, {}}, .density = kBrass}};
    pole_ = world.add_whole(parts);
    runs_ = world.connect({.kind = JointKind::slider, .a = fixed, .b = cart_, .at = middle, .axis = {1, 0, 0}, .low = -kReach, .high = kReach});
    turns_ = world.connect({.kind = JointKind::hinge, .a = cart_, .b = pole_, .at = hinge, .axis = {0, 0, -1}});
    const auto weighs = [](const rigid::Setup& s) { return s.density * rigid::volume(s.solid); };
    const float rod = weighs(parts[0]), ball = weighs(parts[1]), far = 2 * kPole.y + kBall;
    numbers_ = {.cart = world.mass(cart_), .pole = rod + ball, .to_middle = (rod * kPole.y + ball * far) / (rod + ball),
                .inertia = rod * 4 * kPole.y * kPole.y / 3 + ball * (far * far + 0.4F * kBall * kBall)};
}

rigid::BodyId CartAndPole::ball() const { return world_.limb(pole_, 1); }

Seen CartAndPole::seen() const {
    return {.at = world_.measure(runs_), .speed = world_.velocity(cart_).x, .angle = std::remainder(world_.measure(turns_) - kPi, 2 * kPi), .spin = -world_.spin(pole_).z};
}
void CartAndPole::push(float newtons) {
    constexpr float kNever = 1000;  // metres a second: so the motor always pushes with all that it is allowed to
    world_.set_motor(runs_, {.speed = std::copysign(kNever, newtons), .strength = std::min(std::abs(newtons), kStrongest)});
}
void CartAndPole::brake() { world_.set_motor(runs_, {.speed = 0, .strength = kStrongest}); }

PoleKeeper::PoleKeeper(const CartNumbers& numbers, float seconds) : numbers_(numbers), gains_(best_gains(near_upright(numbers, static_cast<double>(seconds)))) {}

float PoleKeeper::push(const Seen& seen) {
    constexpr float kCatches = 0.3F, kSlow = 2.5F, kLost = 0.7F;     // radians, radians a second, radians
    constexpr int kRests = 60, kCalms = 120;                          // steps
    ++since_;
    switch (does_) {
        case Does::rests:
            if (since_ > kRests) {
                now(Does::swings_up);
            }
            return 0;
        case Does::fallen:
            if (since_ > kCalms) {
                now(Does::rests);
            }
            return std::clamp(-8 * seen.speed - 4 * seen.at, -10.0F, 10.0F);  // rolls to the middle meanwhile
        case Does::swings_up:
            if (std::abs(seen.angle) > kCatches || std::abs(seen.spin) > kSlow) {
                return swing_up(seen);
            }
            now(Does::balances);
            break;
        case Does::balances:
            if (std::abs(seen.angle) > kLost) {
                now(Does::fallen);
                return 0;
            }
            break;
    }
    return static_cast<float>(-(gains_[0] * seen.at + gains_[1] * seen.speed + gains_[2] * seen.angle + gains_[3] * seen.spin));
}

// The cart goes to and fro so that the pole gets just the energy that it has when it stands upright, and no more (Astrom and Furuta, Swinging up a pendulum
// by energy control, 2000). How hard to push follows from how fast the cart shall get faster while the pole pulls at it.
float PoleKeeper::swing_up(const Seen& seen) const {
    constexpr float kEager = 6, kFastest = 5;       // for each joule that is missing; metres a second, each second
    constexpr float kHome = 6, kSlows = 2;            // back to the middle of the rail
    const float sine = std::sin(seen.angle), cosine = std::cos(seen.angle), lever = numbers_.pole * numbers_.to_middle;
    const float missing = lever * numbers_.gravity * (1 - cosine) - numbers_.inertia * seen.spin * seen.spin / 2;
    // The pole gains energy when the cart goes against the way that its ball swings. At rest there is no such way: then to the east.
    const float swings = seen.spin * cosine, way = std::abs(swings) < 0.01F ? 1 : std::clamp(-swings * 3, -1.0F, 1.0F);
    const float wanted = std::clamp(kEager * missing * way, -kFastest, kFastest) - kHome * seen.at - kSlows * seen.speed;
    const float pole = (lever * numbers_.gravity * sine - lever * wanted * cosine) / numbers_.inertia;
    return (numbers_.cart + numbers_.pole) * wanted + lever * (pole * cosine - seen.spin * seen.spin * sine);
}

}  // namespace lab
