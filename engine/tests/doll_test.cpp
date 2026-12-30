// People who fall: put together as people are, down stairs without a joint that comes apart or bends the wrong way, and then they lie still.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <print>
#include <span>
#include <stdexcept>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/doll.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kPi = std::numbers::pi_v<float>;
float length(Vec3 v) { return std::sqrt(dot(v, v)); }

void fixed(World& world, Place low, Place high) {
    Setup s;
    s.solid.half = (high - low) * 0.5f, s.where = {low + s.solid.half, {}}, s.density = 0;
    world.add(s);
}

// How far the joints are from where they should be: metres apart, and radians beyond a limit. Looked up from the plan and the bones alone.
struct Off {
    float apart = 0, beyond = 0;
};
Off off(const World& world, const DollPlan& plan, const Doll& doll) {
    Off worst;
    for (std::size_t i = 0; i < plan.bones.size(); ++i) {
        const Bone& bone = plan.bones[i];
        if (bone.on < 0) {
            continue;
        }
        const Bone& on = plan.bones[static_cast<std::size_t>(bone.on)];
        const Transform &a = world.where(doll.bones[static_cast<std::size_t>(bone.on)]), &b = world.where(doll.bones[i]);
        const Vec3 at = bone.joint.at - Place{};
        worst.apart = std::max(worst.apart, length(a.at + turned(a.turn, at - on.middle) - (b.at + turned(b.turn, at - bone.middle))));
        const float now = world.measure(doll.joints[i]);
        worst.beyond = std::max({worst.beyond, bone.joint.low - now, now - bone.joint.high});
        if (bone.joint.kind == JointKind::ball) {
            const Vec3 points = turned(b.turn, bone.joint.axis), middle = turned(a.turn, unit(bone.joint.towards));
            worst.beyond = std::max(worst.beyond, std::atan2(length(cross(points, middle)), dot(points, middle)) - bone.joint.lean);
        }
    }
    return worst;
}

