// Systems: those that do not get in each other's way run at the same time, the others in their order, and the world comes out the same as if
// all had run one after another. Whoever touches what they have not declared is stopped, whether or not it would have gone wrong.
#include "engine/things/systems.hpp"

#include <algorithm>
#include <atomic>
#include <barrier>
#include <print>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

struct Where { std::int64_t x = 0; };
struct Speed { std::int64_t x = 0; };
struct Hunger { std::uint32_t level = 0; };
struct Age { std::uint32_t steps = 0; };
struct TheWind {};  // something that is not in the store

void fill(Things& things, std::uint32_t count) {
    Dice dice;
    for (std::uint32_t i = 0; i < count; ++i) {
        i % 3 == 0 ? things.make(Where{dice.next(100)}, Speed{dice.next(9)}, Hunger{dice.next(50)}, Age{}) : things.make(Where{dice.next(100)}, Speed{dice.next(9)}, Age{});
    }
}

std::uint64_t sum_of(Things& things) {
    std::uint64_t sum = 0;
    const auto mix = [&](std::uint64_t value) { sum = (sum ^ value) * 0x9e3779b97f4a7c15U ^ sum >> 29; };
    things.each<const Where, const Speed, const Age>([&](Thing thing, const Where& where, const Speed& speed, const Age& age) {
        mix(number_of(thing)), mix(static_cast<std::uint64_t>(where.x)), mix(static_cast<std::uint64_t>(speed.x)), mix(age.steps);
        if (const Hunger* const hunger = things.get<const Hunger>(thing)) {
            mix(hunger->level);
        }
    });
    return sum;
}

// A small world in which everything hangs on the order: wind, movement, hunger that grows with the way, births and deaths.
Systems a_world() {
    Systems systems;
    systems.add<const Where, Speed, TheWind>("wind", [](Things& things, Jobs& jobs, float) {
        things.each<const Where, Speed>(jobs, [](const Where& where, Speed& speed) { speed.x = (speed.x * 5 + where.x) % 17 - 8; });
    });
    systems.add<Age>("age", [](Things& things, Jobs& jobs, float) { things.each<Age>(jobs, [](Age& age) { ++age.steps; }); });
    systems.add<const Speed, Where>("move", [](Things& things, Jobs& jobs, float) {
        things.each<const Speed, Where>(jobs, [](const Speed& speed, Where& where) { where.x += speed.x; });
    });
    systems.add<const Speed, Hunger>("hunger", [](Things& things, Jobs& jobs, float) {
        things.each<const Speed, Hunger>(jobs, [](const Speed& speed, Hunger& hunger) { hunger.level += static_cast<std::uint32_t>(speed.x * speed.x); });
    });
    systems.add<const Hunger, const Age>("deaths and births", [](Things& things, Jobs& jobs, float) {
        things.each<const Hunger, const Age>(jobs, [](Later& later, Thing thing, const Hunger& hunger, const Age& age) {
            if (hunger.level > 900) {
                later.remove(thing);
                later.make(Where{static_cast<std::int64_t>(thing.slot)}, Speed{3}, Hunger{age.steps}, Age{});
            }
        });
    });
    systems.add_alone("in order", [](Things& things, Jobs& jobs, float) { things.arrange<Where>(jobs, [](const Where& where) { return static_cast<std::uint64_t>(where.x + (std::int64_t{1} << 40)); }); });
    return systems;
}

void test_same_as_in_a_row() {
    CHECK(a_world().order() == "wind\nage\nmove after wind\nhunger after wind\ndeaths and births after age, hunger\nin order after move, deaths and births\n");
    std::vector<std::uint64_t> first;
    for (const unsigned threads : {1U, 2U, 5U, 16U}) {
        Jobs jobs(threads);
        Things things;
        fill(things, 9000);
        Systems systems = a_world();
        std::vector<std::uint64_t> sums;
        for (int step = 0; step < 60; ++step) {
            systems.run(things, jobs, 0.05F);
            sums.push_back(sum_of(things));
        }
        CHECK(std::ranges::adjacent_find(sums) == sums.end());
        first = first.empty() ? sums : first;
        CHECK(sums == first);
    }
}

// Two that can only end when both have begun; and three that must never be there together.
void test_beside_each_other() {
    Jobs jobs(4);
    Things things;
    fill(things, 10);
    Systems together;
    std::atomic<int> here = 0;
    const auto meet = [&here](Things&, Jobs&, float) {
        ++here;
        for (const Stopwatch since; here < 2;) {
            CHECK(since.seconds() < 60);
            std::this_thread::yield();
        }
    };
    together.add<const Where, Speed>("one", meet);
    together.add<const Where, Hunger>("two", meet);  // both read Where, which is no harm
    together.run(things, jobs, 0);
    CHECK(here == 2);

    Systems apart;
    std::atomic<int> inside = 0;
    std::vector<int> order;
    const auto alone = [&](int number) {
        return [&, number](Things&, Jobs&, float) {
            CHECK(++inside == 1);
            order.push_back(number);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            --inside;
        };
    };
    apart.add<Where>("writes", alone(1));
    apart.add<const Where, const Age>("reads", alone(2));
    apart.add<Where, Age>("writes again", alone(3));
    for (int i = 0; i < 20; ++i) {
        order.clear();
        apart.run(things, jobs, 0);
        CHECK(order == (std::vector{1, 2, 3}));
    }
}

