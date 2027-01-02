// Work split over all the processor's threads. The threads live as long as this object, because starting one costs more
// than many of the jobs a game has in a frame. There are two ways:
//   for_each   the same for many things, and one goes on when all are done
//   run        single jobs of any kind, which may wait for others. A JobCounter says when those of a group are done:
//                JobCounter moved, drawn;
//                jobs.run(move_people, &moved);
//                jobs.run_after(moved, choose_what_to_draw, &drawn);
//                jobs.wait(drawn);
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <mutex>
#include <span>
#include <thread>
#include <type_traits>
#include <vector>

namespace engine {

// How many jobs of a group are not done yet. It has to live until all of them are, so whoever makes one calls Jobs::wait() before it goes.
class JobCounter {
public:
    JobCounter() = default;
    JobCounter(const JobCounter&) = delete;
    JobCounter& operator=(const JobCounter&) = delete;
    bool done() const { return left_.load(std::memory_order_acquire) == 0; }

private:
    friend class Jobs;
    static constexpr std::uint32_t kNone = UINT32_MAX;
    std::atomic<std::uint32_t> left_ = 0;  // written only under the mutex of the Jobs; 0 is the last that is written, for then the counter may go
    std::uint32_t waiting_ = kNone;        // the first of the links to the jobs that wait for this
    std::uint64_t error_of_ = 0;           // which job the error is from: of several the one that was asked for first
    std::exception_ptr error_;
};

// Goes along with each job to whatever thread does it: a job sees here what whoever sent it saw. So what is true for a piece of work is known
// to all its parts, such as what a system may touch (things/systems.hpp). Whoever sets it sets it back.
inline thread_local const void* job_context = nullptr;

class Jobs {
public:
    // How many threads work together, the caller included. 0 means as many as the processor runs at once.
    // If the system gives no more threads, there are fewer.
    explicit Jobs(unsigned threads = 0);
    ~Jobs();  // does first what is left
    Jobs(const Jobs&) = delete;
    Jobs& operator=(const Jobs&) = delete;

    // How long all threads together have had jobs since the start. Of two readings the difference says how busy they are.
    double busy_seconds() const { return static_cast<double>(busy_time_.load(std::memory_order_relaxed)) * 1e-9; }

    unsigned threads() const { return static_cast<unsigned>(workers_.size()) + 1; }

    // Calls work(index) once for each index below count and returns when all are done. Which thread takes which index is
    // chance, so work(i) may write only what belongs to i: then the result is always the same. If calls throw, the error of
    // the lowest index is thrown here, after all the others are done. Inside of for_each another one runs on its own thread
    // alone; inside of a job of run() it is shared with the other threads. Only one thread outside the jobs may use a Jobs
    // object at a time.
    template <typename Work>
    void for_each(std::size_t count, Work&& work) {
        using Plain = std::remove_reference_t<Work>;
        split(count, [](void* what, std::size_t index) { (*static_cast<Plain*>(what))(index); },
              const_cast<void*>(static_cast<const void*>(&work)));
    }

    // One job, for some thread, soon. `work` is copied as bytes, so that no memory is asked for: it may hold references, pointers and
    // numbers. What they point to has to stay until the counter is done. A job may send others and wait for them.
    template <typename Work>
    void run(Work work, JobCounter* counts) { run_after(std::span<JobCounter* const>(), work, counts); }
    // The same, but not before all that `first` counts is done. If one of those has thrown, this job is not done either, and its own
    // counter has the error then.
    template <typename Work>
    void run_after(JobCounter& first, Work work, JobCounter* counts) {
        JobCounter* const one = &first;
        run_after(std::span(&one, 1), work, counts);
    }
    template <typename Work>
    void run_after(std::span<JobCounter* const> first, Work work, JobCounter* counts) {
        static_assert(std::is_trivially_copyable_v<Work> && sizeof(Work) <= kWorkBytes && alignof(Work) <= alignof(std::max_align_t),
                      "a job may hold only references, pointers and numbers, and not many of them");
        send(first, [](void* what) { (*static_cast<Work*>(what))(); }, &work, sizeof(Work), counts);
    }
    // Returns when all that it counts is done, and does other jobs meanwhile: so jobs that wait for jobs never wait for ever, also with a
    // single thread, where this is the only place in which anything is done. Throws what one of the jobs has thrown. Then the counter can be used again.
    void wait(JobCounter& counter);

private:
    // A plain function and a pointer instead of std::function: no memory is asked for.
    using Call = void (*)(void* what, std::size_t index);
    struct Batch {
        Call call = nullptr;
        void* what = nullptr;
        std::size_t count = 0;
        const void* context = nullptr;
    };
    struct FirstError {  // of the lowest index
        std::exception_ptr error;
        std::size_t index = 0;
    };
    void split(std::size_t count, Call call, void* what);
    void split_in_a_job(const Batch& batch);
    void take_part(const Batch& batch, std::atomic<std::size_t>& next, FirstError& failed);
    void work_loop();

