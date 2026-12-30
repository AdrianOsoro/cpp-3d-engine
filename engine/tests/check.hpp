// CHECK stops the test with the place and the text of what was not true. throws<Error>(action) says whether it was thrown.
#pragma once

#include <cstdlib>
#include <print>

#define CHECK(condition)                                                              \
    do {                                                                              \
        if (!(condition)) {                                                           \
            std::println(stderr, "{}:{}: failed: {}", __FILE__, __LINE__, #condition); \
            std::exit(1);                                                             \
        }                                                                             \
    } while (false)

// Whether a sanitizer watches every step. All takes ten times as long then, so tests that do the same many times over do it less often: it
// is the kinds of steps that the sanitizers look at, and the numbers are measured in the release build.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
inline constexpr bool kWatched = true;
#else
inline constexpr bool kWatched = false;
#endif

template <typename Error, typename Action>
bool throws(Action action) {
    try {
        action();
    } catch (const Error&) {
        return true;
    }
    return false;
}
