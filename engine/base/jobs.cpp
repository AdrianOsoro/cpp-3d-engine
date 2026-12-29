#include "engine/base/jobs.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"

namespace engine {

namespace {
thread_local bool inside_a_job = false;
}

Jobs::Jobs(unsigned threads) {
    if (threads == 0) {
        threads = std::max(1U, std::thread::hardware_concurrency());
    }
    workers_.reserve(threads - 1);
    for (unsigned i = 1; i < threads; ++i) {
        workers_.emplace_back([this, i] {
            name_this_thread("jobs " + std::to_string(i));
            work_loop();
        });
    }
}

Jobs::~Jobs() {
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    start_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join();
    }
}

void Jobs::run(std::size_t count, Call call, void* what) {
    if (inside_a_job) {
        // All threads have work already. Waiting for them from in here could wait for ever.
        for (std::size_t i = 0; i < count; ++i) {
            call(what, i);
        }
        return;
    }
    {
        const std::scoped_lock lock(mutex_);
        batch_ = {call, what, count};
        error_ = nullptr;
        next_ = 0;
        busy_ = workers_.size();
        ++round_;
    }
    start_.notify_all();
    take_part(batch_);
    const Timed timed("wait for jobs");
    std::unique_lock lock(mutex_);
    finished_.wait(lock, [this] { return busy_ == 0; });
    if (error_) {
        std::rethrow_exception(std::exchange(error_, nullptr));
    }
}

void Jobs::work_loop() {
    std::uint64_t seen = 0;
    while (true) {
        Batch batch;
        {
            std::unique_lock lock(mutex_);
            start_.wait(lock, [&] { return stop_ || round_ != seen; });
            if (stop_) {
                return;
            }
            seen = round_;
            batch = batch_;
        }
        take_part(batch);
        const std::scoped_lock lock(mutex_);
        if (--busy_ == 0) {
            finished_.notify_one();
        }
    }
}

void Jobs::take_part(const Batch& batch) {
    const Timed timed("jobs");
    inside_a_job = true;
    for (std::size_t i = next_++; i < batch.count; i = next_++) {
        try {
            batch.call(batch.what, i);
        } catch (...) {
            const std::scoped_lock lock(mutex_);
            if (!error_ || i < error_index_) {
                error_ = std::current_exception();
                error_index_ = i;
            }
        }
    }
    inside_a_job = false;
}

}  // namespace engine
