// Watches every request for memory in a test program: the largest single one, and what is held in all. It can also refuse
// one, to see whether the program goes on. Include it in one .cpp file only, because it replaces new and delete.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>

namespace watched_memory {

inline constexpr std::size_t kTooMuch = 1'000'000'000;  // refused, so that a mistake ends a test and not the computer
inline std::atomic<std::size_t> largest = 0;
inline std::atomic<bool> stays_out = false;    // once a request was refused through refuse_after, all others are, on all threads
inline std::atomic<bool> none_left = false;
inline thread_local long refuse_after = -1;  // so many requests of this thread succeed and the next one fails; -1: never

inline void* ask(std::size_t bytes) {
    std::size_t before = largest;
    while (bytes > before && !largest.compare_exchange_weak(before, bytes)) {
    }
    const bool refused = refuse_after >= 0 && refuse_after-- == 0;
    if (refused && stays_out) {
        none_left = true;
    }
    if (bytes > kTooMuch || refused || none_left) {
        throw std::bad_alloc();
    }
    if (void* const got = std::malloc(bytes == 0 ? 1 : bytes)) {
        return got;
    }
    throw std::bad_alloc();
}

}  // namespace watched_memory

// None is inlined, or gcc sees only free() of a pair and warns that it does not fit.
[[gnu::noinline]] void* operator new(std::size_t bytes) { return watched_memory::ask(bytes); }
[[gnu::noinline]] void* operator new(std::size_t bytes, const std::nothrow_t&) noexcept {
    try {
        return watched_memory::ask(bytes);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
[[gnu::noinline]] void operator delete(void* what) noexcept { std::free(what); }
[[gnu::noinline]] void operator delete(void* what, std::size_t) noexcept { std::free(what); }
