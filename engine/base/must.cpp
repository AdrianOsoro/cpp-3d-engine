#include "engine/base/must.hpp"

#include <chrono>
#include <cstdlib>

#include "engine/base/log.hpp"

namespace engine {

namespace {
using namespace std::chrono_literals;
constexpr auto kAtTheEnd = 10s;  // the program ends anyway, so its last words may take their time
}  // namespace

void end_by_mistake(const char* expression, std::source_location where) {
    flush_log(kAtTheEnd);  // makes room for what follows
    log_error("program", "{}:{}: this must be true and is not: {}", where.file_name(), where.line(), expression);
    log_call_stack(1);
    flush_log(kAtTheEnd);
    std::abort();
}

bool tell_mistake(const char* expression, std::atomic<std::size_t>& times, std::source_location where) {
    const std::size_t count = ++times;
    std::size_t next = 1;
    while (next < count) {
        next *= 10;
    }
    if (count == next) {
        if (count > 1) {
            log_error("program", "{}:{}: this should be true and is not, {} times now: {}", where.file_name(), where.line(), count, expression);
        } else {
            log_error("program", "{}:{}: this should be true and is not: {}", where.file_name(), where.line(), expression);
            log_call_stack(1);
        }
    }
    return false;
}

}  // namespace engine
