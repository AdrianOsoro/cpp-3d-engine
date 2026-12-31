#include "engine/base/jobs.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <system_error>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"

namespace engine {

namespace {

enum class Inside { nothing, a_job, a_share };  // of a job of run(), or of one of the parts of for_each
thread_local Inside inside = Inside::nothing;

struct Now {  // for as long as this lives
    using Clock = std::chrono::steady_clock;
    Inside before;
    const void* context_before;
    std::atomic<std::int64_t>& busy;
    Clock::time_point since;
    Now(Inside now, const void* context, std::atomic<std::int64_t>& busy_time) : before(std::exchange(inside, now)), context_before(std::exchange(job_context, context)), busy(busy_time) {
        if (before == Inside::nothing) {  // a job inside of another is part of its time
            since = Clock::now();
        }
    }
    ~Now() {
        if (before == Inside::nothing) {
            busy.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - since).count(), std::memory_order_relaxed);
        }
        inside = before;
        job_context = context_before;
    }
    Now(const Now&) = delete;
    Now& operator=(const Now&) = delete;
};

// Takes a place that is free, or a new one.
template <typename Place>
std::uint32_t take_place(std::vector<Place>& places, std::uint32_t& first_free) {
    if (first_free == UINT32_MAX) {
        places.emplace_back();
        return static_cast<std::uint32_t>(places.size() - 1);
    }
    return std::exchange(first_free, places[first_free].next);
}

}  // namespace

Jobs::Jobs(unsigned threads) {
    if (threads == 0) {
        threads = std::max(1U, std::thread::hardware_concurrency());
    }
    constexpr std::size_t kUsual = 256;  // so many may wait at once before memory is asked for in the middle of a game
    jobs_.reserve(kUsual);
    links_.reserve(kUsual);
    workers_.reserve(threads - 1);
    try {
        for (unsigned i = 1; i < threads; ++i) {
            workers_.emplace_back([this, i] {
                name_this_thread("jobs " + std::to_string(i));
                { const Timed timed("begin"); }  // makes this thread's ring now, 2 MB, and not in the middle of a frame with its first job
                work_loop();
            });
        }
    } catch (const std::system_error&) {  // those that are there do all the work
        log_warning("jobs", "the system gives no more threads: {} instead of {}, so everything takes longer", workers_.size() + 1, threads);
    }
}

Jobs::~Jobs() {
    {
        std::unique_lock lock(mutex_);
        while (do_one(lock, first_ready_)) {
        }
        stop_ = true;
    }
    start_.notify_all();
    for (std::thread& worker : workers_) {
        worker.join();
    }
}

void Jobs::split(std::size_t count, Call call, void* what) {
    if (inside == Inside::a_share || count < 2) {
        // All threads have work already. Or there is nothing to share.
        for (std::size_t i = 0; i < count; ++i) {
            call(what, i);
        }
        return;
    }
    if (inside == Inside::a_job) {
        split_in_a_job({call, what, count, job_context});
        return;
    }
    {
        const std::scoped_lock lock(mutex_);
        batch_ = {call, what, count, job_context};
        failed_ = {};
        next_ = 0;
        open_ = true;
        ++round_;
    }
    start_.notify_all();
    take_part(batch_, next_, failed_);
    const Timed timed("wait for jobs");
    // All is done or being done. Whoever has not woken up yet need not come any more: on a busy computer that takes milliseconds.
    std::unique_lock lock(mutex_);
    open_ = false;
    finished_.wait(lock, [this] { return busy_ == 0; });
    if (failed_.error) {
        std::rethrow_exception(std::exchange(failed_.error, nullptr));
    }
}

// Several jobs may do this at once, so each has a batch of its own, and the helpers are jobs like others.
void Jobs::split_in_a_job(const Batch& batch) {
    std::atomic<std::size_t> next = 0;
    FirstError failed;
    JobCounter helpers;
    for (std::size_t i = std::min<std::size_t>(batch.count, threads()); i > 1; --i) {
        run([this, &batch, &next, &failed] { take_part(batch, next, failed); }, &helpers);
    }
    take_part(batch, next, failed);
    wait(helpers);
    if (failed.error) {
        std::rethrow_exception(failed.error);
    }
}

void Jobs::take_part(const Batch& batch, std::atomic<std::size_t>& next, FirstError& failed) {
    const Timed timed("jobs");
    const Now now(Inside::a_share, batch.context, busy_time_);
    for (std::size_t i = next++; i < batch.count; i = next++) {
        try {
            batch.call(batch.what, i);
        } catch (...) {
            const std::scoped_lock lock(mutex_);
            if (!failed.error || i < failed.index) {
                failed = {std::current_exception(), i};
            }
        }
    }
}

