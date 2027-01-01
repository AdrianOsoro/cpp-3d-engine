// What the tests of scenes have in common: a few kinds of data, prefabs, and families that are made in any order.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/scene/scene.hpp"
#include "engine/tests/check.hpp"
#include "engine/things/family.hpp"

namespace scene_test {

using namespace engine;

struct Glow {
    Vec3 colour{1, 1, 1};
    float reach = 5;
    bool on = true;
};
struct Friends {
    Thing best;
    std::array<Thing, 3> others;
};
enum class Mood : std::uint8_t { calm, cross };
struct Numbers {
    std::int64_t whole = 0;
    std::uint64_t natural = 0;
    double wide = 0;
    float narrow = 0;
    std::int8_t small = 0;
    Mood mood = Mood::calm;
};
struct Marked {};

inline Descriptions make_kinds() {
    Descriptions kinds;
    kinds.add_engine_kinds();
    kinds.add<Glow>("glow", field("colour", &Glow::colour).within(0, 1), field("reach", &Glow::reach).within(0, 100), field("on", &Glow::on));
    kinds.add<Friends>("friends", field("best", &Friends::best), field("others", &Friends::others));
    kinds.add<Numbers>("numbers", field("whole", &Numbers::whole), field("natural", &Numbers::natural), field("wide", &Numbers::wide), field("narrow", &Numbers::narrow), field("small", &Numbers::small),
                       field("mood", &Numbers::mood).called({"calm", "cross"}));
    kinds.add<Marked>("marked");
    return kinds;
}

inline constexpr std::string_view kPrefabs = R"(
prefab lamp
  pose
  before
  glow reach=6
prefab post from lamp
  glow reach=12
  part bulb is lamp
    hangs on=@arm at=0.5,0,0
  part arm
    pose
    hangs on=@root at=0,3,0 turn=90
    friends best=@bulb
)";

// Families of five, each hanging on the one before. The order in which they are made is `order`; each says by its number who it is, and gets that as its id.
inline void make_families(Scene& scene, const std::vector<std::uint32_t>& order) {
    std::vector<Thing> all(order.size());
    for (const std::uint32_t i : order) {
        const Pose pose = posed({i * 0.25, 1, -3.0 * i}, static_cast<float>(i) * 0.1F);
        all[i] = i % 3 == 0 ? scene.things().make(pose, Before{pose, {}}) : scene.things().make(pose);
        scene.add(all[i], SceneId{i + 1});
        scene.call(all[i], "Nr. " + std::to_string(i));
        scene.show(all[i], {.path = i % 2 == 0 ? "models/box.shape" : "models/ball.shape"});
    }
    for (const std::uint32_t i : order) {
        if (i % 5 != 0) {
            CHECK(hang(scene.things(), all[i], all[i - 1], {{0.5F, 1, 0}, turn_about({0, 0, 1}, 0.1F)}));
        }
    }
    Jobs jobs(1);
    Family().follow(scene.things(), jobs);  // as in every step
}

}  // namespace scene_test
