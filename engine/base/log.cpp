#include "engine/base/log.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cstdlib>
#include <ctime>
#include <memory_resource>
#include <stacktrace>
#include <system_error>
#include <thread>
#include <vector>

#include "engine/base/log_end.hpp"
#include "engine/base/log_ring.hpp"
#include "engine/base/must.hpp"
#include "engine/base/thread_name.hpp"

namespace engine {

using namespace logging;

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

void write_until_stopped() {
    name_this_thread("log");
    Ring& all = ring();
    while (true) {
        const std::uint64_t seen = all.said.load();
        if (!all.writing.exchange(true)) {
            const bool important = take_out(all, false);
            all.writing = false;
            if (important) {
                ::fdatasync(all.file);
            }
        }
        if (all.written.load() == all.said.load()) {
            if (all.stop) {
                return;
            }
            all.said.wait(seen);
        } else {
            std::this_thread::yield();  // for a line that is being said
        }
    }
}

tm local_time(timespec& now) {
    ::clock_gettime(CLOCK_REALTIME, &now);
    tm local{};
    ::localtime_r(&now.tv_sec, &local);
    return local;
}

std::string date(const char* how) {
    timespec now{};
    const tm local = local_time(now);
    std::array<char, 64> text{};
    return std::string(text.data(), std::strftime(text.data(), text.size(), how, &local));
}

// Finds a place and lets `fill` write into it. Never waits: if there is no room, the line is lost and counted.
template <typename Fill>
bool say(Ring& all, bool is_error, const Fill& fill) {
    const std::uint64_t room = is_error ? kLines : kLines - kForErrors;
    std::uint64_t number = all.said.load();
    while (true) {
        const std::uint64_t written = all.written.load();
        if (number >= written && number - written >= room) {
            ++all.lost;
            return false;
        }
        Line& place = all.lines[number % kLines];
        // Another turn: others were faster, and `number` is out of date.
        if (place.turn.load(std::memory_order_acquire) == number) {
            if (all.said.compare_exchange_weak(number, number + 1)) {
                place.lost_before = all.lost.exchange(0);
                place.calls = 0;
                fill(place);
                place.turn.store(number + 1, std::memory_order_release);
                all.said.notify_one();
                return true;
            }
        } else {
            number = all.said.load();
        }
    }
}

// Of the logs that begin with this name the newest are kept, `kept` with this one.
void remove_older(const fs::path& folder, const std::string& begins, std::size_t kept, const fs::path& this_one) {
    std::error_code problem;
    // The names begin with the time, so their order is that of their age.
    std::vector<fs::path> files;
    for (fs::directory_iterator at(folder, problem), end; !problem && at != end; at.increment(problem)) {
        if (const std::string name = at->path().filename().string(); name.starts_with(begins) && name.ends_with(".log")) {
            files.push_back(at->path());
        }
    }
    std::ranges::sort(files);
    for (std::size_t i = 0; i + std::max<std::size_t>(kept, 1) < files.size(); ++i) {
        if (files[i] != this_one) {
            fs::remove(files[i], problem);
        }
    }
}

}  // namespace

void log_from(LogLevel lowest) { ring().lowest = lowest; }
bool is_logged(LogLevel level) { return level >= ring().lowest.load(std::memory_order_relaxed); }

void log_line(LogLevel level, std::string_view category, std::string_view text) {
    Ring& all = ring();
    if (!is_logged(level)) {
        return;
    }
    constexpr std::array kNames{"detail ", "note   ", "WARNING", "ERROR  "};
    const bool important = level >= LogLevel::warning, to_file = all.file.load(std::memory_order_relaxed) >= 0;
    if (!important && !to_file) {
        return;
    }
    timespec now{};
    const tm local = local_time(now);
    const char* const thread = this_thread_name();
    category = category.substr(0, kLongest / 4);  // or there would be no room for the text
    while (true) {
        const std::string_view part = text.substr(0, text.find('\n'));
        if (to_file) {
            say(all, level == LogLevel::error, [&](Line& line) {
                char* const begin = line.text.data();
                char* at = std::format_to_n(begin, kLongest / 4, "{:02}:{:02}:{:02}.{:03} {} {:15} ", local.tm_hour, local.tm_min, local.tm_sec, now.tv_nsec / 1'000'000, kNames[static_cast<std::size_t>(level)], thread).out;
                line.category_at = static_cast<std::uint16_t>(at - begin);
                line.category_length = static_cast<std::uint16_t>(category.size());
                at = std::format_to(at, "{:8} ", category);
                line.text_at = static_cast<std::uint16_t>(at - begin);
                at = std::ranges::copy(part.substr(0, kLongest - line.text_at), at).out;
                *at++ = '\n';
                line.length = static_cast<std::uint16_t>(at - begin);
                line.important = important;
            });
        } else {
            const std::string shown = std::format("{}: {}\n", category, part);
            write_all(STDERR_FILENO, shown.data(), shown.size());
        }
        if (part.size() + 1 >= text.size()) {
            return;
        }
        text.remove_prefix(part.size() + 1);
    }
}

