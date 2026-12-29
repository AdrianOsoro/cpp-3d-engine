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
inline thread_local long refuse_after = -1;  // so many requests of this thread succeed and the next one fails; -1: never

inline void* ask(std::size_t bytes) {
    std::size_t before = largest;
    while (bytes > before && !largest.compare_exchange_weak(before, bytes)) {
    }
    if (bytes > kTooMuch || (refuse_after >= 0 && refuse_after-- == 0)) {
        throw std::bad_alloc();
    }
    if (void* const got = std::malloc(bytes == 0 ? 1 : bytes)) {
        return got;
    }
    throw std::bad_alloc();
}

// Not inlined, or GCC sees free() on what came from new, and warns.
[[gnu::noinline]] inline void give_back(void* what) { std::free(what); }

}  // namespace watched_memory

void* operator new(std::size_t bytes) { return watched_memory::ask(bytes); }
void* operator new(std::size_t bytes, const std::nothrow_t&) noexcept {
    try {
        return watched_memory::ask(bytes);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
void operator delete(void* what) noexcept { watched_memory::give_back(what); }
void operator delete(void* what, std::size_t) noexcept { watched_memory::give_back(what); }
