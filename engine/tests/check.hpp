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

template <typename Error, typename Action>
bool throws(Action action) {
    try {
        action();
    } catch (const Error&) {
        return true;
    }
    return false;
}
