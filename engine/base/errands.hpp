// Work that goes on beside the game while frames keep coming, such as loading. Jobs (jobs.hpp) is for work that the frame
// waits for; nobody waits for an errand. Whoever sends one collects its result later.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace engine {

class Errands {
public:
    // With 0 threads nothing happens until run_one() is called: tests decide in this way how slow the machine is.
    explicit Errands(unsigned threads);
    ~Errands();  // finishes what has begun and drops the rest
    Errands(const Errands&) = delete;
    Errands& operator=(const Errands&) = delete;

    void send(std::function<void()> errand);  // must not throw
    bool run_one();                           // false if none was waiting
    unsigned threads() const { return static_cast<unsigned>(workers_.size()); }

private:
    std::mutex mutex_;
    std::condition_variable news_;
    std::deque<std::function<void()>> waiting_;
    bool stop_ = false;
    std::vector<std::thread> workers_;
};

}  // namespace engine
