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

// How long a thread looks for more work before it sleeps. Batches come in quick succession, as in a step of rigid bodies, and waking a thread takes the
// system 5 to 50 us, more than many of them last. Longer would take time from whoever works beside the frames.
constexpr std::chrono::microseconds kWatches{10};

inline void rest_a_moment() {
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#endif
}

// Looks again and again whether `done` is true, for no longer than that.
template <typename Done>
bool watch(const Done& done) {
    const auto until = std::chrono::steady_clock::now() + kWatches;
    do {
        for (int i = 0; i < 16; ++i) {
            if (done()) {
                return true;
            }
            rest_a_moment();
        }
    } while (std::chrono::steady_clock::now() < until);
    return done();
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
    batch_ = {call, what, count, job_context};
    failed_ = {};
    next_.store(0, std::memory_order_relaxed);
    door_.store((door_.load(std::memory_order_relaxed) | kInside | kOpen) + 1 + kOpen);  // the next number, open, nobody inside
    wake_helpers(std::min<std::size_t>(count, threads()) - 1);
    take_part(batch_, next_, failed_);
    const Timed timed("wait for jobs");
    // All is done or being done. Whoever has not woken up yet need not come any more: on a busy computer that takes milliseconds.
    door_.fetch_and(~kOpen);
    wait_for_helpers();
    if (failed_.error) {
        std::rethrow_exception(std::exchange(failed_.error, nullptr));
    }
}

// As many as there is work for, and not those who are awake and see it by themselves.
void Jobs::wake_helpers(std::size_t many) {
    std::size_t sleepers = 0;
    {
        const std::scoped_lock lock(mutex_);  // whoever is about to sleep has either seen the open door or sleeps by now
        sleepers = asleep_;
    }
    many -= std::min<std::size_t>(many, watching_.load());
    if (many >= sleepers) {
        start_.notify_all();
        return;
    }
    for (; many > 0; --many) {
        start_.notify_one();
    }
}

void Jobs::wait_for_helpers() {
    const auto gone = [this] { return (door_.load(std::memory_order_acquire) & kInside) == 0; };
    if (!watch(gone)) {
        for (std::uint64_t now = door_.load(); (now & kInside) != 0; now = door_.load()) {
            door_.wait(now);
        }
    }
}

// Several jobs may do this at once, so each has a batch of its own, and the helpers are jobs like others.
void Jobs::split_in_a_job(const Batch& batch) {
    std::atomic<std::size_t> next = 0;
    FirstError failed;
    JobCounter helpers;
    const auto help = [this, &batch, &next, &failed] { take_part(batch, next, failed); };
    using Help = decltype(help);
    send({}, [](void* what) { (*static_cast<Help*>(what))(); }, &help, sizeof(Help), &helpers, std::min<std::size_t>(batch.count, threads()) - 1);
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

bool Jobs::something_to_do(std::uint64_t seen) const {
    const std::uint64_t door = door_.load(std::memory_order_relaxed);
    return ((door & kOpen) != 0 && door / kRound != seen) || ready_.load(std::memory_order_relaxed) != 0 || stop_.load(std::memory_order_relaxed);
}

bool Jobs::watch_for_work(std::uint64_t seen) {
    ++watching_;
    const bool found = watch([&] { return something_to_do(seen); });
    --watching_;
    return found;
}

void Jobs::work_loop() {
    std::uint64_t seen = 0;
    bool worked = false;  // only after work it is likely that more comes soon
    while (true) {
        std::uint64_t door = door_.load();
        while ((door & kOpen) != 0 && door / kRound != seen) {  // before single jobs: a whole frame waits for it
            if (door_.compare_exchange_weak(door, door + 1)) {
                seen = door / kRound;
                take_part(batch_, next_, failed_);
                if (((door_.fetch_sub(1) - 1) & (kInside | kOpen)) == 0) {
                    door_.notify_one();
                }
                worked = true;
                door = door_.load();
            }
        }
        if (std::exchange(worked, false) && ready_.load(std::memory_order_relaxed) == 0 && watch_for_work(seen)) {
            continue;
        }
        std::unique_lock lock(mutex_);
        if (do_one(lock, first_ready_)) {
            worked = true;
            continue;
        }
        if (stop_) {
            return;
        }
        ++asleep_;
        start_.wait(lock, [&] { return something_to_do(seen); });
        --asleep_;
    }
}

void Jobs::send(std::span<JobCounter* const> first, CallJob call, const void* work, std::size_t bytes, JobCounter* counts, std::size_t times) {
    const std::scoped_lock lock(mutex_);
    std::size_t ready = 0;
    for (; times > 0; --times) {
        ready += put(first, call, work, bytes, counts) ? 1 : 0;
    }
    tell_of_jobs(ready);
}

bool Jobs::put(std::span<JobCounter* const> first, CallJob call, const void* work, std::size_t bytes, JobCounter* counts) {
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
        return false;
    }
    make_ready(place);
    return true;
}

