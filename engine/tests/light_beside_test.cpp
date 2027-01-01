// Thrown light that is worked out beside the pictures is the same as when one waits for it, nothing that changes meanwhile is lost, and no frame waits.
#include "engine/view/light_beside.hpp"

#include <algorithm>
#include <chrono>
#include <print>
#include <thread>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

const ProbeBox kBox{.low = {-7, 0.5, -7}, .counts = {8, 3, 8}, .apart = 2};

Shape ground() {
    Shape shape;
    shape.corners = {{.at = {-50, 0, -50}}, {.at = {-50, 0, 50}}, {.at = {50, 0, 50}}, {.at = {50, 0, -50}}};
    shape.triangles = {0, 1, 2, 0, 2, 3};
    return shape;
}
void build(BouncedLight& light, bool with_ball) {
    light.clear();
    light.add(ground(), {}, {0.5F, 0.4F, 0.3F});
    if (with_ball) {
        light.add(ball(64), {{0.3, 2, 0.1}, {}}, {0.8F, 0.1F, 0.1F});
    }
}
bool same(const LightProbes& a, const LightProbes& b) {
    const auto one = [](const Probe& p, const Probe& q) { return p.light == q.light && p.counts == q.counts; };
    return a.count() > 0 && std::ranges::equal(a.probes, b.probes, one) && std::ranges::equal(a.wide_probes, b.wide_probes, one);
}

void test_as_if_waited_for(Jobs& jobs) {
    Errands errands(0);
    LightBeside beside(errands);
    BouncedLight scene(kBox), should(kBox);
    build(scene, false);
    CHECK(!beside.update(scene, afternoon(), 1) && !beside.settled());
    build(scene, true);  // while the first is under way
    CHECK(!beside.update(scene, afternoon(), 1));
    CHECK(errands.run_one());
    CHECK(beside.update(scene, afternoon(), 1));
    build(should, false);
    should.under(afternoon(), jobs);
    CHECK(same(beside.last(), should.last()));
    CHECK(!beside.update(scene, afternoon(), 1) && errands.run_one() && beside.update(scene, afternoon(), 1));
    build(should, true);
    should.under(afternoon(), jobs);
    CHECK(same(beside.last(), should.last()));
    CHECK(!beside.update(scene, afternoon(), 1) && beside.settled() && !errands.run_one());  // nothing is new, so nothing is done
    const Lamp lamp{.at = {2, 2, 0}, .light = {1, 1, 1}};
    scene.use_lamps({&lamp, 1}), should.use_lamps({&lamp, 1});
    CHECK(!beside.update(scene, afternoon(), 1) && errands.run_one() && beside.update(scene, afternoon(), 1));
    should.under(afternoon(), jobs);
    CHECK(same(beside.last(), should.last()));
    const Daylight evening = daylight_at(unit({-0.9F, 0.2F, 0}));
    CHECK(!beside.update(scene, evening, 2) && errands.run_one() && beside.update(scene, evening, 2));
    should.under(evening, jobs);
    CHECK(same(beside.last(), should.last()));
    beside.update(scene, afternoon(), 3);  // and one that ends with an errand that nobody has done yet
}

void test_nobody_waits() {
    Errands errands(1);
    LightBeside beside(errands);
    BouncedLight scene(kBox);
    double longest = 0, until = 0;
    for (int round = 0; round < 3; ++round) {
        build(scene, round % 2 == 0);
        const Stopwatch since;
        for (bool there = false; !there && since.seconds() < 120;) {
            const Stopwatch frame;
            there = beside.update(scene, afternoon(), 1);
            longest = std::max(longest, frame.seconds());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        until = std::max(until, since.seconds());
        CHECK(beside.last().count() > 0);
    }
    std::println("the new light was there after {:.0f} ms at most, and no frame waited longer than {:.2f} ms", until * 1000, longest * 1000);
    CHECK(longest < until / 4);
}

}  // namespace

int main() {
    Jobs jobs;
    test_as_if_waited_for(jobs);
    test_nobody_waits();
    std::println("ok");
}
