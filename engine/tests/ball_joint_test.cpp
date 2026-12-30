// Ball joints as shoulders and hips are: they lean no farther than their cone, twist no farther than their limits, and are as stiff as they are told.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <stdexcept>

#include "engine/rigid/world.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kPi = std::numbers::pi_v<float>;
float length(Vec3 v) { return std::sqrt(dot(v, v)); }
float angle(Vec3 a, Vec3 b) { return std::atan2(length(cross(a, b)), dot(a, b)); }

// An arm that hangs from a post, its joint at the top.
struct Arm {
    World world;
    BodyId post, arm;
    JointId joint{};
    explicit Arm(const JointSetup& like, Vec3 gravity = {}, Quat turn = {}) : world({.gravity = gravity}) {
        Setup s;
        s.solid.half = {0.1f, 0.1f, 0.1f}, s.where = {{0, 2, 0}, {}}, s.density = 0;
        post = world.add(s);
        s.solid = {.shape = Shape::capsule, .half = {0.05f, 0.25f, 0}}, s.where = {Place{0, 2, 0} + turned(turn, {0, -0.3f, 0}), turn}, s.density = 1000;
        arm = world.add(s);
        JointSetup j = like;
        j.a = post, j.b = arm, j.at = {0, 2, 0}, j.axis = turned(turn, {0, -1, 0});
        joint = world.connect(j);
    }
    Vec3 bone() const { return turned(world.where(arm).turn, {0, -1, 0}); }
    float off() const { return length(world.where(arm).at + turned(world.where(arm).turn, {0, 0.3f, 0}) - Place{0, 2, 0}); }
};

// Struck to all sides, the arm stops at its cone, and that lies where it was told: straight down, or forwards and up.
void test_cone() {
    for (const Vec3 towards : {Vec3{0, -1, 0}, Vec3{0, 0, 1}, unit({1, 1, 0.3f})}) {
        const float lean = towards.y == -1 ? 0.6f : 1.4f + (towards.y > 0 ? 1.0f : 0.3f);
        float most = 0, off = 0;
        for (int side = 0; side < 16; ++side) {
            Arm a({.lean = lean, .towards = towards});
            const float round = static_cast<float>(side) * kPi / 8;
            a.world.push(a.arm, Vec3{std::cos(round), 0, std::sin(round)} * 20, {0, -0.3f, 0});  // its end flies at 8 m/s
            float now = 0;
            for (int i = 0; i < 240; ++i) {
                a.world.step(kStep);
                now = std::max(now, angle(a.bone(), towards)), off = std::max(off, a.off());
            }
            most = std::max(most, now);
        }
        std::println("a cone of {:.2f} round {:.1f} {:.1f} {:.1f}: the arm leans by {:.4f} at most, and leaves its joint by {:.2f} mm", lean, towards.x, towards.y, towards.z, most, off * 1000);
        CHECK(most > lean - 0.02f && most < lean + 0.03f && off < 0.02f);  // in a quarter of a step its end flies 33 mm
    }
}

// Twisted hard about itself it stops at its limits, straight as well as leaning far to one side.
void test_twist() {
    for (const float leaning : {0.0f, 1.2f}) {
        float least = 0, most = 0, leaned = 0;
        for (const float way : {-1.0f, 1.0f}) {
            const JointSetup limits{.low = -0.5f, .high = 0.9f, .lean = 2, .towards = {0, -1, 0}};
            Arm a(limits, {}, turn_about({0, 0, 1}, leaning));
            CHECK(std::abs(a.world.measure(a.joint)) < 1e-3f);  // leaning is no twist
            a.world.push_and_turn(a.arm, {}, a.bone() * (way * 0.05f));  // about 10 turns a second
            for (int i = 0; i < 240; ++i) {
                a.world.step(kStep);
                least = std::min(least, a.world.measure(a.joint)), most = std::max(most, a.world.measure(a.joint)), leaned = std::max(leaned, std::abs(angle(a.bone(), {0, -1, 0}) - leaning));
            }
        }
        std::println("leaning by {:.1f} and twisted between -0.5 and 0.9: from {:.4f} to {:.4f}, and it changed its lean by {:.4f}", leaning, least, most, leaned);
        CHECK(least > -0.53f && least < -0.48f && most > 0.88f && most < 0.93f);
    }
}

// Its stiffness takes away spin as evenly as a brake does: it stands still after spin x inertia / strength.
void test_brake() {
    JointSetup s;
    s.motor.strength = 2;
    Arm a(s);
    a.world.push_and_turn(a.arm, {}, {1.5f, 0, 0});
    a.world.step(kStep);
    const float m = a.world.mass(a.arm), spin = length(a.world.spin(a.arm)), about = length(a.world.angular_momentum(a.arm)) / spin + m * 0.09f, wanted = spin * about / 2;
    int steps = 0;
    while (length(a.world.spin(a.arm)) > 1e-3f && steps < 600) {
        a.world.step(kStep), ++steps;
    }
    std::println("a brake of 2 Nm stops {:.2f} turns a second after {:.3f} s, by the formula {:.3f}", spin / (2 * kPi), static_cast<float>(steps) * kStep, wanted);
    CHECK(std::abs(static_cast<float>(steps) * kStep - wanted) < 0.02f + 0.02f * wanted);
    // Strong enough it holds the arm out against its weight, too weak it lets it sink.
    for (const float part : {0.9f, 1.1f}) {
        JointSetup j;
        j.motor.strength = part * m * 9.81f * 0.3f;
        Arm out(j, {0, -9.81f, 0}, turn_about({0, 0, 1}, kPi / 2));
        for (int i = 0; i < 300; ++i) {
            out.world.step(kStep);
        }
        const double sank = 2 - out.world.where(out.arm).at.y;
        std::println("with {:.1f} of the strength that its weight asks for, the arm sinks by {:.4f} m", part, sank);
        CHECK(part > 1 ? sank < 0.002 : sank > 0.03);
    }
}

void test_refused() {
    const auto refused = [](const JointSetup& s) {
        try {
            const Arm arm(s);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    CHECK(refused({.kind = JointKind::hinge, .lean = 1}) && refused({.lean = -1}) && refused({.lean = 3.1f}) && !refused({.lean = 3}));
}

}  // namespace

int main() {
    test_cone();
    test_twist();
    test_brake();
    test_refused();
    std::println("ball joints: all good");
}