void test_put_together() {
    for (const float height : {1.1f, 1.75f, 2.0f}) {
        World world({.gravity = {}});
        const DollPlan plan = person(height, 20 * height * height);
        const Doll doll = add(world, plan, {{100'000, 7, -30}, turn_about({0, 1, 0}, 0.7f)});
        float kilos = 0, top = 0, bottom = 10;
        for (std::size_t i = 0; i < plan.bones.size(); ++i) {
            const Bone& b = plan.bones[i];
            const float up = b.solid.shape == Shape::capsule ? b.solid.half.x + b.solid.half.y : b.solid.half.y;
            kilos += world.mass(doll.bones[i]), top = std::max(top, b.middle.y + up), bottom = std::min(bottom, b.middle.y - up);
        }
        CHECK(plan.bones.size() == 16 && std::abs(kilos - 20 * height * height) < 0.01f && std::abs(top - height) < 1e-3f && std::abs(bottom) < 1e-3f);
        for (int i = 0; i < 60; ++i) {
            world.step(kStep);
        }
        for (const World::Contact& c : world.contacts()) {
            for (int k = 0; k < c.count; ++k) {
                CHECK(c.point[static_cast<std::size_t>(k)].gap > 0);  // no part is in another
            }
        }
        const Off now = off(world, plan, doll);
        CHECK(now.apart < 1e-4f && now.beyond < 1e-3f);  // and no joint begins beyond its limit
        remove(world, doll);
        CHECK(world.bodies() == 0);
    }
    World world;
    DollPlan wrong = person();
    wrong.bones[3].on = 3;
    bool refused = false;
    try {
        add(world, wrong, {});
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    CHECK(refused && world.bodies() == 0);
}

// Sixty people fall down a flight of stairs, each in another way. Edges and speed are the worst that joints meet.
void test_stairs() {
    std::vector<float> apart, beyond;
    float fastest = 0;
    int restless = 0;
    const DollPlan plan = person();
    for (int flight = 0; flight < 5; ++flight) {
        World world;
        fixed(world, {-20, -1, -30}, {20, 0, 30});
        for (int i = 0; i < 16; ++i) {
            fixed(world, {-20, 0, 0.3 * i}, {20, 0.17 * (i + 1), i == 15 ? 12 : 0.3 * (i + 1)});  // down towards the north
        }
        std::vector<Doll> dolls;
        for (int i = 0; i < 12; ++i) {
            const Quat turn = turn_about(unit({0.05f * static_cast<float>(flight), 1, 0.03f}), static_cast<float>(i) * kPi / 6 + 0.1f * static_cast<float>(flight));
            dolls.push_back(add(world, plan, {{-16.5 + 3 * i, 2.8, 6}, turn}, {0.3f * static_cast<float>(i % 3 - 1), 0, -3 - 0.2f * static_cast<float>(i)}));
        }
        std::vector<Off> worst(dolls.size());
        for (int i = 0; i < 60 * 15; ++i) {
            world.step(kStep);
            for (std::size_t k = 0; k < dolls.size(); ++k) {
                const Off now = off(world, plan, dolls[k]);
                worst[k] = {std::max(worst[k].apart, now.apart), std::max(worst[k].beyond, now.beyond)};
                for (const BodyId bone : dolls[k].bones) {
                    fastest = std::max(fastest, length(world.velocity(bone)));
                }
            }
        }
        for (std::size_t k = 0; k < dolls.size(); ++k) {
            apart.push_back(worst[k].apart), beyond.push_back(worst[k].beyond);
            restless += world.asleep(dolls[k].bones[0]) ? 0 : 1;
        }
    }
    std::ranges::sort(apart), std::ranges::sort(beyond);
    const std::size_t half = apart.size() / 2, most = apart.size() * 9 / 10;
    std::println("60 down the stairs: joints open by {:.0f} mm at worst in half of the falls, {:.0f} in nine of ten, {:.0f} at most, and bend {:.0f}, {:.0f} and {:.0f} degrees too far; nothing is faster than {:.1f} m/s; {} still move after 15 s",
                 apart[half] * 1000, apart[most] * 1000, apart.back() * 1000, beyond[half] * 180 / kPi, beyond[most] * 180 / kPi, beyond.back() * 180 / kPi, fastest, restless);
    CHECK(apart[half] < 0.03f && apart[most] < 0.045f && apart.back() < 0.1f);  // for a blink, at the hardest blow: a hand against an edge
    CHECK(beyond[most] < 0.35f && fastest < 20 && restless <= 3);  // an arm that flies out is faster than who falls
}

// A heap of people, the same on any number of threads.
void test_heap() {
    std::vector<Transform> first;
    for (const unsigned threads : {1U, 8U}) {
        World world;
        Jobs jobs(threads);
        fixed(world, {-30, -1, -30}, {30, 0, 30});
        const DollPlan plan = person();
        std::vector<Doll> dolls;
        for (int i = 0; i < 100; ++i) {
            dolls.push_back(add(world, plan, {{i % 5 * 1.0 - 2, 0.5 + i / 25 * 2.0, i / 5 % 5 * 1.0 - 2}, turn_about(unit({0.3f, 1, 0.1f}), static_cast<float>(i))}));
        }
        const auto from = std::chrono::steady_clock::now();
        for (int i = 0; i < 300; ++i) {
            world.step(kStep, &jobs);
        }
        const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count() / 300;
        Off worst;
        std::vector<Transform> now;
        for (const Doll& doll : dolls) {
            worst.apart = std::max(worst.apart, off(world, plan, doll).apart);
            for (const BodyId bone : doll.bones) {
                now.push_back(world.where(bone));
            }
        }
        std::println("a heap of 100 people on {} threads: {:.2f} ms a step, joints open by {:.1f} mm at most", threads, took, worst.apart * 1000);
        CHECK(worst.apart < 0.05f);  // those at the bottom carry the others
        if (first.empty()) {
            first = now;
        }
        for (std::size_t i = 0; i < now.size(); ++i) {
            CHECK(now[i].at == first[i].at && now[i].turn == first[i].turn);
        }
    }
}

}  // namespace

int main() {
    test_put_together();
    test_stairs();
    test_heap();
    std::println("dolls: all good");
}
