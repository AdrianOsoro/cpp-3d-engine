// Jobs that wait for others: each begins only when all it waits for is done, whoever waits works meanwhile, and errors arrive. What the jobs
// share here are plain numbers wherever that is allowed: with the preset "threads", ThreadSanitizer sees whether the counters alone order them.
// for_each by itself is tested in base_test.
#include "engine/base/jobs.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <memory>
#include <print>
#include <set>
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

constexpr std::array kThreads{1U, 2U, 4U, 16U};

// Each job adds up what those before it have found. Any that began too early would find a zero.
void test_any_order() {
    constexpr std::size_t kJobs = 400;
    struct Node {
        std::array<std::size_t, 3> before{};
        std::size_t count = 0;
    };
    Dice dice;
    for (int round = 0; round < 20; ++round) {
        std::vector<Node> nodes(kJobs);
        std::vector<std::uint64_t> expected(kJobs);
        for (std::size_t i = 0; i < kJobs; ++i) {
            nodes[i].count = std::min<std::size_t>(i, dice.next(4));
            expected[i] = i + 1;
            for (std::size_t k = 0; k < nodes[i].count; ++k) {
                nodes[i].before[k] = dice.next(static_cast<std::uint32_t>(i));  // the same one twice does no harm
                expected[i] += expected[nodes[i].before[k]] % 1'000'003;
            }
        }
        for (const unsigned threads : kThreads) {
            Jobs jobs(threads);
            std::vector<std::uint64_t> found(kJobs, 0);
            const auto counters = std::make_unique<JobCounter[]>(kJobs);
            for (std::size_t i = 0; i < kJobs; ++i) {
                std::array<JobCounter*, 3> first{};
                std::ranges::transform(nodes[i].before, first.begin(), [&](std::size_t before) { return &counters[before]; });
                jobs.run_after(std::span(first).first(nodes[i].count), [&nodes, &found, i] {
                    found[i] = i + 1;
                    for (std::size_t k = 0; k < nodes[i].count; ++k) {
                        found[i] += found[nodes[i].before[k]] % 1'000'003;
                    }
                }, &counters[i]);
            }
            for (std::size_t i = kJobs; i-- > 0;) {
                jobs.wait(counters[i]);
                CHECK(counters[i].done());
            }
            CHECK(found == expected);
        }
    }
}

// As the objectives have it: land is made, then lit, then becomes meshes, many at each stage.
void test_stages() {
    for (const unsigned threads : kThreads) {
        Jobs jobs(threads);
        for (int round = 0; round < 50; ++round) {
            std::array<int, 40> cells{}, meshes{};
            int light = 0;
            JobCounter generated, lit, meshed;
            for (std::size_t i = 0; i < cells.size(); ++i) {
                jobs.run([&cells, i] { cells[i] = static_cast<int>(i); }, &generated);
            }
            jobs.run_after(generated, [&] { light = *std::ranges::max_element(cells); }, &lit);
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                jobs.run_after(lit, [&, i] { meshes[i] = cells[i] + light; }, &meshed);
            }
            jobs.wait(meshed);
            CHECK(generated.done() && lit.done() && light == 39);
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                CHECK(meshes[i] == static_cast<int>(i) + 39);
            }
        }
    }
}

int count_leaves(Jobs& jobs, int deep) {
    if (deep == 0) {
        return 1;
    }
    std::array<int, 2> found{};
    JobCounter both;
    for (int& one : found) {
        jobs.run([&jobs, &one, deep] { one = count_leaves(jobs, deep - 1); }, &both);
    }
    jobs.wait(both);
    return found[0] + found[1];
}

// Far more jobs wait than there are threads. If waiting meant doing nothing, all would soon stand still.
void test_waiting_jobs_work() {
    for (const unsigned threads : kThreads) {
        Jobs jobs(threads);
        CHECK(count_leaves(jobs, 12) == 4096);
        // Many side by side, each with one of its own: they must not pile up on one stack.
        constexpr std::size_t kParents = 20'000;
        std::vector<int> done(kParents, 0);
        JobCounter all;
        for (int& one : done) {
            jobs.run([&jobs, &one] {
                JobCounter child;
                jobs.run([&one] { one = 1; }, &child);
                jobs.wait(child);
                one += 1;
            }, &all);
        }
        jobs.wait(all);
        CHECK(std::ranges::count(done, 2) == static_cast<std::ptrdiff_t>(kParents));
    }
}

