// The store of things against a slow simple one (a map of plain structs), changes inside loops, the same result on any
// number of threads, and who is near against asking everybody.
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <print>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include "engine/base/fixed_steps.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/near.hpp"
#include "engine/things/things.hpp"

using namespace engine;

namespace {

struct Speed {
    float x = 0, z = 0;
};
struct Name {
    std::uint32_t number = 0;
};
struct Weight {
    double kilos = 0;
    char odd_size[5]{};
};
struct Asleep {};  // a mark without data
struct alignas(32) Wide {
    float values[8]{};
};

void test_basics() {
    Things things;
    CHECK(things.size() == 0 && !things.alive(Thing{}) && things.get<Name>(Thing{}) == nullptr && !things.remove(Thing{}));
    const Thing a = things.make(Name{1}, Speed{1, 2}), b = things.make(Speed{3, 4}, Name{2}), c = things.make(Name{3}, Asleep{}, Wide{{7}});
    const std::size_t both = things.count<Name, Speed>();
    CHECK(things.size() == 3 && things.count<Name>() == 3 && both == 2 && things.count<Asleep>() == 1 && things.count<Weight>() == 0);
    CHECK(things.get<Name>(b)->number == 2 && things.get<Speed>(b)->z == 4 && things.get<Speed>(c) == nullptr && things.get<const Wide>(c)->values[0] == 7);
    CHECK(reinterpret_cast<std::uintptr_t>(things.get<Wide>(c)) % 32 == 0);

    CHECK(things.remove(a) && !things.remove(a) && !things.alive(a) && things.get<Name>(a) == nullptr && !things.set(a, Name{9}));
    CHECK(things.get<Name>(b)->number == 2);  // moved into the gap
    const Thing d = things.make(Name{4}, Speed{});
    CHECK(d.slot == a.slot && d != a && !things.alive(a) && things.get<Name>(a) == nullptr && things.get<Name>(d)->number == 4);

    const Weight heavy{70, "abcd"};
    CHECK(things.set(b, heavy) && things.get<Weight>(b)->odd_size[3] == 'd' && things.get<Speed>(b)->x == 3 && things.get<Name>(b)->number == 2);
    CHECK(things.set(b, *things.get<Weight>(b)) && things.get<Weight>(b)->kilos == 70);
    CHECK(things.take_away<Speed>(b) && !things.take_away<Speed>(b) && things.get<Speed>(b) == nullptr && things.get<Weight>(b)->kilos == 70);
    CHECK(throws<std::logic_error>([&] { things.make(Name{1}, Name{2}); }) && things.size() == 3);
    const Thing lone = things.make(Name{5});
    CHECK(throws<std::logic_error>([&] { things.take_away<Name>(lone); }) && things.alive(lone));

    things.clear();
    CHECK(things.size() == 0 && !things.alive(b) && !things.alive(c) && !things.alive(d) && things.count<Name>() == 0);
    const Thing e = things.make(Name{6});
    CHECK(things.alive(e) && e != b && e != c && e != d && e != lone);

    // Data taken from the store itself, while its arrays have to grow.
    for (std::uint32_t i = 0; i < 5000; ++i) {
        things.make(*things.get<Name>(e));
    }
    std::size_t sixes = 0;
    things.each<const Name>([&](const Name& name) { sixes += name.number == 6 ? 1 : 0; });
    CHECK(sixes == 5001);
}

// What the store should hold, kept in the plainest way.
struct Plain {
    Thing thing;
    std::optional<Speed> speed;
    std::optional<Weight> weight;
    bool asleep = false;
};

void compare(Things& things, const std::map<std::uint32_t, Plain>& plain) {
    CHECK(things.size() == plain.size() && things.count<Name>() == plain.size());
    std::size_t seen = 0, with_speed = 0, should = 0;
    things.each<const Name>([&](Thing thing, const Name& name) {
        const auto found = plain.find(name.number);
        CHECK(found != plain.end() && found->second.thing == thing && things.alive(thing));
        ++seen;
    });
    CHECK(seen == plain.size());
    things.each<const Speed, const Name>([&](const Speed& speed, const Name& name) {
        const Plain& p = plain.at(name.number);
        CHECK(p.speed && p.speed->x == speed.x && p.speed->z == speed.z);
        ++with_speed;
    });
    for (const auto& [name, p] : plain) {
        CHECK(things.get<Name>(p.thing)->number == name);
        CHECK((things.get<Speed>(p.thing) != nullptr) == p.speed.has_value() && (things.get<Asleep>(p.thing) != nullptr) == p.asleep);
        const Weight* const weight = things.get<Weight>(p.thing);
        CHECK((weight != nullptr) == p.weight.has_value() && (weight == nullptr || (weight->kilos == p.weight->kilos && weight->odd_size[4] == p.weight->odd_size[4])));
        should += p.speed ? 1 : 0;
    }
    CHECK(with_speed == should);
}

void test_against_plain() {
    Dice dice;
    Things things;
    std::map<std::uint32_t, Plain> plain;
    std::vector<Thing> gone;
    for (std::uint32_t round = 0; round < 20000; ++round) {
        const std::uint32_t what = dice.next(10);
        if (plain.empty() || what < 3) {
            Plain p;
            if (dice.next(2) == 0) {
                p.speed = Speed{static_cast<float>(dice.next(100)), 1};
                p.thing = things.make(Name{round}, *p.speed);
            } else {
                p.asleep = true;
                p.thing = things.make(Asleep{}, Name{round});
            }
            plain.emplace(round, p);
        } else {
            auto at = plain.lower_bound(dice.next(round));
            at = at == plain.end() ? plain.begin() : at;
            Plain& p = at->second;
            if (what < 5) {
                CHECK(things.remove(p.thing));
                gone.push_back(p.thing);
                plain.erase(at);
            } else if (what == 5) {
                p.speed = Speed{static_cast<float>(round), 2};
                CHECK(things.set(p.thing, *p.speed));
            } else if (what == 6) {
                CHECK(things.take_away<Speed>(p.thing) == p.speed.has_value());
                p.speed.reset();
            } else if (what == 7) {
                p.weight = Weight{static_cast<double>(round), {1, 2, 3, 4, static_cast<char>(round & 63)}};
                CHECK(things.set(p.thing, *p.weight));
            } else if (what == 8) {
                CHECK(things.take_away<Weight>(p.thing) == p.weight.has_value());
                p.weight.reset();
            } else {
                CHECK(things.take_away<Asleep>(p.thing) == p.asleep);
                p.asleep = false;
            }
        }
        if (round % 500 == 0) {
            compare(things, plain);
        }
    }
    compare(things, plain);
    CHECK(gone.size() > 2000);
    for (const Thing thing : gone) {
        CHECK(!things.alive(thing));
    }
}

void test_changes_in_loops() {
    Jobs jobs(4);
    Things things;
    for (std::uint32_t i = 0; i < 10000; ++i) {
        things.make(Name{i});
    }
    CHECK(throws<std::logic_error>([&] { things.each<Name>([&](Thing thing, Name&) { things.remove(thing); }); }));
    CHECK(throws<std::logic_error>([&] { things.each<Name>(jobs, [&](Name& name) { things.make(name); }); }));
    CHECK(throws<std::logic_error>([&] { things.each<Name>([&](Thing thing, Name&) { things.set(thing, Speed{}); }); }));
    CHECK(things.size() == 10000);
    things.each<Name>([&](Thing thing, Name&) { CHECK(things.set(thing, Name{things.get<Name>(thing)->number})); });  // changes no table

    // Every third goes, twice even, and leaves two children; every fifth gets a speed, also if it has just gone.
    things.each<const Name>(jobs, [](Later& later, Thing thing, const Name& name) {
        if (name.number % 3 == 0) {
            later.remove(thing);
            later.remove(thing);
            later.make(Name{name.number + 100000}, Asleep{});
            later.make(Asleep{}, Name{name.number + 200000});
        }
        if (name.number % 5 == 0) {
            later.set(thing, Speed{static_cast<float>(name.number), 0});
            later.set(thing, Asleep{});
            later.take_away<Asleep>(thing);
        }
    });
    CHECK(things.size() == 10000 - 3334 + 2 * 3334 && things.count<Asleep>() == 2 * 3334);
    std::set<std::uint32_t> names;
    things.each<const Name>([&](const Name& name) { CHECK(names.insert(name.number).second && (name.number >= 100000 || name.number % 3 != 0)); });
    std::size_t speeds = 0;
    things.each<const Name, const Speed>([&](const Name& name, const Speed& speed) {
        CHECK(name.number % 5 == 0 && name.number % 3 != 0 && speed.x == static_cast<float>(name.number));
        ++speeds;
    });
    CHECK(speeds == 2000 - 667);
    // An error in the work comes through, its changes are dropped, and the store goes on working.
    const std::size_t before = things.size();
    CHECK(throws<std::runtime_error>([&] {
        things.each<const Name>(jobs, [](Later& later, Thing thing, const Name& name) {
            later.remove(thing);
            if (name.number == 7) {
                throw std::runtime_error("seven");
            }
        });
    }));
    CHECK(things.size() == before);
    things.make(Name{1});
}

// What used to be lost without a word: changes for things that are gone by then, and a store that is full.
void test_what_is_lost() {
    Things things(3);
    const Thing a = things.make(Name{1}), b = things.make(Name{2});
    Later later;
    later.set(a, Name{5}), later.set(a, Asleep{}), later.take_away<Asleep>(a), later.take_away<Speed>(a), later.remove(b);
    things.carry_out(later);
    CHECK(things.came_too_late() == 0 && things.get<Name>(a)->number == 5 && !things.alive(b));  // not to have what is taken away is no mistake of this kind
    later.clear();
    later.remove(b), later.set(b, Name{7}), later.set(a, Name{6}), later.take_away<Name>(b), later.set(Thing{}, Name{8});
    things.carry_out(later);
    CHECK(things.came_too_late() == 4 && things.get<Name>(a)->number == 6 && things.size() == 1);

    // Full: nothing is made, all there is stays, and there is room again as soon as something goes.
    const Thing c = things.make(Name{3}), d = things.make(Name{4}, Asleep{});
    later.clear();
    later.make(Name{9});
    CHECK(throws<std::length_error>([&] { things.make(Name{9}); }) && throws<std::length_error>([&] { things.make(Weight{}); }) && throws<std::length_error>([&] { things.carry_out(later); }));
    CHECK(things.size() == 3 && things.count<Name>() == 3 && things.count<Weight>() == 0 && things.get<Name>(c)->number == 3 && things.get<Name>(d)->number == 4);
    CHECK(things.remove(c) && things.alive(things.make(Name{9})) && things.size() == 3);
}

// A small world where things are born, die, meet and change, as a list of numbers to compare.
std::vector<std::uint64_t> play(unsigned threads) {
    Jobs jobs(threads);
    Things things;
    NearGrid near(4);
    Dice dice;
    for (std::uint32_t i = 0; i < 9000; ++i) {
        const auto somewhere = [&] { return posed({dice.next(400) * 0.5, 0, dice.next(400) * 0.5 - 100}, 0, 0); };
        things.make(somewhere(), Name{i}, Before{});
        if (i % 3 == 0) {
            things.make(somewhere(), Name{i}, Speed{0.3F, -0.1F});
        }
    }
    for (int step = 0; step < 12; ++step) {
        remember(things, jobs);
        near.rebuild(things, jobs);
        things.each<Pose, Name>(jobs, [&](Later& later, Thing self, Pose& pose, Name& name) {
            double sum = 0;
            int close = 0;
            near.each_within(pose.at, 3, [&](const NearGrid::Entry& other, double) {
                sum += other.at.x * 0.001;  // the order of adding shows in the last digits
                close += other.thing == self ? 0 : 1;
            });
            pose.at.x += sum;
            pose.turn = turn_about({0, 1, 0}, static_cast<float>(sum)) * pose.turn;
            name.number = name.number * 31 + static_cast<std::uint32_t>(close);
            if (close > 9) {
                later.remove(self);
            } else if (close == 0) {
                later.make(posed(pose.at, 1, 0), Name{name.number + 1});
            } else if (close == 3) {
                later.set(self, Speed{1, 1});
            } else if (close == 5) {
                later.take_away<Speed>(self);
            }
        });
        things.each<const Speed, Pose>(jobs, [](const Speed& speed, Pose& pose) { pose.at.z += static_cast<double>(speed.z); });
    }
    std::vector<std::uint64_t> out;
    things.each<const Pose, const Name>([&](Thing thing, const Pose& pose, const Name& name) {
        out.push_back(static_cast<std::uint64_t>(thing.slot) << 32 | thing.round);
        out.push_back(std::bit_cast<std::uint64_t>(pose.at.x));
        out.push_back(std::bit_cast<std::uint64_t>(pose.at.z));
        out.push_back(name.number);
    });
    return out;
}

// Another order in the loops, and nothing else: every handle still leads to its own data, of every kind and in every table.
void test_arrange() {
    Dice dice;
    Things things;
    std::map<std::uint32_t, std::pair<Thing, std::uint32_t>> all;  // by name: who, and the order in which they were made
    for (std::uint32_t i = 0; i < 5000; ++i) {
        const std::uint32_t name = dice.next(1'000'000);
        if (!all.contains(name)) {
            const Thing thing = i % 3 == 0 ? things.make(Name{name}, Weight{static_cast<double>(name), "abc"}, Wide{{static_cast<float>(name)}}) : things.make(Name{name}, Speed{static_cast<float>(name), 1});
            all[name] = {thing, i};
        }
    }
    const Thing other = things.make(Speed{5, 5});  // has no name, so nobody asks where it lies
    const auto check = [&](auto key) {
        for (const auto& [name, who] : all) {
            CHECK(things.get<Name>(who.first)->number == name);
            CHECK(who.second % 3 == 0 ? things.get<Weight>(who.first)->kilos == name && things.get<Wide>(who.first)->values[0] == static_cast<float>(name) : things.get<Speed>(who.first)->x == static_cast<float>(name));
        }
        CHECK(things.get<Speed>(other)->x == 5);
        std::array<std::vector<std::pair<std::uint32_t, std::uint32_t>>, 2> seen;  // key and age, for each table
        things.each<const Name>([&](Thing thing, const Name& name) { seen[things.get<Weight>(thing) != nullptr ? 0 : 1].push_back({key(name), all.at(name.number).second}); });
        CHECK(seen[0].size() + seen[1].size() == all.size() && std::ranges::is_sorted(seen[0]) && std::ranges::is_sorted(seen[1]));
    };
    const auto tens = [](const Name& name) { return name.number / 100'000; };
    things.arrange<Name>(tens);
    check(tens);  // equals stay in the order in which they came
    for (auto entry = all.begin(); entry != all.end();) {
        if (entry->first % 2 == 0) {
            CHECK(things.remove(entry->second.first));
            entry = all.erase(entry);
        } else {
            ++entry;
        }
    }
    const auto down = [](const Name& name) { return 1'000'000 - name.number; };
    things.arrange<Name>(down);
    check(down);
    CHECK(throws<std::logic_error>([&] { things.each<const Name>([&](const Name&) { things.arrange<Name>(tens); }); }));
}

// The same order on any number of threads, and the one that a plain sort finds: with many equals, with none, and around the sizes
// where one block or one run ends.
void test_arrange_threads() {
    constexpr std::uint32_t kBlock = things_detail::kRowsInAJob;
    for (const std::uint32_t count : {0U, 1U, 2U, kBlock - 1, kBlock, kBlock + 1, 2 * kBlock, 2 * kBlock + 1, 3 * kBlock, 4 * kBlock + 7, 5 * kBlock - 1, 9 * kBlock + 1, 50'000U}) {
        for (const std::uint32_t different : {1U, 7U, 1000U, 0xffffffffU}) {
            for (const unsigned threads : {0U, 1U, 4U, 16U}) {  // 0: without Jobs
                Jobs jobs(std::max(1U, threads));
                Dice dice;
                Things things;
                std::vector<std::pair<std::uint32_t, std::uint32_t>> right;  // key and age
                for (std::uint32_t i = 0; i < count; ++i) {
                    const std::uint32_t key = dice.next(different);
                    things.make(Name{key}, Speed{static_cast<float>(i), 1});
                    right.emplace_back(key, i);
                }
                for (int again = 0; again < 2; ++again) {  // the second time backwards, with the memory of the first
                    const auto key = [&](const Name& name) { return again == 0 ? name.number : 0xffffffff - name.number; };
                    if (threads == 0) {
                        things.arrange<Name>(key);
                    } else {
                        things.arrange<Name>(jobs, key);
                    }
                    if (again == 0) {
                        std::ranges::sort(right);
                    } else {
                        std::ranges::stable_sort(right, std::greater(), [](const auto& entry) { return entry.first; });
                    }
                    std::size_t row = 0;
                    things.each<const Name, const Speed>([&](Thing thing, const Name& name, const Speed& speed) {
                        CHECK(row < right.size() && name.number == right[row].first && speed.x == static_cast<float>(right[row].second));
                        CHECK(thing.slot == right[row].second && things.get<const Name>(thing) == &name);
                        ++row;
                    });
                    CHECK(row == count);
                }
            }
        }
    }
}

// It comes again and again in a game. The first time may ask for memory; after that nobody does, neither this thread nor the others.
void test_arrange_without_the_heap() {
    constexpr std::uint32_t kCount = 4 * things_detail::kRowsInAJob + 7;  // so many that sorted blocks are merged
    for (const unsigned threads : {1U, 4U, 16U}) {
        Jobs jobs(threads);
        // Each thread works once before anything is counted: the profiler gives it a ring the first time.
        std::atomic<unsigned> here = 0;
        jobs.for_each(threads, [&](std::size_t) {
            ++here;
            while (here < threads) {
                std::this_thread::yield();
            }
        });
        Dice dice;
        Things things;
        for (std::uint32_t i = 0; i < kCount; ++i) {
            things.make(Name{dice.next(1000)}, Speed{});
        }
        for (int turn = 0; turn < 4; ++turn) {
            things.each<Name>([&](Name& name) { name.number = dice.next(1000); });
            const std::vector<heap::Count> before = heap::of_all_threads();
            heap::Meter meter;
            things.arrange<Name>(jobs, [](const Name& name) { return name.number; });
            const std::uint64_t asked = meter.next_frame().asked;
            const std::vector<heap::Count> after = heap::of_all_threads();
            std::size_t askers = after.size() - before.size();
            for (std::size_t i = 0; i < before.size(); ++i) {
                askers += after[i].asked != before[i].asked ? 1 : 0;
            }
            CHECK(turn == 0 ? asked > 0 : asked == 0 && askers <= 1);  // the one is this thread, for the list of counts itself
        }
    }
}

void test_threads() {
    const std::vector<std::uint64_t> one = play(1);
    CHECK(one.size() > 1000);
    for (const unsigned threads : {2U, 3U, 16U}) {
        CHECK(play(threads) == one);
    }
}

void test_near() {
    Jobs jobs(3);
    Dice dice;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (const std::size_t count : {std::size_t{0}, std::size_t{1}, std::size_t{100}, std::size_t{6000}}) {
        for (const double far : {0.0, 2.9e8}) {
            std::vector<NearGrid::Entry> all;
            for (std::uint32_t i = 0; i < count; ++i) {
                const double wide = i % 7 == 0 ? 3000 : 150;  // also some that come round to the same squares
                const auto somewhere = [&] { return (dice.next(1 << 20) / double(1 << 20) - 0.5) * wide; };
                all.push_back({{far + somewhere(), somewhere() * 0.2, somewhere() - far}, {i, 0}});
            }
            if (count > 100) {
                all[3].at.x = nan;
                all[4].at.z = 1e300;
                all[5].at = {far + 8, 0, -far};  // exactly on the border of a square
            }
            for (const double square : {8.0, 1.5}) {
                NearGrid grid(square);
                grid.rebuild(all, jobs);
                CHECK(grid.size() == count);
                for (int question = 0; question < 60; ++question) {
                    const std::array<double, 7> radii{0, 0.5, 3, 8, 40, 700, 1e7};
                    const double r = radii[dice.next(7)];
                    const Place middle = question % 3 == 0 && count > 0 ? all[dice.next(static_cast<std::uint32_t>(count))].at
                                                                       : Place{far + dice.next(200) - 100.0, 0, dice.next(200) - 100.0 - far};
                    std::vector<std::uint32_t> simple, quick;
                    for (const auto& entry : all) {
                        const double x = entry.at.x - middle.x, y = entry.at.y - middle.y, z = entry.at.z - middle.z;
                        if (x * x + y * y + z * z <= r * r && std::abs(middle.z) < 1e12) {
                            simple.push_back(entry.thing.slot);
                        }
                    }
                    grid.each_within(middle, r, [&](const NearGrid::Entry& entry, double) { quick.push_back(entry.thing.slot); });
                    std::ranges::sort(quick);
                    CHECK(quick == simple);  // each once, none missing
                }
                const auto never = [](const NearGrid::Entry&, double) { CHECK(false); };
                grid.each_within({nan, 0, 0}, 5, never);
                grid.each_within({0, 0, 0}, nan, never);
                grid.each_within({0, 0, 0}, -1, never);
            }
        }
    }
    NearGrid grid;
    const std::vector<NearGrid::Entry> three{{{0, 0, 0}, {0, 0}}, {{5, 0, 0}, {1, 0}}, {{-20, 0, 0}, {2, 0}}};
    grid.rebuild(three, jobs);
    CHECK(grid.nearest({1, 0, 0}, 50, [](Thing thing) { return thing.slot != 0; }).slot == 1);
    CHECK(grid.nearest({-1, 0, 0}, 50, [](Thing thing) { return thing.slot > 1; }).slot == 2);
    CHECK(grid.nearest({1, 0, 0}, 2, [](Thing thing) { return thing.slot != 0; }) == Thing{});
}

void test_motion() {
    const Pose from = posed({100, 0, 0}, 3.0F, 0), to = posed({102, 1, -4}, -3.0F, 0.2F);
    const Pose half = between(from, to, 0.5F);
    CHECK(half.at.x == 101 && half.at.y == 0.5 && half.at.z == -2);
    const Pose level = between(from, posed({}, -3.0F), 0.5F);
    CHECK(std::abs(std::abs(compass(level)) - std::numbers::pi_v<float>) < 1e-5F);  // over the south, not all the way round
    // Turned and tilted at once, it goes about one axis: halfway it is as far from both ends, and together that is the whole way.
    const auto apart = [](const Pose& a, const Pose& b) { return 2 * std::acos(std::min(1.0F, std::abs(dot(a.turn, b.turn)))); };
    CHECK(std::abs(apart(from, half) - apart(half, to)) < 1e-3F && std::abs(apart(from, half) * 2 - apart(from, to)) < 1e-3F);
    CHECK(std::abs(std::asin(ahead(half).y) - 0.1F) < 1e-3F);
    for (const float turn : {-3.0F, -1.0F, 0.0F, 2.5F}) {
        CHECK(std::abs(compass(posed({}, turn, 0.4F)) - turn) < 1e-5F);
    }
    const Vec3 north = ahead(Pose{}), east = ahead(posed({}, std::numbers::pi_v<float> / 2, 0));
    CHECK(north.z == -1 && std::abs(east.x - 1) < 1e-6F && std::abs(east.z) < 1e-6F);

    Jobs jobs(2);
    Things things;
    const Thing thing = things.make(from, Before{}, Drives{{1, 2, 3, 4}});
    remember(things, jobs);
    things.set(thing, to);
    CHECK(things.get<Before>(thing)->pose.at.x == 100 && things.get<Before>(thing)->drives.value[3] == 4);

    FixedSteps clock(0.05, 5);
    int steps = 0;
    for (int frame = 0; frame < 700; ++frame) {
        steps += clock.add(0.007);  // 4.9 seconds
        CHECK(clock.share() >= 0 && clock.share() <= 1);
    }
    CHECK(steps == 97 || steps == 98);
    CHECK(clock.dropped() == 0 && clock.add(1000) == 5 && clock.dropped() > 999 && clock.add(0) <= 1 && clock.add(-3) == 0);
}

// A store that takes the place of another: what named something in the old one names nothing in the new one.
void test_instead_of() {
    Things old(5);
    const Thing first = old.make(1.0F), again = [&] {
        old.remove(first);
        return old.make(2.0F);
    }();
    const auto fresh = Things::instead_of(old);
    const Thing now = fresh->make(3.0F), other = fresh->make(4.0F);
    CHECK(now.slot == again.slot && !fresh->alive(first) && !fresh->alive(again) && fresh->alive(now) && !old.alive(now) && !old.alive(other));
    const auto third = Things::instead_of(*fresh);
    CHECK(third->size() == 0 && !third->alive(other) && !third->alive(Thing{}));
    for (int i = 0; i < 5; ++i) {
        CHECK(!fresh->alive(third->make(5.0F)));
    }
    CHECK(throws<std::length_error>([&] { third->make(6.0F); }));
}

}  // namespace

int main() {
    test_basics();
    test_instead_of();
    test_against_plain();
    test_changes_in_loops();
    test_what_is_lost();
    test_arrange();
    test_arrange_threads();
    test_arrange_without_the_heap();
    test_threads();
    test_near();
    test_motion();
    std::println("things: all good");
}
