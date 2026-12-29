#include "engine/base/jobs.hpp"

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

#include "engine/base/log.hpp"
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
    try {
        for (unsigned i = 1; i < threads; ++i) {
            workers_.emplace_back([this, i] {
                name_this_thread("jobs " + std::to_string(i));
                work_loop();
            });
        }
    } catch (const std::system_error&) {  // those that are there do all the work
        log_warning("jobs", "the system gives no more threads: {} instead of {}, so everything takes longer", workers_.size() + 1, threads);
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
    if (inside_a_job || count < 2) {
        // All threads have work already, and waiting for them from in here could wait for ever. Or there is nothing to share.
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
        open_ = true;
        ++round_;
    }
    start_.notify_all();
    take_part(batch_);
    const Timed timed("wait for jobs");
    // All is done or being done. Whoever has not woken up yet need not come any more: on a busy computer that takes milliseconds.
    std::unique_lock lock(mutex_);
    open_ = false;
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
            start_.wait(lock, [&] { return stop_ || (open_ && round_ != seen); });
            if (stop_) {
                return;
            }
            seen = round_;
            batch = batch_;
            ++busy_;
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