void test_errors() {
    for (const unsigned threads : kThreads) {
        Jobs jobs(threads);
        for (int round = 0; round < 20; ++round) {
            std::atomic<int> begun = 0;
            JobCounter first, after, last, other;
            for (int i = 0; i < 20; ++i) {
                jobs.run([&begun, i] {
                    ++begun;
                    if (i % 7 == 3) {
                        throw std::runtime_error("job " + std::to_string(i));
                    }
                }, &first);
            }
            jobs.run_after(first, [&begun] { begun += 1000; }, &after);
            jobs.run_after(after, [&begun] { begun += 1000; }, &last);
            jobs.run([&begun] { ++begun; }, &other);
            const auto said = [&](JobCounter& counter) {
                try {
                    jobs.wait(counter);
                } catch (const std::runtime_error& error) {
                    return std::string(error.what());
                }
                return std::string();
            };
            // The rest of the group is done, but nothing that waited for it: whoever waits for the last hears why.
            CHECK(said(last) == "job 3" && said(other).empty() && said(first) == "job 3" && said(after) == "job 3");
            CHECK(begun == 21);
            // Also what is sent when the error is known already; and once it was told, the counter is as new.
            jobs.run([] { throw std::runtime_error("again"); }, &first);
            jobs.run_after(first, [&begun] { ++begun; }, &other);
            CHECK(said(other) == "again" && first.done());
            jobs.run_after(first, [&begun] { ++begun; }, &after);
            CHECK(said(after) == "again" && said(first) == "again" && begun == 21);
            jobs.run([&begun] { ++begun; }, &first);
            jobs.run_after(first, [&begun] { ++begun; }, &after);
            CHECK(said(after).empty() && said(first).empty() && begun == 23);
        }
    }
}

// for_each inside of a job is shared too, by several jobs at once and with one from outside.
// Whoever has waited has the error to itself: no worker still holds it, to destroy it some time later.
void test_error_is_let_go() {
    static std::atomic<int> alive = 0;
    struct Counted {
        Counted() { ++alive; }
        Counted(const Counted&) { ++alive; }
        ~Counted() { --alive; }
        Counted& operator=(const Counted&) = delete;
    };
    Jobs jobs(4);
    int kept = 0;
    for (int round = 0; round < 20'000; ++round) {
        std::atomic<bool> begun = false;
        JobCounter first, second;
        jobs.run([&] {
            begun = true;
            throw Counted();
        }, &first);
        jobs.run_after(first, [] {}, &second);  // gets the same error
        while (!begun) {  // so that another thread takes it
        }
        while (!second.done()) {  // awake, to be there the moment it is done
        }
        for (JobCounter* const counter : {&second, &first}) {
            try {
                jobs.wait(*counter);
                CHECK(false);
            } catch (const Counted&) {
            }
        }
        kept += alive != 0;
    }
    CHECK(kept == 0);
}

void test_for_each_in_a_job() {
    for (const unsigned threads : kThreads) {
        Jobs jobs(threads);
        std::array<std::vector<int>, 5> numbers;
        JobCounter all;
        for (std::vector<int>& mine : numbers) {
            mine.assign(3000, 0);
            jobs.run([&jobs, &mine] {
                jobs.for_each(mine.size(), [&](std::size_t i) { mine[i] = static_cast<int>(i); });
                jobs.for_each(mine.size(), [&](std::size_t i) { mine[i] *= 2; });
            }, &all);
        }
        std::vector<int> outside(3000);
        jobs.for_each(outside.size(), [&](std::size_t i) { ++outside[i]; });
        CHECK(std::ranges::count(outside, 1) == 3000);
        jobs.wait(all);
        for (const std::vector<int>& mine : numbers) {
            for (std::size_t i = 0; i < mine.size(); ++i) {
                CHECK(mine[i] == 2 * static_cast<int>(i));
            }
        }
        JobCounter fails;
        jobs.run([&jobs] {
            jobs.for_each(100, [](std::size_t i) {
                if (i % 10 == 4) {
                    throw std::runtime_error("index " + std::to_string(i));
                }
            });
        }, &fails);
        std::string said;
        try {
            jobs.wait(fails);
        } catch (const std::runtime_error& error) {
            said = error.what();
        }
        CHECK(said == "index 4");
    }
    // That it is really shared: two of its parts meet, which one thread alone could never do.
    Jobs jobs(4);
    JobCounter meet;
    std::atomic<int> here = 0;
    jobs.run([&] {
        jobs.for_each(2, [&](std::size_t) {
            ++here;
            const Stopwatch since;
            while (here < 2) {
                CHECK(since.seconds() < 20);
                std::this_thread::yield();
            }
        });
    }, &meet);
    jobs.wait(meet);
    CHECK(here == 2);
}

