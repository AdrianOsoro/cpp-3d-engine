// Thrown light that is worked out beside the pictures is the same as when one waits for it, nothing that changes meanwhile is lost, no frame waits, and when memory
// runs out the old light stays until it has been tried again.
#include "engine/view/light_beside.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <new>
#include <print>
#include <stdexcept>
#include <thread>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/probe_walls.hpp"

using namespace engine;

namespace {

constexpr long kNever = std::numeric_limits<long>::max() / 2;
std::atomic<long> good_ones = kNever;  // so many more times there is memory, and then once there is none

}  // namespace

void* operator new(std::size_t size) {
    if (good_ones.fetch_sub(1) == 0) {
        throw std::bad_alloc();
    }
    if (void* const memory = std::malloc(size)) {
        return memory;
    }
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }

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

Shape wall() {
    Shape shape;
    shape.corners = {{.at = {0.5, 0, -50}}, {.at = {0.5, 9, -50}}, {.at = {0.5, 9, 50}}, {.at = {0.5, 0, 50}}};
    shape.triangles = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
    return shape;
}

// Wherever it is that memory runs out: what was there stays whole, and the next time all is as it should be.
void test_no_memory() {
    Jobs jobs(1);
    const ProbeBox box{.low = {-3, 0.5, -3}, .counts = {3, 2, 3}, .apart = 2};
    const Lamp lamp{.at = {2, 2, 0}, .light = {1, 1, 1}};
    const auto change = [&](BouncedLight& light) { light.add(wall(), {}, {0.5F, 0.4F, 0.3F}), light.use_lamps({&lamp, 1}); };
    BouncedLight before(box), after(box);
    before.add(ground(), {}, {0.5F, 0.4F, 0.3F}), after.add(ground(), {}, {0.5F, 0.4F, 0.3F});
    before.under(afternoon(), jobs), change(after), after.under(afternoon(), jobs);
    CHECK(!same(before.last(), after.last()));
    int failed = 0;
    for (long which = 0;; which += 1 + which / 50) {
        BouncedLight light(box);
        light.add(ground(), {}, {0.5F, 0.4F, 0.3F});
        light.under(afternoon(), jobs);
        change(light);
        good_ones = which;
        const bool threw = throws<std::bad_alloc>([&] { light.under(afternoon(), jobs); });
        good_ones = kNever;
        if (!threw) {
            CHECK(same(light.last(), after.last()));
            break;
        }
        ++failed;
        CHECK(same(light.last(), before.last()) && light.last().walls->cuts().empty());
        light.under(afternoon(), jobs);
        CHECK(same(light.last(), after.last()) && !light.last().walls->cuts().empty());
    }
    std::println("memory ran out in {} places, and each time the old light stayed and the next was right", failed);
    CHECK(failed > 30);

    Errands errands(0);
    LightBeside beside(errands);
    BouncedLight light(box);
    light.add(ground(), {}, {0.5F, 0.4F, 0.3F});
    CHECK(!beside.update(light, afternoon(), 1) && errands.run_one() && beside.update(light, afternoon(), 1));
    change(light);
    CHECK(!beside.update(light, afternoon(), 1));
    for (int time = 0, wait = LightBeside::kFirstWait; time < 3; ++time, wait *= 2) {
        good_ones = 20;
        CHECK(errands.run_one());
        good_ones = kNever;
        for (int i = 0; i < wait; ++i) {
            CHECK(!beside.update(light, afternoon(), 1) && same(beside.last(), before.last()) && !errands.run_one());
        }
        CHECK(!beside.update(light, afternoon(), 1));  // and now it is asked again
    }
    CHECK(errands.run_one() && beside.update(light, afternoon(), 1) && same(beside.last(), after.last()));
    CHECK(!beside.update(light, afternoon(), 1) && !errands.run_one());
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

// A street of a million triangles: it is handed over without being copied, so no frame feels how large it is.
void test_large() {
    constexpr int kAcross = kWatched ? 100 : 700;
    Shape floor;
    for (int i = 0; i <= kAcross; ++i) {
        for (int k = 0; k <= kAcross; ++k) {
            const auto at = [](int step) { return 60 * (static_cast<float>(step) / kAcross - 0.5F); };
            floor.corners.push_back({.at = {at(k), 0.1F * std::sin(at(k)) * std::sin(at(i)), at(i)}});
        }
    }
    for (std::uint32_t i = 0; i < kAcross * (kAcross + 1); ++i) {
        if (const std::uint32_t below = i + kAcross + 1; i % (kAcross + 1) != kAcross) {
            floor.triangles.insert(floor.triangles.end(), {i, below, below + 1, i, below + 1, i + 1});
        }
    }
    Errands errands(1);
    LightBeside beside(errands);
    BouncedLight scene({.low = {-20, 0.5, -20}, .counts = {21, 5, 21}, .apart = 2});
    scene.add(floor, {}, {0.5F, 0.4F, 0.3F});
    double longest = 0, first = 0, second = 0;
    for (int round = 0; round < 2; ++round) {
        const Stopwatch since;
        for (bool there = false; !there && since.seconds() < 120;) {
            const Stopwatch frame;
            there = beside.update(scene, afternoon(), static_cast<std::uint64_t>(round));
            longest = std::max(longest, frame.seconds());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        (round == 0 ? first : second) = since.seconds();
    }
    std::println("{} triangles: the light was there after {:.0f} ms the first time and {:.0f} ms under another sun, and no frame waited longer than {:.2f} ms", scene.triangles(), first * 1000, second * 1000, longest * 1000);
    CHECK(longest < first / 50 && second < first);
}

}  // namespace

int main() {
    Jobs jobs;
    test_as_if_waited_for(jobs);
    test_no_memory();
    test_nobody_waits();
    test_large();
    std::println("ok");
}
