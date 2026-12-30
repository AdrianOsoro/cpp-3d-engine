// Events: told in one step, read in the whole of the next one, then gone; and in the same order on any number of threads.
#include "engine/things/events.hpp"

#include <algorithm>
#include <cstdint>
#include <print>
#include <span>
#include <stdexcept>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/things/systems.hpp"

using namespace engine;

namespace {

struct Level { std::uint32_t value = 0; };
struct Seen { std::uint32_t times = 0; };
struct Rang { Thing who; std::uint32_t level = 0; };
struct Closed {};

void test_life() {
    Things things;
    const Thing bell = things.make(Level{3});
    things.tell(Rang{bell, 1});
    things.tell(Rang{bell, 2});
    CHECK(things.told<Rang>().empty());  // not in the step in which it was told
    things.next_step();
    CHECK(things.told<Rang>().size() == 2 && things.told<Rang>()[0].level == 1 && things.told<Rang>()[1].level == 2 && things.told<Rang>()[1].who == bell);
    CHECK(things.told<Closed>().empty());
    things.tell(Rang{bell, 3}), things.tell(Closed{});
    CHECK(things.told<Rang>().size() == 2);  // still the same for everybody
    things.next_step();
    CHECK(things.told<Rang>().size() == 1 && things.told<Rang>()[0].level == 3 && things.told<Closed>().size() == 1);
    things.next_step();
    CHECK(things.told<Rang>().empty() && things.told<Closed>().empty());
    things.tell(Closed{});
    things.clear();
    things.next_step();
    CHECK(things.told<Closed>().empty());

    // In a loop only through Later, and it comes in the order of the loop, between what is made and removed.
    for (std::uint32_t i = 0; i < 10; ++i) {
        things.make(Level{i});
    }
    CHECK(throws<std::logic_error>([&] { things.each<const Level>([&](const Level&) { things.tell(Closed{}); }); }));
    things.each<const Level>([](Later& later, Thing thing, const Level& level) {
        if (level.value % 2 == 0) {
            later.tell(Rang{thing, level.value});
            later.remove(thing);
            later.tell(Closed{});
        }
    });
    things.next_step();
    CHECK(things.size() == 5 && things.told<Rang>().size() == 5 && things.told<Closed>().size() == 5 && things.told<Rang>()[4].level == 8);
    CHECK(!things.alive(things.told<Rang>()[0].who));  // whoever it was may be gone; the handle says so
}

// Two systems tell, one reads, and one makes things of what it has read. The same story on any number of threads.
std::uint64_t story(unsigned threads) {
    Jobs jobs(threads);
    Things things;
    for (std::uint32_t i = 0; i < 20'000; ++i) {
        things.make(Level{i * 7919 % 1000}, Seen{});
    }
    Systems systems;
    systems.add<const Level>("ring", [](Things& all, Jobs& on, float) {
        all.each<const Level>(on, [](Later& later, Thing thing, const Level& level) {
            if (level.value % 9 == 0) {
                later.tell(Rang{thing, level.value});
            }
        });
    });
    systems.add<Level>("rise", [](Things& all, Jobs& on, float) {
        all.each<Level>(on, [](Later& later, Thing thing, Level& level) {
            if (++level.value % 50 == 0) {
                later.tell(Rang{thing, level.value + 1'000'000});
            }
        });
    });
    systems.add<Seen>("listen", [](Things& all, Jobs&, float) {
        for (const Rang& rang : all.told<Rang>()) {
            all.get<Seen>(rang.who)->times += rang.level % 5;
        }
    });
    std::uint64_t sum = 0;
    const auto mix = [&](std::uint64_t value) { sum = (sum ^ value) * 0x9e3779b97f4a7c15U ^ sum >> 29; };
    for (int step = 0; step < 20; ++step) {
        things.next_step();
        systems.run(things, jobs, 1.0F / 60);
        for (const Rang& rang : things.told<Rang>()) {
            mix(number_of(rang.who)), mix(rang.level);
        }
    }
    CHECK(things.told<Rang>().size() > 2000);
    things.each<const Seen>([&](const Seen& seen) { mix(seen.times); });
    return sum;
}
void test_order() {
    const std::uint64_t one = story(1);
    CHECK(story(2) == one && story(6) == one && story(6) == one);
}

void test_cost() {
    Events events;
    const auto step = [&] {
        for (std::uint32_t i = 0; i < 100'000; ++i) {
            events.tell(Rang{{i, 0}, i});
        }
        events.next_step();
    };
    step(), step(), step();
    const heap::Count before = heap::of_this_thread();
    Stopwatch watch;
    step();
    const double seconds = watch.seconds();
    std::uint64_t sum = 0;
    for (const Rang& rang : events.told<Rang>()) {
        sum += rang.level;
    }
    CHECK(sum == 99'999ULL * 50'000 && heap::of_this_thread().asked == before.asked);
    std::println("telling an event takes {:.1f} ns, and no memory once there have been as many", seconds * 1e9 / 100'000);
}

}  // namespace

int main() {
    test_life();
    test_order();
    test_cost();
}