void test_left_over() {
    for (const unsigned threads : kThreads) {
        std::vector<int> done(100, 0);
        JobCounter first, after;
        {
            Jobs jobs(threads);
            for (std::size_t i = 0; i < done.size(); ++i) {
                i < 50 ? jobs.run([&done, i] { ++done[i]; }, &first) : jobs.run_after(first, [&done, i] { ++done[i]; }, &after);
            }
        }
        CHECK(first.done() && after.done() && std::ranges::count(done, 1) == 100);
    }
}

// The heap is asked only until there are places enough. And what a job costs, for whoever wonders how small one may be.
void test_cost() {
    Jobs jobs(8);
    constexpr int kJobs = 5000;
    std::atomic<int> done = 0;
    double least = 1e9;
    std::barrier all_here(8);  // on a busy computer a thread may come so late that it would begin in the middle of what is measured
    jobs.for_each(8, [&](std::size_t) { all_here.arrive_and_wait(); });
    {  // all of them wait at once, which is the most that there can be. How many do so later is chance, and up to the others on the computer
        std::atomic<bool> open = false;
        JobCounter gate, all;
        jobs.run([&open] { open.wait(false); }, &gate);
        for (int i = 0; i < kJobs; ++i) {
            jobs.run_after(gate, [] {}, &all);
        }
        open = true;
        open.notify_all();
        jobs.wait(all);
    }
    for (int frame = 0; frame < 20; ++frame) {
        const std::vector<heap::Count> before = heap::of_all_threads();
        const Stopwatch watch;
        JobCounter first, second;
        for (int i = 0; i < kJobs; ++i) {
            i % 2 == 0 ? jobs.run([&done] { ++done; }, &first) : jobs.run_after(first, [&done] { ++done; }, &second);
        }
        jobs.wait(first);
        jobs.wait(second);
        least = std::min(least, watch.seconds());
        {
            const std::vector<heap::Count> after = heap::of_all_threads();
            for (std::size_t i = 0; i < before.size(); ++i) {
                CHECK(after[i].asked == before[i].asked);
            }
        }
    }
    CHECK(done == 20 * kJobs);
    std::println("a job of its own costs {:.0f} ns, with 8 threads that all want the next one", least / kJobs * 1e9);
}

}  // namespace

// Each thread's time counts once, also where a job shares its work out and waits for it.
void test_busy() {
    Jobs jobs(4);
    CHECK(jobs.busy_seconds() == 0);
    const auto rest = [] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); };
    const Stopwatch watch;
    jobs.for_each(8, [&](std::size_t) { rest(); });
    const double first = jobs.busy_seconds();
    CHECK(first >= 0.16 && first <= 4 * watch.seconds());
    JobCounter done;
    jobs.run([&jobs, &rest] { jobs.for_each(8, [&](std::size_t) { rest(); }); }, &done);
    jobs.wait(done);
    CHECK(jobs.busy_seconds() - first >= 0.16 && jobs.busy_seconds() <= 4 * watch.seconds());
}

int main() {
    test_busy();
    test_any_order();
    test_stages();
    test_waiting_jobs_work();
    test_errors();
    test_error_is_let_go();
    test_for_each_in_a_job();
    test_left_over();
    test_cost();
}
