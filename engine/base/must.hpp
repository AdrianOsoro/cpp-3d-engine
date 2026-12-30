// For mistakes of the program itself, not for what a player, a file or a disk can do: those throw exceptions. Both are checked
// in every build.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <source_location>

namespace engine {

// Goes on only if this is true. Otherwise the log says what was not true, where, and who called whom, and the program ends: from
// here on nothing it does could be trusted, least of all what it saves.
#define ENGINE_MUST(...) (static_cast<bool>(__VA_ARGS__) ? static_cast<void>(0) : ::engine::end_by_mistake(#__VA_ARGS__))

// The same for mistakes that the program can live with:  if (!ENGINE_SHOULD(found)) { return; }
// Each place tells the first time, with who called whom, and then only at the 10th, 100th, 1000th ... time.
#define ENGINE_SHOULD(...)                                                                                   \
    (static_cast<bool>(__VA_ARGS__) || ::engine::tell_mistake(#__VA_ARGS__, []() -> std::atomic<std::size_t>& { \
         static std::atomic<std::size_t> times = 0;                                                          \
         return times;                                                                                       \
     }()))

// [[gnu::noinline]]: these leave themselves out of the call stack by counting calls, so none may be folded into its caller, as happens
// when the compiler sees all files at once (preset "ship").
[[noreturn, gnu::noinline]] void end_by_mistake(const char* expression, std::source_location where = std::source_location::current());
[[gnu::noinline]] bool tell_mistake(const char* expression, std::atomic<std::size_t>& times, std::source_location where = std::source_location::current());  // false

[[gnu::noinline]] void log_call_stack(std::uint16_t leave_out = 0);  // the innermost so many are left out

}  // namespace engine
