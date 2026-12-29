// Every thread has a number of its own and a name that can be found after it has ended.
#include "engine/base/thread_name.hpp"

#include <pthread.h>

#include <array>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/base/jobs.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

int main() {
    CHECK(this_thread_number() == 1 && this_thread_name() == std::string("thread 1"));
    const char* const before = this_thread_name();
    name_this_thread("frames");
    CHECK(this_thread_number() == 1 && this_thread_name() == std::string("frames") && thread_name(1) == "frames" && before == std::string("thread 1"));
    std::array<char, 16> known{};
    CHECK(pthread_getname_np(pthread_self(), known.data(), known.size()) == 0 && known.data() == std::string("frames"));
    name_this_thread("a name that is much too long");
    CHECK(this_thread_name() == std::string("a name that is "));
    name_this_thread("frames");

    std::vector<unsigned> numbers(20);
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < numbers.size(); ++i) {
            threads.emplace_back([&, i] {
                numbers[i] = this_thread_number();
                CHECK(thread_name(numbers[i]) == "thread " + std::to_string(numbers[i]));
                name_this_thread("test " + std::to_string(i));
                CHECK(this_thread_number() == numbers[i] && thread_name(1) == "frames");
            });
        }
    }
    CHECK(std::set(numbers.begin(), numbers.end()).size() == numbers.size());
    for (unsigned i = 0; i < numbers.size(); ++i) {
        CHECK(numbers[i] > 1 && thread_name(numbers[i]) == "test " + std::to_string(i));
    }
    CHECK(thread_name(0).empty() && thread_name(1000).empty());

    // Those that work for everyone name themselves.
    Errands errands(1);
    std::string name;
    std::mutex mutex;
    std::condition_variable told;
    errands.send([&] {
        const std::scoped_lock lock(mutex);
        name = this_thread_name();
        told.notify_one();
    });
    std::unique_lock lock(mutex);
    told.wait(lock, [&] { return !name.empty(); });
    CHECK(name == "errands 1");
}
