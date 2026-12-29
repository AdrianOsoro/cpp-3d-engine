// Refuses memory to a test, to see whether the program goes on, and says how large the largest single request was. Only for programs
// that link `engine_measure_refusing` instead of `engine_measure`: it counts in the same way, but its new and delete are always its
// own, because a sanitizer's cannot be made to refuse.
#pragma once

#include <atomic>
#include <cstddef>

namespace engine::heap {

inline constexpr std::size_t kTooMuch = 1'000'000'000;  // bytes, always refused, so that a mistake ends a test and not the computer
inline constinit std::atomic<std::size_t> largest = 0;
inline constinit std::atomic<bool> stays_out = false;   // once a request was refused through refuse_after, all others are, on all threads
inline constinit std::atomic<bool> none_left = false;   // it has come to that
inline constinit thread_local long refuse_after = -1;  // so many requests of this thread succeed and the next one fails; -1: never

}  // namespace engine::heap
