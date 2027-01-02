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
    // Throws std::runtime_error if the system does not give so many.
    explicit Errands(unsigned threads);
    ~Errands();  // finishes what has begun and drops the rest
    Errands(const Errands&) = delete;
    Errands& operator=(const Errands&) = delete;

    void send(std::function<void()> errand);  // must not throw
    // For what someone is waiting to see. It goes before all others, and if there are more than two threads, one of them does
    // nothing else, so that it never waits behind long work.
    void send_urgent(std::function<void()> errand);
    // Many at once, because waking the threads for each of them would take longer than sending all.
    void send_all_urgent(std::vector<std::function<void()>> errands);
    bool run_one();                           // false if none was waiting
    unsigned threads() const { return static_cast<unsigned>(workers_.size()); }

private:
    void work_loop(unsigned number, bool urgent_only);
    void leave();

    std::mutex mutex_;
    std::condition_variable news_, urgent_news_;   // the second for the thread that does nothing but what is urgent
    std::function<void()> next(bool urgent_only);  // empty if there is none; the mutex must be held
    std::deque<std::function<void()>> urgent_, waiting_;
    bool stop_ = false;
    std::vector<std::thread> workers_;
};

}  // namespace engine