void test_undeclared() {
    for (const unsigned threads : {1U, 4U}) {
        Jobs jobs(threads);
        Things things;
        fill(things, 5000);
        const Thing some = things.make(Where{}, Speed{}, Hunger{});
        const auto said = [&](auto work) {
            Systems systems;
            systems.add<const Where, Speed>("careless", work);
            try {
                systems.run(things, jobs, 0);
            } catch (const std::logic_error& error) {
                return std::string(error.what());
            }
            return std::string();
        };
        CHECK(said([](Things& t, Jobs& j, float) { t.each<const Where, Speed>(j, [](const Where&, Speed&) {}); }).empty());
        CHECK(said([](Things& t, Jobs&, float) { t.each<const Speed>([](const Speed&) {}); }).empty());  // who writes may read
        CHECK(said([](Things& t, Jobs& j, float) { t.each<Where>(j, [](Where&) {}); }).contains("\"careless\" writes"));
        CHECK(said([](Things& t, Jobs& j, float) { t.each<const Where, const Age>(j, [](const Where&, const Age&) {}); }).contains("not named"));
        CHECK(said([&](Things& t, Jobs&, float) { static_cast<void>(t.get<const Hunger>(some)); }).contains("not named"));
        CHECK(said([&](Things& t, Jobs&, float) { static_cast<void>(t.get<Where>(some)); }).contains("writes"));
        CHECK(said([&](Things& t, Jobs&, float) { CHECK(t.get<const Where>(some) != nullptr && t.get<Speed>(some) != nullptr); }).empty());
        CHECK(said([&](Things& t, Jobs&, float) { t.set(some, Hunger{7}); }).contains("not named"));
        CHECK(said([&](Things& t, Jobs&, float) { t.set(some, Where{7}); }).contains("writes") && things.get<Where>(some)->x == 0);
        CHECK(said([&](Things& t, Jobs&, float) { CHECK(t.set(some, Speed{7})); }).empty() && things.get<Speed>(some)->x == 7);
        // Also from the parts of a loop, on whichever thread they run.
        CHECK(said([&](Things& t, Jobs& j, float) { t.each<const Where>(j, [&](const Where&) { static_cast<void>(t.get<const Hunger>(some)); }); }).contains("not named"));
        CHECK(said([](Things& t, Jobs&, float) { t.make(Where{}); }).contains("add_alone"));
        CHECK(said([&](Things& t, Jobs&, float) { t.remove(some); }).contains("add_alone") && things.alive(some));
        static_cast<void>(things.get<Hunger>(some));  // and out here all is allowed again
    }
}

void test_errors() {
    Jobs jobs(4);
    Things things;
    fill(things, 100);
    const std::size_t before = things.size();
    Systems systems;
    int reached = 0;
    bool fails = true;
    systems.add<const Where>("makes", [](Things& t, Jobs&, float) { t.each<const Where>([](Later& later, Thing, const Where&) { later.make(Where{}); }); });
    systems.add<Speed>("fails", [&](Things&, Jobs&, float) {
        if (fails) {
            throw std::runtime_error("no wind");
        }
    });
    systems.add<const Speed>("waits for it", [&](Things&, Jobs&, float) { ++reached; });
    CHECK(throws<std::runtime_error>([&] { systems.run(things, jobs, 0); }) && reached == 0 && things.size() == before);
    fails = false;
    systems.run(things, jobs, 0);
    CHECK(reached == 1 && things.size() == 2 * before);
}

// What the declaring costs, and what running side by side saves: six systems that each do some work with a kind of data of their own.
template <int kNumber>
struct Own { float value = 1; };
template <int kNumber>
void add_own(Systems& systems) {
    systems.add<Own<kNumber>>("own", [](Things& things, Jobs&, float) {
        things.each<Own<kNumber>>([](Own<kNumber>& own) {
            for (int i = 0; i < 400; ++i) {
                own.value = own.value * 0.99F + 0.5F;
            }
        });
    });
}
void test_cost() {
    Things things;
    for (int i = 0; i < 20'000; ++i) {
        things.make(Own<0>{}, Own<1>{}, Own<2>{}, Own<3>{}, Own<4>{}, Own<5>{});
    }
    Systems systems;
    add_own<0>(systems), add_own<1>(systems), add_own<2>(systems), add_own<3>(systems), add_own<4>(systems), add_own<5>(systems);
    std::vector<double> took;
    for (const unsigned threads : {1U, 6U}) {
        Jobs jobs(threads);
        std::barrier all_here(threads);  // or a thread that comes late would begin in the middle of what is measured
        jobs.for_each(threads, [&](std::size_t) { all_here.arrive_and_wait(); });
        double least = 1e9;
        for (int i = 0; i < 20; ++i) {
            const std::vector<heap::Count> before = heap::of_all_threads();
            const Stopwatch watch;
            systems.run(things, jobs, 0);
            least = std::min(least, watch.seconds());
            const std::vector<heap::Count> after = heap::of_all_threads();
            for (std::size_t k = 0; k < before.size() && i > 2; ++k) {
                CHECK(after[k].asked - before[k].asked <= (k == 0 ? 1U : 0U));  // the list of counts itself
            }
        }
        took.push_back(least * 1000);
    }
    std::println("six systems of 20,000 things: {:.2f} ms one after another, {:.2f} ms side by side on 6 threads", took[0], took[1]);
    things.clear();
    Systems empty;
    empty.run(things, *std::make_unique<Jobs>(2), 0);
    CHECK(empty.size() == 0 && systems.size() == 6);
}

}  // namespace

int main() {
    test_same_as_in_a_row();
    test_beside_each_other();
    test_undeclared();
    test_errors();
    test_cost();
}