    static constexpr std::size_t kWorkBytes = 64;
    static constexpr std::uint32_t kNone = JobCounter::kNone;
    using CallJob = void (*)(void* what);
    struct Job {
        alignas(std::max_align_t) std::byte work[kWorkBytes];
        CallJob call = nullptr;
        JobCounter* counts = nullptr;
        const void* context = nullptr;
        std::uint64_t number = 0;      // in the order in which they were sent
        std::uint32_t missing = 0;     // so many counters are not done yet
        std::uint32_t before = kNone, next = kNone;  // in the row of those that are ready; `next` also in that of the free places
        std::uint64_t error_of = 0;
        std::exception_ptr error;      // of one that this had to wait for
    };
    struct Link {  // one job waits for one counter
        std::uint32_t job = kNone, next = kNone;
    };
    void send(std::span<JobCounter* const> first, CallJob call, const void* work, std::size_t bytes, JobCounter* counts, std::size_t times = 1);
    bool put(std::span<JobCounter* const> first, CallJob call, const void* work, std::size_t bytes, JobCounter* counts);  // false if it has to wait
    bool do_one(std::unique_lock<std::mutex>& lock, std::uint32_t place);  // one of the row, without the lock meanwhile; false if there is none
    void make_ready(std::uint32_t job);
    void tell_of_jobs(std::size_t many);  // with the mutex held: that so many more are ready
    bool something_to_do(std::uint64_t seen) const;
    bool watch_for_work(std::uint64_t seen);
    void wake_helpers(std::size_t many);
    void wait_for_helpers();
    void one_done(JobCounter& counter, std::uint64_t number, std::exception_ptr error);

    // Each of these on a cache line of its own, since other threads write it than read what lies beside it.
    // The door to the batch that runs: how many workers are in it, whether one may still come in, and above that the number of the batch, so that
    // a worker knows that there is a new one. Nobody needs the mutex to come or go: with many small batches all would stand in line for it.
    static constexpr std::uint64_t kInside = 0xffff, kOpen = 0x10000, kRound = 0x20000;
    alignas(64) std::atomic<std::uint64_t> door_ = 0;
    alignas(64) std::atomic<std::size_t> next_ = 0;
    alignas(64) std::atomic<std::uint32_t> watching_ = 0;  // workers that have nothing to do but are awake
    alignas(64) std::atomic<std::uint32_t> ready_ = 0;     // written under the mutex: how many jobs are in the row
    std::atomic<bool> stop_ = false;
    Batch batch_;  // written only while nobody is inside and the door is shut

    alignas(64) std::mutex mutex_;
    std::condition_variable start_;   // for workers that sleep
    std::condition_variable waited_;  // for whoever sleeps in wait()
    std::size_t asleep_ = 0, waiting_ = 0;  // how many there are of each
    FirstError failed_;

    // Places that are used again and again: once there are enough, no memory is asked for.
    std::vector<Job> jobs_;
    std::vector<Link> links_;
    std::uint32_t free_job_ = kNone, free_link_ = kNone, first_ready_ = kNone, last_ready_ = kNone;
    std::uint64_t sent_ = 0;
    std::atomic<std::int64_t> busy_time_ = 0;  // nanoseconds
    std::vector<std::thread> workers_;
};

}  // namespace engine
