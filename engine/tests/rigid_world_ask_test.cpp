// The world finds bodies through a tree of those that stand or sleep and a row of those that are awake. Nobody may notice: for each question it must give the
// same answer as if every body were asked, one after another. Here each body gets a world of its own, in which there is nothing to find it by. While that is
// asked, bodies fall, pile up, fall asleep, are woken, come and go, and are asked for right after that, before the next step.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <vector>

#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr Place kFar{200'000, 0, -300'000};  // floats alone would be off by centimetres there

struct Known {
    BodyId id;
    Setup setup;
    Place before{};
};

Dice dice;
double number(double low, double high) { return low + (high - low) * dice.next(100'000) / 100'000; }
float small(double low, double high) { return static_cast<float>(number(low, high)); }

Setup any_body(double height) {
    Setup s;
    const std::uint32_t kind = dice.next(3);
    s.solid = {.shape = kind == 0 ? Shape::ball : kind == 1 ? Shape::capsule : Shape::box, .half = {small(0.1, 0.6), small(0.1, 1.2), small(0.1, 0.6)}};
    s.where = {kFar + Vec3{small(-15, 15), static_cast<float>(height), small(-15, 15)}, evened({small(-1, 1), small(-1, 1), small(-1, 1), 1})};
    s.velocity = {small(-8, 8), small(-3, 3), small(-8, 8)};
    s.density = dice.next(4) == 0 ? 0 : 500;
    return s;
}

struct Answers {
    int met = 0, around = 0, near = 0, passed = 0, shot_past = 0;
    float worst = 0;  // difference
};

void ask(const World& world, const std::vector<Known>& all, Answers& sum) {
    std::vector<World> alone(all.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        Setup s = all[i].setup;
        s.where = world.where(all[i].id), s.velocity = {}, s.density = 0;
        alone[i].add(s);
    }
    for (int k = 0; k < 40; ++k) {
        const Place from = kFar + Vec3{small(-18, 18), small(0, 6), small(-18, 18)};
        const Vec3 way{small(-20, 20), small(-5, 5), small(-20, 20)};
        const float radius = k % 2 == 0 ? 0 : small(0.05, 0.8), reach = small(0.2, 4);
        const Solid solid{.half = {0.5f, 0.9f, 0.5f}};
        std::optional<Met> first;
        std::vector<std::uint32_t> meets, stands;
        std::vector<Meeting> meeting;
        std::vector<Standing> standing;
        for (std::size_t i = 0; i < all.size(); ++i) {
            const std::optional<Met> one = alone[i].first_on(from, way, radius);
            if (one && (!first || one->part < first->part)) {
                first = one, first->body = all[i].id;
            }
            meeting.clear(), standing.clear();
            alone[i].meet(solid, {from, {}}, 0.1f, meeting);
            alone[i].around(from, reach, standing);
            meets.insert(meets.end(), meeting.size(), all[i].id.slot);
            stands.insert(stands.end(), standing.size(), all[i].id.slot);
        }
        const std::optional<Met> found = world.first_on(from, way, radius);
        CHECK(found.has_value() == first.has_value());
        if (found && first) {
            // Not to the last digit: whoever comes into a world has the length of its turn put right once more.
            sum.worst = std::max({sum.worst, std::abs(found->part - first->part), length(found->out - first->out)});
            CHECK(found->body.slot == first->body.slot);
            ++sum.met;
        }
        meeting.clear(), standing.clear();
        world.meet(solid, {from, {}}, 0.1f, meeting);
        world.around(from, reach, standing);
        std::vector<std::uint32_t> meets_now, stands_now;
        std::ranges::transform(meeting, std::back_inserter(meets_now), [](const Meeting& m) { return m.body.slot; });
        std::ranges::transform(standing, std::back_inserter(stands_now), [](const Standing& s) { return s.body.slot; });
        std::ranges::sort(meets), std::ranges::sort(stands);  // the world promises the order of the bodies
        CHECK(meets == meets_now && stands == stands_now);
        sum.near += static_cast<int>(meets.size()), sum.around += static_cast<int>(stands.size());

        std::vector<Passing> passing;
        world.passing(from, reach, passing);
        for (const Known& one : all) {
            const Vec3 on = world.where(one.id).at - one.before, start = one.before - from;
            const float far = dot(on, on), part = far > 0 ? std::clamp(-dot(start, on) / far, 0.0f, 1.0f) : 1;
            if (world.mass(one.id) > 0 && length(start + on * part) < reach) {
                CHECK(std::ranges::any_of(passing, [&](const Passing& p) { return p.body.slot == one.id.slot; }));
                ++sum.passed;
            }
        }
    }
}

// Who flew metres within the last step was also halfway, where it no longer is.
void ask_halfway(const World& world, const std::vector<Known>& all, Answers& sum) {
    for (const Known& one : all) {
        const Vec3 on = world.where(one.id).at - one.before;
        if (length(on) < 1.5f) {
            continue;
        }
        std::vector<Passing> passing;
        world.passing(one.before + on * 0.3f, 0.05f, passing);
        CHECK(std::ranges::any_of(passing, [&](const Passing& p) { return p.body.slot == one.id.slot; }));
        ++sum.shot_past;
    }
}

}  // namespace

