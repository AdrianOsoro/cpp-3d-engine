// Errands on real threads: each is done once and whole, what it wrote is there for whoever hears that it is done, and one may
// leave at any moment. Built with the preset "threads", this and base_test are what ThreadSanitizer looks at. Nothing here that
// threads share is protected by the test itself more than its comment says, or the test would hide what it looks for.
#include "engine/base/errands.hpp"

#include <sys/resource.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <numeric>
#include <print>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

void wait_for(const std::atomic<int>& count, int wanted) {
    for (int now = count.load(); now < wanted; now = count.load()) {
        count.wait(now);
    }
}
void one_more(std::atomic<int>& count) {
    ++count;
    count.notify_all();
}

// The order without any threads: urgent ones first, each kind in the order in which it was sent.
void test_order() {
    Errands errands(0);
    std::vector<int> done;
    errands.send([&] { done.push_back(1); });
    errands.send([&] { done.push_back(2); });
    errands.send_urgent([&] { done.push_back(3); });
    errands.send_urgent([&] { done.push_back(4); });
    while (errands.run_one()) {
    }
    CHECK(done == (std::vector{3, 4, 1, 2}) && !errands.run_one());
}

void test_each_once() {
    for (const unsigned threads : {1U, 2U, 3U, 6U}) {
        constexpr int kSenders = 3, kEach = 400;
        // Plain numbers: only the way through the errands orders the sender's write, the errand's and the last look.
        std::vector<int> cells(kSenders * kEach, 0);
        std::atomic<int> done = 0;
        Errands errands(threads);
        std::vector<std::thread> senders;
        for (int sender = 0; sender < kSenders; ++sender) {
            senders.emplace_back([&, sender] {
                for (int i = 0; i < kEach; ++i) {
                    int& cell = cells[static_cast<std::size_t>(sender * kEach + i)];
                    cell = 1;
                    auto errand = [&cell, &done, words = std::make_unique<int>(41)]() mutable {
                        cell += *words;
                        one_more(done);
                    };
                    // std::function wants what can be copied.
                    auto shared = std::make_shared<decltype(errand)>(std::move(errand));
                    i % 7 == 0 ? errands.send_urgent([shared] { (*shared)(); }) : errands.send([shared] { (*shared)(); });
                    if (i % 50 == 0) {
                        errands.run_one();  // whoever waits may help
                    }
                }
            });
        }
        for (std::thread& sender : senders) {
            sender.join();
        }
        wait_for(done, kSenders * kEach);
        CHECK(std::ranges::all_of(cells, [](int cell) { return cell == 42; }));
    }
}

void test_errands_send_errands() {
    std::atomic<int> done = 0;
    std::array<int, 64> out{};
    Errands errands(4);
    for (std::size_t i = 0; i < out.size(); ++i) {
        errands.send([&, i] {
            out[i] = static_cast<int>(i);
            errands.send_urgent([&, i] {
                out[i] *= 2;
                one_more(done);
            });
        });
    }
    wait_for(done, static_cast<int>(out.size()));
    CHECK(std::accumulate(out.begin(), out.end(), 0) == 64 * 63);
}

// Leaving in the middle: what has begun is finished, the rest is dropped, and neither touches anything afterwards.
void test_leaving() {
    for (int round = 0; round < 200; ++round) {
        int begun = 0, ended = 0, dropped = 0;  // under the mutex
        std::mutex mutex;
        struct Token {
            int* count;
            std::mutex* mutex;
            ~Token() {
                const std::scoped_lock lock(*mutex);
                ++*count;
            }
        };
        {
            Errands errands(static_cast<unsigned>(round % 5));
            for (int i = 0; i < 20; ++i) {
                errands.send([&, token = std::make_shared<Token>(&dropped, &mutex)] {
                    {
                        const std::scoped_lock lock(mutex);
                        ++begun;
                    }
                    std::this_thread::yield();
                    const std::scoped_lock lock(mutex);
                    ++ended;
                });
            }
        }
        CHECK(begun == ended && dropped == 20);  // read without the mutex: nobody is left
    }
}

// The system gives no more threads: too many programs, or a limit. Jobs are done by those that are there. Errands would wait for ever,
// so there it is said, and the program can end in good order.
void test_no_threads() {
    rlimit usual{};
    CHECK(getrlimit(RLIMIT_NPROC, &usual) == 0);
    const rlimit none{1, usual.rlim_max};
    CHECK(setrlimit(RLIMIT_NPROC, &none) == 0);
    bool limited = false;
    try {
        std::thread([] {}).join();
    } catch (const std::system_error&) {
        limited = true;
    }
    if (limited) {
        Jobs jobs(4);
        std::vector<int> done(100);
        jobs.for_each(done.size(), [&](std::size_t i) { ++done[i]; });
        CHECK(jobs.threads() == 1 && std::ranges::count(done, 1) == 100);
        std::string said;
        try {
            const Errands errands(3);
        } catch (const std::runtime_error& error) {
            said = error.what();
        }
        CHECK(said.contains("no more threads"));
        CHECK(!throws<std::exception>([] { const Errands errands(0); }));
    } else {
        std::println("not tried: this user may start as many threads as they like");  // root
    }
    CHECK(setrlimit(RLIMIT_NPROC, &usual) == 0);
    Jobs jobs(4);
    CHECK(jobs.threads() == 4);
}

// Jobs and errands side by side, as in a game: a frame's jobs, then errands that go on with what those made.
void test_jobs_and_errands() {
    std::atomic<int> done = 0;
    std::vector<int> sums(100);
    Jobs jobs(4);
    Errands errands(3);
    for (std::size_t frame = 0; frame < sums.size(); ++frame) {
        auto numbers = std::make_shared<std::vector<int>>(200);
        jobs.for_each(numbers->size(), [&](std::size_t i) { (*numbers)[i] = static_cast<int>(i + frame); });
        CHECK((*numbers)[199] == static_cast<int>(199 + frame));
        errands.send([&sums, &done, frame, numbers] {
            sums[frame] = std::accumulate(numbers->begin(), numbers->end(), 0);
            one_more(done);
        });
    }
    wait_for(done, static_cast<int>(sums.size()));
    for (std::size_t frame = 0; frame < sums.size(); ++frame) {
        CHECK(sums[frame] == 200 * 199 / 2 + 200 * static_cast<int>(frame));
    }
}

// Two threads write the same number, and nothing orders them. ThreadSanitizer has to say so, or its silence about all the rest
// would mean nothing.
[[gnu::noinline]] void race_on_purpose(int& number) { ++number; }
int test_a_race() {
    int number = 0;
    std::thread other([&] { race_on_purpose(number); });
    race_on_purpose(number);
    other.join();
    return number;
}

}  // namespace

// With the word "race" it does only what is wrong.
int main(int argc, char**) {
    if (argc > 1) {
        return test_a_race() > 0 ? 0 : 1;
    }
    test_order();
    test_each_once();
    test_errands_send_errands();
    test_leaving();
    test_jobs_and_errands();
    test_no_threads();
}
