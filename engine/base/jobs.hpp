// Work split over all the processor's threads. The threads live as long as this object, because starting one costs more
// than many of the jobs a game has in a frame.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

namespace engine {

class Jobs {
public:
    // How many threads work together, the caller included. 0 means as many as the processor runs at once.
    // If the system gives no more threads, there are fewer.
    explicit Jobs(unsigned threads = 0);
    ~Jobs();
    Jobs(const Jobs&) = delete;
    Jobs& operator=(const Jobs&) = delete;

    unsigned threads() const { return static_cast<unsigned>(workers_.size()) + 1; }

    // Calls work(index) once for each index below count and returns when all are done. Which thread takes which index is
    // chance, so work(i) may write only what belongs to i: then the result is always the same. If calls throw, the error of
    // the lowest index is thrown here, after all the others are done. A job may call for_each itself; that part then runs
    // on its own thread alone. Only one thread outside the jobs may use a Jobs object at a time.
    template <typename Work>
    void for_each(std::size_t count, Work&& work) {
        using Plain = std::remove_reference_t<Work>;
        run(count, [](void* what, std::size_t index) { (*static_cast<Plain*>(what))(index); },
            const_cast<void*>(static_cast<const void*>(&work)));
    }

private:
    // A plain function and a pointer instead of std::function: no memory is asked for.
    using Call = void (*)(void* what, std::size_t index);
    struct Batch {
        Call call = nullptr;
        void* what = nullptr;
        std::size_t count = 0;
    };
    void run(std::size_t count, Call call, void* what);
    void work_loop();
    void take_part(const Batch& batch);

    std::mutex mutex_;
    std::condition_variable start_, finished_;
    Batch batch_;
    std::uint64_t round_ = 0;  // goes up with each batch, so a worker knows that there is a new one
    bool open_ = false;        // whether a worker may still join this round
    std::size_t busy_ = 0;     // workers that have joined it and not finished
    bool stop_ = false;
    std::exception_ptr error_;
    std::size_t error_index_ = 0;
    alignas(64) std::atomic<std::size_t> next_ = 0;  // on a cache line of its own: every thread writes it
    std::vector<std::thread> workers_;
};

}  // namespace engine
