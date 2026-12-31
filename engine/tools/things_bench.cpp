// How long the store of things and the grid take, beside the way one would write them first: engine_things_bench [COUNT]
#include <atomic>
#include <cstdlib>
#include <memory>
#include <print>
#include <vector>

#include "engine/tests/dice.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/near.hpp"
#include "engine/things/things.hpp"
#include "engine/tools/arguments.hpp"

using namespace engine;

namespace {

constexpr int kRounds = 60;
constexpr double kStep = 0.05;

struct Velocity {
    Vec3 metres_a_second;
};
struct Baggage {  // what else a thing in a game has, and what moving it should not have to read
    char bytes[64]{};
};

// The simple way: every thing an object of its own with a virtual function.
struct Object {
    virtual ~Object() = default;
    virtual void step() = 0;
    Place at;
};
struct Mover : Object {
    Pose before;
    Vec3 velocity;
    Baggage baggage;
    void step() override {
        before.at = at;
        at = {at.x + static_cast<double>(velocity.x) * kStep, at.y + static_cast<double>(velocity.y) * kStep, at.z + static_cast<double>(velocity.z) * kStep};
    }
};

void move(const Velocity& v, Pose& pose) {
    const Vec3 m = v.metres_a_second;
    pose.at = {pose.at.x + static_cast<double>(m.x) * kStep, pose.at.y + static_cast<double>(m.y) * kStep, pose.at.z + static_cast<double>(m.z) * kStep};
}

}  // namespace

int main(int argc, char** argv) {
    const auto count = static_cast<std::uint32_t>(argc > 1 ? std::max(100.0, tools::numbers(argv[1]).at(0)) : 100000);
    Jobs all, one(1);
    Dice dice;
    Things things;
    std::vector<std::unique_ptr<Object>> objects;
    std::vector<Thing> handles;
    const auto somewhere = [&] { return dice.next(1U << 20) / double(1U << 20) * 2000 - 1000; };  // 2 x 2 km
    for (std::uint32_t i = 0; i < count; ++i) {
        const Pose pose = posed({somewhere(), 0, somewhere()}, 0, 0);
        const Velocity velocity{{static_cast<float>(dice.next(100)) * 0.01F, 0, 1}};
        handles.push_back(i % 4 == 0 ? things.make(pose, velocity, Baggage{}, Before{pose, {}}, Drives{}) : things.make(pose, velocity, Baggage{}, Before{pose, {}}));
        auto mover = std::make_unique<Mover>();
        mover->at = pose.at;
        mover->velocity = velocity.metres_a_second;
        objects.push_back(std::move(mover));
    }
    for (std::uint32_t i = count; i > 1; --i) {  // as after a while of coming and going: neighbours in the list are not neighbours in memory
        std::swap(objects[i - 1], objects[dice.next(i)]);
    }

    std::println("{} things on 2 x 2 km", count);
    const auto step = [&](Jobs& jobs) {
        remember(things, jobs);
        things.each<const Velocity, Pose>(jobs, move);
    };
    std::println("remember and move: objects of their own {:.3f} ms; store {:.3f} ms with 1 thread, {:.3f} ms with {}",
                 tools::best_ms(kRounds, [&] { for (const auto& object : objects) { object->step(); } }),
                 tools::best_ms(kRounds, [&] { step(one); }), tools::best_ms(kRounds, [&] { step(all); }), all.threads());
    std::println("move only:         store {:.3f} ms with 1 thread, {:.3f} ms with {}", tools::best_ms(kRounds, [&] { things.each<const Velocity, Pose>(move); }),
                 tools::best_ms(kRounds, [&] { things.each<const Velocity, Pose>(all, move); }), all.threads());
    double sum = 0;
    std::println("by handle:         {:.3f} ms for all, one after another", tools::best_ms(kRounds, [&] { for (const Thing thing : handles) { sum += things.get<const Pose>(thing)->at.x; } }));

    NearGrid grid;
    std::println("grid made anew:    {:.3f} ms with 1 thread, {:.3f} ms with {}", tools::best_ms(kRounds, [&] { grid.rebuild(things, one); }),
                 tools::best_ms(kRounds, [&] { grid.rebuild(things, all); }), all.threads());
    for (const double r : {2.0, 8.0, 30.0}) {
        std::atomic<std::size_t> found = 0;
        const auto ask = [&](Jobs& jobs) {
            found = 0;
            things.each_block<const Pose>(jobs, [&](std::size_t, std::span<const Thing>, std::span<const Pose> poses) {
                std::size_t here = 0;
                for (const Pose& pose : poses) {
                    grid.each_within(pose.at, r, [&](const NearGrid::Entry&, double) { ++here; });
                }
                found += here;
            });
        };
        const double alone = tools::best_ms(3, [&] { ask(one); }), together = tools::best_ms(10, [&] { ask(all); });
        std::println("everyone asks who is within {:2} m: {:.2f} ms with 1 thread, {:.2f} ms with {}; {:.1f} found each", r, alone, together, all.threads(), static_cast<double>(found) / count);
    }
    std::size_t found = 0;
    const double simple = tools::best_ms(3, [&] {
        for (std::uint32_t i = 0; i < 100; ++i) {
            const Place middle = things.get<const Pose>(handles[i])->at;
            for (const auto& object : objects) {
                const double x = object->at.x - middle.x, z = object->at.z - middle.z;
                found += x * x + z * z <= 64 ? 1 : 0;
            }
        }
    });
    std::println("without a grid one question takes {:.3f} ms, all of them {:.0f} ms", simple / 100, simple / 100 * count);
    std::println("a tenth goes and comes back, inside a loop: {:.3f} ms", tools::best_ms(20, [&] {
        things.each<const Pose, const Velocity, const Baggage, const Before>(all, [](Later& later, Thing thing, const Pose& pose, const Velocity& v, const Baggage& baggage, const Before& before) {
            if (thing.slot % 10 == 0) {
                later.remove(thing);
                later.make(pose, v, baggage, before);
            }
        });
    }));
    return sum == 0.12345 && found == 1 ? 1 : 0;  // so that nothing is left out as useless
}