void Jobs::work_loop() {
    std::uint64_t seen = 0;
    std::unique_lock lock(mutex_);
    while (true) {
        start_.wait(lock, [&] { return stop_ || (open_ && round_ != seen) || first_ready_ != kNone; });
        if (open_ && round_ != seen) {  // before single jobs: a whole frame waits for it
            seen = round_;
            const Batch batch = batch_;
            ++busy_;
            lock.unlock();
            take_part(batch, next_, failed_);
            lock.lock();
            if (--busy_ == 0) {
                finished_.notify_one();
            }
        } else if (!do_one(lock, first_ready_) && stop_) {
            return;
        }
    }
}

void Jobs::send(std::span<JobCounter* const> first, CallJob call, const void* work, std::size_t bytes, JobCounter* counts) {
    {
        const std::scoped_lock lock(mutex_);
        const std::uint32_t place = take_place(jobs_, free_job_);
        Job& job = jobs_[place];
        std::memcpy(job.work, work, bytes);
        job.call = call;
        job.counts = counts;
        job.context = job_context;
        job.number = ++sent_;
        job.missing = 0;
        job.error = nullptr;
        for (JobCounter* const counter : first) {
            if (!counter->done()) {
                const std::uint32_t link = take_place(links_, free_link_);
                links_[link] = {place, std::exchange(counter->waiting_, link)};
                ++job.missing;
            } else if (counter->error_ && (!job.error || counter->error_of_ < job.error_of)) {
                job.error = counter->error_;
                job.error_of = counter->error_of_;
            }
        }
        counts->left_.store(counts->left_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        if (job.missing > 0) {
            return;
        }
        make_ready(place);
    }
    start_.notify_one();
}

// To the end of the row.
void Jobs::make_ready(std::uint32_t job) {
    jobs_[job].before = last_ready_;
    jobs_[job].next = kNone;
    (last_ready_ == kNone ? first_ready_ : jobs_[last_ready_].next) = job;
    last_ready_ = job;
}

bool Jobs::do_one(std::unique_lock<std::mutex>& lock, std::uint32_t place) {
    if (place == kNone) {
        return false;
    }
    Job job = std::move(jobs_[place]);  // for its place may move while others are sent
    (job.before == kNone ? first_ready_ : jobs_[job.before].next) = job.next;
    (job.next == kNone ? last_ready_ : jobs_[job.next].before) = job.before;
    jobs_[place].next = std::exchange(free_job_, place);
    lock.unlock();
    if (!job.error) {
        const Timed timed("job");
        const Now now(Inside::a_job, job.context, busy_time_);
        job.error_of = job.number;
        try {
            job.call(job.work);
        } catch (...) {
            job.error = std::current_exception();
        }
    }
    lock.lock();
    one_done(*job.counts, job.error_of, std::move(job.error));
    return true;
}

// With the mutex held. As soon as the counter says 0 its owner may take it away, so that is the last thing done to it.
void Jobs::one_done(JobCounter& counter, std::uint64_t number, std::exception_ptr error) {
    if (error && (!counter.error_ || number < counter.error_of_)) {
        counter.error_ = std::move(error);
        counter.error_of_ = number;
    }
    error = nullptr;  // let go of now: afterwards it belongs to those who wait, and they may be done with it before this thread goes on
    const std::uint32_t left = counter.left_.load(std::memory_order_relaxed) - 1;
    if (left == 0) {
        for (std::uint32_t link = std::exchange(counter.waiting_, kNone); link != kNone;) {
            Job& job = jobs_[links_[link].job];
            if (counter.error_ && (!job.error || counter.error_of_ < job.error_of)) {
                job.error = counter.error_;
                job.error_of = counter.error_of_;
            }
            if (--job.missing == 0) {
                make_ready(links_[link].job);
            }
            const std::uint32_t next = links_[link].next;
            links_[link].next = std::exchange(free_link_, link);
            link = next;
        }
    }
    counter.left_.store(left, std::memory_order_release);
    if (left == 0) {
        start_.notify_all();  // for those that may begin now, and for whoever waits for this counter
    }
}

void Jobs::wait(JobCounter& counter) {
    if (!counter.done()) {
        const Timed timed("wait for jobs");
        std::unique_lock lock(mutex_);
        while (!counter.done()) {
            if (!do_one(lock, last_ready_)) {  // the newest is likely to be what this waits for; in the other order waiting jobs would pile up on one stack
                start_.wait(lock, [&] { return counter.done() || first_ready_ != kNone; });
            }
        }
    }
    if (counter.error_) {
        std::rethrow_exception(std::exchange(counter.error_, nullptr));
    }
}

}  // namespace engine