void Jobs::tell_of_jobs(std::size_t many) {
    if (many == 0) {
        return;
    }
    const std::uint32_t all = ready_.load(std::memory_order_relaxed), awake = watching_.load();  // each of these takes one, and not one of each that is sent
    for (std::size_t i = std::min({many, asleep_, std::size_t{all - std::min(all, awake)}}); i > 0; --i) {
        start_.notify_one();
    }
    if (waiting_ > 0) {  // they work too, and perhaps nobody else is free
        many > 1 ? waited_.notify_all() : waited_.notify_one();
    }
}

// To the end of the row.
void Jobs::make_ready(std::uint32_t job) {
    jobs_[job].before = last_ready_;
    jobs_[job].next = kNone;
    (last_ready_ == kNone ? first_ready_ : jobs_[last_ready_].next) = job;
    last_ready_ = job;
    ready_.store(ready_.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
}

bool Jobs::do_one(std::unique_lock<std::mutex>& lock, std::uint32_t place) {
    if (place == kNone) {
        return false;
    }
    Job job = std::move(jobs_[place]);  // for its place may move while others are sent
    (job.before == kNone ? first_ready_ : jobs_[job.before].next) = job.next;
    (job.next == kNone ? last_ready_ : jobs_[job.next].before) = job.before;
    jobs_[place].next = std::exchange(free_job_, place);
    ready_.store(ready_.load(std::memory_order_relaxed) - 1, std::memory_order_relaxed);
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
    std::size_t ready = 0;
    if (left == 0) {
        for (std::uint32_t link = std::exchange(counter.waiting_, kNone); link != kNone;) {
            Job& job = jobs_[links_[link].job];
            if (counter.error_ && (!job.error || counter.error_of_ < job.error_of)) {
                job.error = counter.error_;
                job.error_of = counter.error_of_;
            }
            if (--job.missing == 0) {
                make_ready(links_[link].job);
                ++ready;
            }
            const std::uint32_t next = links_[link].next;
            links_[link].next = std::exchange(free_link_, link);
            link = next;
        }
    }
    counter.left_.store(left, std::memory_order_release);
    if (left == 0) {
        tell_of_jobs(ready);
        if (waiting_ > 0) {
            waited_.notify_all();
        }
    }
}

void Jobs::wait(JobCounter& counter) {
    if (!counter.done()) {
        const Timed timed("wait for jobs");
        std::unique_lock lock(mutex_);
        while (!counter.done()) {
            if (!do_one(lock, last_ready_)) {  // the newest is likely to be what this waits for; in the other order waiting jobs would pile up on one stack
                lock.unlock();
                const bool found = watch([&] { return counter.done() || ready_.load(std::memory_order_relaxed) != 0; });
                lock.lock();
                if (found) {
                    continue;
                }
                ++waiting_;
                waited_.wait(lock, [&] { return counter.done() || first_ready_ != kNone; });
                --waiting_;
            }
        }
    }
    if (counter.error_) {
        std::rethrow_exception(std::exchange(counter.error_, nullptr));
    }
}

}  // namespace engine
