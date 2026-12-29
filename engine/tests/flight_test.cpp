// Room (places given out and taken back), looking round, flying, and letters.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>
#include <vector>

#include "engine/base/room.hpp"
#include "engine/draw/letters.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/flight.hpp"

using namespace engine;

namespace {

void test_room() {
    CHECK(!Room(0).take(1));
    Room whole(10);
    CHECK(!whole.take(0) && !whole.take(11) && whole.take(10) == 0U && !whole.take(1) && whole.longest_gap() == 0);
    whole.give_back(0, 10);
    CHECK(whole.used() == 0 && whole.longest_gap() == 10 && whole.gaps() == 1);

    Room small(100);
    const auto a = small.take(10), b = small.take(20), c = small.take(5);
    CHECK(a && b && c && small.used() == 35);
    small.give_back(*b, 20);
    CHECK(small.take(18) == *b);  // the gap that fits best, not the long one behind

    // Against a plain list that notes for each place who has it.
    constexpr std::uint32_t kSize = 500;
    Room room(kSize);
    std::vector<int> owner(kSize, -1);
    struct Taken {
        std::uint32_t from, count;
        int who;
    };
    std::vector<Taken> taken;
    Dice dice;
    for (int round = 0; round < 20000; ++round) {
        if (dice.next(2) == 0 || taken.empty()) {
            const auto count = 1 + dice.next(40);
            std::uint32_t longest = 0, run = 0;
            for (const int who : owner) {
                run = who < 0 ? run + 1 : 0;
                longest = std::max(longest, run);
            }
            CHECK(room.longest_gap() == longest);
            const auto from = room.take(count);
            CHECK(from.has_value() == (count <= longest));
            if (from) {
                for (std::uint32_t i = *from; i < *from + count; ++i) {
                    CHECK(owner.at(i) == -1);
                    owner[i] = round;
                }
                taken.push_back({*from, count, round});
            }
        } else {
            const auto which = static_cast<std::ptrdiff_t>(dice.next(static_cast<std::uint32_t>(taken.size())));
            const Taken gone = taken[static_cast<std::size_t>(which)];
            taken.erase(taken.begin() + which);
            room.give_back(gone.from, gone.count);
            std::fill_n(owner.begin() + gone.from, gone.count, -1);
        }
        CHECK(room.used() == static_cast<std::uint32_t>(std::ranges::count_if(owner, [](int who) { return who >= 0; })));
    }
    for (const Taken& one : taken) {
        room.give_back(one.from, one.count);
    }
    CHECK(room.used() == 0 && room.gaps() == 1 && room.longest_gap() == kSize);
}

bool close(double a, double b, double by = 1e-5) { return std::abs(a - b) < by; }

void test_gaze() {
    constexpr double kQuarter = std::numbers::pi / 2;
    const Gaze north{}, east{kQuarter, 0};
    const Camera n = north.camera({}, 90, 200, 100), e = east.camera({}, 90, 200, 100);
    CHECK(close(n.forward.z, -1) && close(n.right.x, 1) && close(n.up.y, 1));
    CHECK(close(e.forward.x, 1) && close(e.right.z, 1) && close(e.up.y, 1));
    CHECK(close(n.half_width, 1) && close(n.half_height, 0.5));
    // The same camera as looking from one place to another.
    const Place from{100, 50, -200}, to{160, 20, -150};
    const Camera a = Gaze::towards(from, to).camera(from, 70, 320, 200), b = Camera::looking(from, to, 70, 320, 200);
    for (const auto part : {&Camera::forward, &Camera::right, &Camera::up}) {
        const Vec3 gap = a.*part - b.*part;
        CHECK(dot(gap, gap) < 1e-9F);
    }
    // Never over the top, and round and round without the numbers growing.
    Gaze gaze{};
    Actions actions;
    actions.turn_up = 0.5F;
    actions.turn_right = 1;
    for (int i = 0; i < 1000; ++i) {
        gaze.turn(actions);
        const Camera c = gaze.camera({}, 90, 100, 100);
        CHECK(std::abs(gaze.yaw) < 3.2 && gaze.pitch < kQuarter && c.up.y > 0);
        CHECK(close(dot(c.forward, c.right), 0) && close(dot(c.forward, c.up), 0) && close(dot(c.forward, c.forward), 1));
    }
}

void test_flight() {
    Actions actions;
    actions.forward = 1;
    actions.held[static_cast<std::size_t>(Action::jump)] = true;
    const auto after = [&](int frames, double seconds) {
        Flight flight{.eye = {200000, 10, -200000}, .gaze = {0.7, 0.2}};
        for (int i = 0; i < frames; ++i) {
            flight.step(actions, seconds / frames);
        }
        return flight;
    };
    const Flight slow = after(20, 2), quick = after(2000, 2);
    CHECK(close(slow.eye.x, quick.eye.x, 1e-3) && close(slow.eye.y, quick.eye.y, 1e-3) && close(slow.eye.z, quick.eye.z, 1e-3));
    CHECK(slow.eye.x > 200010 && slow.eye.y > 30 && slow.eye.z < -200010);
    Flight resting = quick;
    for (int i = 0; i < 200; ++i) {
        resting.step({}, 0.01);
    }
    CHECK(dot(resting.velocity, resting.velocity) < 1e-6F);
    resting.step({}, 0);
    const double walked = after(10, 1).eye.y - 10;
    actions.held[static_cast<std::size_t>(Action::sprint)] = true;
    CHECK(close(after(10, 1).eye.y - 10, 5 * walked, 1e-3));
}

void test_letters() {
    const Lettering one = letter("I"), two = letter("I\nHello"), odd = letter("\x80"), question = letter("?");
    CHECK(one.rgba.size() == static_cast<std::size_t>(one.width * one.height * 4));
    CHECK(two.height > one.height && two.width > one.width);
    CHECK(odd.rgba == question.rgba && one.rgba != question.rgba);
    CHECK(std::ranges::count(one.rgba, 240) == 3 * 11);  // the letter I: seven points and two bars
}

}  // namespace

int main() {
    test_room();
    test_gaze();
    test_flight();
    test_letters();
    std::println("room, gaze, flight and letters are right");
}
