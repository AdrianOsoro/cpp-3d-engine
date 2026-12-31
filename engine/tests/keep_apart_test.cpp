// Many who walk about without running into each other.
#include "engine/minds/keep_apart.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr float kStep = 1.0F / 60;

struct Crowd {
    std::vector<Passer> all;
    std::vector<Place> goals;
    std::vector<Vec2> speeds;
    double closest = 1e9;  // two came to each other, from skin to skin

    void add(Place from, Place to, float pace = 1.4F) { all.push_back({.at = from, .velocity = {}, .wished = {}, .fastest = pace * 1.2F}), goals.push_back(to), paces.push_back(pace); }
    std::vector<float> paces;

    // Seconds until all are there, or 0.
    float walk(Jobs& jobs, float most_seconds) {
        for (int step = 0; step < static_cast<int>(most_seconds / kStep); ++step) {
            bool all_there = true;
            for (std::size_t i = 0; i < all.size(); ++i) {
                const Vec3 left = goals[i] - all[i].at;
                const float far = std::hypot(left.x, left.z);
                all_there = all_there && far < 0.3F;
                const float speed = std::min(paces[i], far * 2);
                all[i].wished = far < 1e-4F ? Vec2{} : Vec2{left.x / far * speed, left.z / far * speed};
            }
            if (all_there) {
                return static_cast<float>(step) * kStep;
            }
            keep_apart(all, {}, kStep, jobs, speeds);
            for (std::size_t i = 0; i < all.size(); ++i) {
                all[i].velocity = speeds[i];
                all[i].at = all[i].at + Vec3{speeds[i].x * kStep, 0, speeds[i].z * kStep};
            }
            for (std::size_t i = 0; i < all.size(); ++i) {
                for (std::size_t j = i + 1; j < all.size(); ++j) {
                    const Vec3 apart = all[i].at - all[j].at;
                    if (std::abs(apart.y) < 1) {
                        closest = std::min(closest, static_cast<double>(std::hypot(apart.x, apart.z) - all[i].radius - all[j].radius));
                    }
                }
            }
        }
        return 0;
    }
};

void alone_and_two(Jobs& jobs) {
    Crowd one;
    one.add({0, 0, 0}, {10, 0, 0});
    CHECK(one.walk(jobs, 12) > 0 && std::abs(one.all[0].at.z) < 1e-6);

    Crowd two;  // straight at each other
    two.add({-8, 0, 0}, {8, 0, 0}), two.add({8, 0, 0}, {-8, 0, 0});
    const float took = two.walk(jobs, 20);
    std::printf("two straight at each other: %.1f s, from skin to skin %.3f m at least\n", static_cast<double>(took), two.closest);
    CHECK(took > 0 && took < 14 && two.closest > -0.001);

    Crowd floors;  // one below the other: they do not matter to each other
    floors.add({-8, 0, 0}, {8, 0, 0}), floors.add({8, 3, 0}, {-8, 3, 0});
    CHECK(floors.walk(jobs, 14) > 0 && floors.all[0].at.z == 0 && floors.all[1].at.z == 0);
}

// Who does not give way goes on straight, and the other does all of it.
void who_does_not_give_way(Jobs& jobs) {
    Crowd crowd;
    crowd.add({-8, 0, 0}, {8, 0, 0}), crowd.add({8, 0, 0.01}, {-8, 0, 0.01});
    crowd.all[0].gives_way = false;
    CHECK(crowd.walk(jobs, 20) > 0 && crowd.closest > -0.001 && crowd.all[0].at.z == 0);
}

// The hard one of the paper: all stand in a circle and want to the other side.
void circle(Jobs& jobs) {
    Crowd crowd;
    constexpr int kMany = 40;
    for (int i = 0; i < kMany; ++i) {
        const double about = 2 * std::numbers::pi * i / kMany, x = 10 * std::cos(about), z = 10 * std::sin(about);
        crowd.add({x, 0, z}, {-x, 0, -z});
    }
    const float took = crowd.walk(jobs, 90);
    std::printf("%d across a circle: all there after %.1f s, 14.3 s would be without the others; from skin to skin %.3f m at least\n", kMany, static_cast<double>(took), crowd.closest);
    CHECK(took > 0 && took < 45 && crowd.closest > -0.02);
}

// Two streams through each other, and who begins inside another gets out.
void streams(Jobs& jobs) {
    Crowd crowd;
    for (int i = 0; i < 30; ++i) {
        const double row = i % 5 * 0.9 - 1.8, back = i / 5 * 1.2;
        crowd.add({-6 - back, 0, row}, {8 + back, 0, row}), crowd.add({6 + back, 0, row + 0.1}, {-8 - back, 0, row + 0.1});
    }
    CHECK(crowd.walk(jobs, 60) > 0 && crowd.closest > -0.05);
    Crowd heap;
    for (int i = 0; i < 4; ++i) {
        heap.add({i * 0.05, 0, 0}, {i * 0.05, 0, 0});
    }
    heap.add({0, 0, 0}, {0, 0, 0});  // exactly in the first
    std::vector<Vec2> speeds;
    for (int i = 0; i < 300; ++i) {
        keep_apart(heap.all, {}, kStep, jobs, speeds);
        for (std::size_t k = 0; k < speeds.size(); ++k) {
            CHECK(std::isfinite(speeds[k].x) && std::isfinite(speeds[k].z));
            heap.all[k].velocity = speeds[k], heap.all[k].at = heap.all[k].at + Vec3{speeds[k].x * kStep, 0, speeds[k].z * kStep};
        }
    }
    for (std::size_t i = 0; i < heap.all.size(); ++i) {
        for (std::size_t j = i + 1; j < heap.all.size(); ++j) {
            const Vec3 apart = heap.all[i].at - heap.all[j].at;
            CHECK(std::hypot(apart.x, apart.z) > 0.59F);
        }
    }
}

void same_on_any_number_of_threads() {
    Jobs one(1), many(4);
    std::vector<Passer> all;
    for (int i = 0; i < 1000; ++i) {
        const double x = (i * 37 % 100) * 0.6, z = (i * 91 % 97) * 0.6;
        all.push_back({.at = {x, 0, z}, .velocity = {std::sin(static_cast<float>(i)), std::cos(static_cast<float>(i))}, .wished = {std::cos(static_cast<float>(i)), 1}});
    }
    std::vector<Vec2> a, b;
    keep_apart(all, {}, kStep, one, a);
    const auto begun = std::chrono::steady_clock::now();
    constexpr int kTimes = 20;
    for (int i = 0; i < kTimes; ++i) {
        keep_apart(all, {}, kStep, one, b);
    }
    const double took = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begun).count() / kTimes;
    std::printf("1000 in a throng: %.0f us a step on one thread\n", took);
    keep_apart(all, {}, kStep, many, b);
    CHECK(a == b);
}

}  // namespace

int main() {
    Jobs jobs(2);
    alone_and_two(jobs);
    who_does_not_give_way(jobs);
    circle(jobs);
    streams(jobs);
    same_on_any_number_of_threads();
}