void log_call_stack(std::uint16_t leave_out) {
    std::array<std::byte, 2 * kMostCalls * sizeof(std::stacktrace_entry)> room;
    std::pmr::monotonic_buffer_resource memory(room.data(), room.size());
    const auto calls = std::pmr::stacktrace::current(leave_out + 1U, kMostCalls, &memory);
    std::array<std::uintptr_t, kMostCalls> addresses{};
    std::ranges::transform(calls, addresses.begin(), [](const std::stacktrace_entry& call) { return std::bit_cast<std::uintptr_t>(call); });
    if (calls.empty()) {
        return;
    }
    Ring& all = ring();
    if (all.file.load() < 0) {
        for (const std::stacktrace_entry& call : calls) {
            const std::string text = "    " + std::to_string(call) + "\n";
            write_all(STDERR_FILENO, text.data(), text.size());
        }
        return;
    }
    say(all, true, [&](Line& line) {
        line.addresses = addresses;
        line.calls = static_cast<std::uint16_t>(calls.size());
        line.important = true;
    });
}

void flush_log(std::chrono::milliseconds longest) {
    Ring& all = ring();
    const std::uint64_t said = all.said.load();
    const auto end = std::chrono::steady_clock::now() + longest;
    while (all.file.load() >= 0 && all.written.load() < said && std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(1ms);
    }
}

LogFile::LogFile(const fs::path& folder, std::string_view program, std::size_t kept) {
    Ring& all = ring();
    ENGINE_MUST(all.file.load() < 0);  // one at a time
    const std::string begins = std::string(program) + " ";
    std::error_code problem;
    fs::create_directories(folder, problem);
    path_ = folder / (begins + date("%Y-%m-%d %H.%M.%S") + " " + std::to_string(::getpid()) + ".log");
    const int file = ::open(path_.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (file < 0) {
        log_line(LogLevel::warning, "log", "cannot write " + path_.string() + ": " + std::system_category().message(errno));
        return;
    }
    remove_older(folder, begins, kept, path_);

    all.file = file;
    all.stop = false;
    try {
        all.writer = std::thread(write_until_stopped);
    } catch (const std::system_error&) {
        all.file = -1;  // from here on the terminal is told, as without a log
        ::close(file);
        fs::remove(path_, problem);
        log_line(LogLevel::warning, "log", "there will be none: the system gives no more threads");
        return;
    }
    open_ = true;
    catch_the_end();
    static const int at_exit = std::atexit([] { flush_log(); });  // for whoever leaves by std::exit
    static_cast<void>(at_exit);
    log_line(LogLevel::note, "log", begins + "begins, " + date("%Y-%m-%d %H:%M"));
}

// NOLINTNEXTLINE(bugprone-exception-escape): if even this goes wrong there is nobody left to tell
LogFile::~LogFile() {
    if (!open_) {
        return;
    }
    leave_the_end_alone();
    Ring& all = ring();
    flush_log(10s);  // makes room, or the last line could be lost
    all.lowest = std::min(all.lowest.load(), LogLevel::note);  // this is always said
    all.stop = true;
    log_line(LogLevel::note, "log", "the end of the log");  // wakes the writer as well
    all.writer.join();
    take_out(all, false);  // what was said after the writer had looked for the last time
    ::fdatasync(all.file);
    ::close(all.file.exchange(-1));
}

}  // namespace engine
