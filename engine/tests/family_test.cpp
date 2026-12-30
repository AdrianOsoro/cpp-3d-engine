// Parents and children: a child is where its parent carries it, however long the chain, in whatever order they were made, and on any
// number of threads.
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/things/family.hpp"

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

bool near(Place a, Place b, double by = 1e-5) { return std::abs(a.x - b.x) < by && std::abs(a.y - b.y) < by && std::abs(a.z - b.z) < by; }

void test_car() {
    Jobs jobs(1);
    Things things;
    Family family;
    // Made in the wrong order on purpose: the bolt first, the car last.
    const Thing bolt = things.make(Pose{}), wheel = things.make(Pose{}), car = things.make(posed({300000, 5, -20}, 0));
    CHECK(hang(things, wheel, car, {{1, 0.3F, -2}, {}}) && hang(things, bolt, wheel, {{0, 0.2F, 0}, {}}));
    CHECK(near(things.get<Pose>(wheel)->at, {300001, 5.3, -22}) && near(things.get<Pose>(bolt)->at, {300001, 5.5, -22}));  // at once
    things.set(car, posed({300000, 5, -20}, kPi / 2));  // to the east: what was in front is in the east, what was right in the south
    family.follow(things, jobs);
    CHECK(near(things.get<Pose>(wheel)->at, {300002, 5.3, -19}) && near(things.get<Pose>(bolt)->at, {300002, 5.5, -19}));
    things.get<Hangs>(wheel)->where.turn = turn_about({1, 0, 0}, kPi);  // half a round: the bolt is below now
    family.follow(things, jobs);
    CHECK(near(things.get<Pose>(bolt)->at, {300002, 5.1, -19}));

    CHECK(!hang(things, car, bolt, {}) && !hang(things, car, car, {}) && !things.get<Hangs>(car));  // no rings
    CHECK(!hang(things, Thing{}, car, {}) && !hang(things, bolt, Thing{}, {}));

    // Gone is gone: the wheel stays where it was, and the bolt still hangs on it.
    things.remove(car);
    family.follow(things, jobs);
    CHECK(!things.get<Hangs>(wheel) && things.get<Hangs>(bolt) && near(things.get<Pose>(wheel)->at, {300002, 5.3, -19}));
    // Onto something else, without a jump.
    const Thing crane = things.make(posed({300010, 0, 0}, 1, 0.5F));
    CHECK(hang_as_it_is(things, wheel, crane));
    family.follow(things, jobs);
    CHECK(near(things.get<Pose>(wheel)->at, {300002, 5.3, -19}) && near(things.get<Pose>(bolt)->at, {300002, 5.1, -19}));
}

// Three thousand chains of one to six, all turning, for a thousand steps: every one where joining the turns by hand puts it.
void test_many() {
    std::vector<Pose> first;
    for (const unsigned threads : {1u, 7u}) {
        Jobs jobs(threads);
        Things things;
        Family family;
        std::vector<Thing> all;
        std::vector<int> up;
        for (int i = 0; i < 10000; ++i) {
            all.push_back(things.make(posed({i * 0.5, 0, 0}, static_cast<float>(i))));
            up.push_back(i % 6 == 0 || i % 7 == 0 ? -1 : i - 1);
        }
        for (std::size_t i = all.size(); i-- > 0;) {  // the last first
            if (up[i] >= 0) {
                CHECK(hang(things, all[i], all[static_cast<std::size_t>(up[i])], {{0.5F, 0.1F, 0}, turn_about({0, 0, 1}, 0.3F)}));
            }
        }
        for (int step = 0; step < 1000; ++step) {
            for (std::size_t i = 0; i < all.size(); ++i) {
                if (up[i] < 0) {
                    Pose& pose = *things.get<Pose>(all[i]);
                    pose.turn = evened(turn_about({0, 1, 0}, 0.01F) * pose.turn);
                }
            }
            family.follow(things, jobs);
        }
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Pose& pose = *things.get<Pose>(all[i]);
            if (up[i] >= 0) {
                const Pose& parent = *things.get<Pose>(all[static_cast<std::size_t>(up[i])]);
                const Pose wanted = parent * Local{{0.5F, 0.1F, 0}, turn_about({0, 0, 1}, 0.3F)};
                CHECK(near(pose.at, wanted.at) && std::abs(dot(pose.turn, wanted.turn)) > 0.99999F);
            }
            if (threads == 1) {
                first.push_back(pose);
            } else {
                CHECK(pose.at == first[i].at && pose.turn == first[i].turn);
            }
        }
    }
}

void test_ring() {
    Jobs jobs(1);
    Things things;
    Family family;
    const Thing a = things.make(Pose{}), b = things.make(Pose{});
    CHECK(hang(things, a, b, {}));
    things.set(b, Hangs{a, {}});  // past hang()
    bool threw = false;
    try {
        family.follow(things, jobs);
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);
}

}  // namespace

int main() {
    test_car();
    test_many();
    test_ring();
    std::println("family: all good");
}