int main() {
    World world;
    std::vector<Known> all;
    const auto add = [&](const Setup& s) { all.push_back({world.add(s), s, s.where.at}); };
    Setup floor;
    floor.solid.half = {2000, 0.5f, 2000}, floor.where.at = kFar + Vec3{0, -0.5f, 0}, floor.density = 0;
    add(floor);
    for (int i = 0; i < 120; ++i) {
        add(any_body(number(0.5, 10)));
    }
    Answers sum;
    ask(world, all, sum);  // before the first step
    std::size_t most = 0, fewest = all.size();
    for (int step = 0; step < 900; ++step) {
        for (Known& one : all) {
            one.before = world.where(one.id).at;
        }
        if (step % 60 == 59 && step < 360) {  // later they shall come to rest
            for (int i = 0; i < 6; ++i) {
                const BodyId shot = all[1 + dice.next(static_cast<std::uint32_t>(all.size() - 1))].id;
                world.push(shot, {small(-150, 150) * world.mass(shot), 0, 150 * world.mass(shot)});
            }
        }
        world.step(1.0f / 60);
        most = std::max(most, world.awake()), fewest = std::min(fewest, world.awake());
        if (step % 60 == 59) {
            ask(world, all, sum);
            ask_halfway(world, all, sum);
            for (int i = 0; i < 4 && step < 500; ++i) {
                const std::size_t gone = 1 + dice.next(static_cast<std::uint32_t>(all.size() - 1));
                CHECK(world.remove(all[gone].id));
                all.erase(all.begin() + static_cast<std::ptrdiff_t>(gone));
                add(any_body(number(3, 8)));
            }
            const Known& pushed = all[1 + dice.next(static_cast<std::uint32_t>(all.size() - 1))];
            world.push(pushed.id, {0, world.mass(pushed.id) * 3, 0});
            for (Known& one : all) {
                one.before = world.where(one.id).at;  // passing() speaks of the last step; who has just come was nowhere else
            }
        }
        if (step % 60 == 0 && step > 0) {
            ask(world, all, sum);
        }
    }
    std::printf("%d ways ended at a body, %d touched, %d stood near, %d passed, %d of them fast; between %zu and %zu were awake\n", sum.met, sum.near, sum.around, sum.passed, sum.shot_past, fewest, most);
    std::printf("largest difference %.7f\n", static_cast<double>(sum.worst));
    CHECK(sum.worst < 0.001f);
    CHECK(sum.met > 300 && sum.near > 100 && sum.around > 1000 && sum.passed > 100 && sum.shot_past > 20);
    CHECK(most > 80 && fewest * 3 < most * 2);  // many slept, so both kinds were asked for
}
