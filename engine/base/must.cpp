#include "engine/base/must.hpp"

#include <cstdlib>
#include <format>
#include <stacktrace>
#include <string>

#include "engine/base/log.hpp"

namespace engine {

void log_call_stack(std::uint16_t leave_out) {
    std::string lines;
    for (const std::stacktrace_entry& call : std::stacktrace::current(static_cast<std::uint16_t>(leave_out + 1))) {
        lines += (lines.empty() ? "" : "\n") + ("    " + std::to_string(call));
    }
    if (!lines.empty()) {
        log_line(LogLevel::error, "program", lines);
    }
}

void end_by_mistake(const char* expression, std::source_location where) {
    log_error("program", "{}:{}: this must be true and is not: {}", where.file_name(), where.line(), expression);
    log_call_stack(1);
    flush_log();
    std::abort();
}

bool tell_mistake(const char* expression, std::atomic<std::size_t>& times, std::source_location where) {
    const std::size_t count = ++times;
    std::size_t next = 1;
    while (next < count) {
        next *= 10;
    }
    if (count == next) {
        log_error("program", "{}:{}: this should be true and is not{}: {}", where.file_name(), where.line(), count > 1 ? std::format(", {} times now", count) : "", expression);
        if (count == 1) {
            log_call_stack(1);
        }
    }
    return false;
}

}  // namespace engine
