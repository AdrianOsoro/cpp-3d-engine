// The log, and above all what is left of it when the program ends badly. For that the test starts itself as another program.
#include "engine/base/log.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <print>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

#include "engine/base/must.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

fs::path& folder() {  // another one in the other program
    static fs::path path = fs::temp_directory_path() / ("log_test_" + std::to_string(::getpid()));
    return path;
}

std::vector<std::string> lines_of(const fs::path& path) {
    std::ifstream in(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}
bool has(const std::vector<std::string>& lines, std::string_view part) {
    return std::ranges::any_of(lines, [&](const std::string& line) { return line.contains(part); });
}

// All threads at once: each one's lines are there in their order, whole, and none twice.
void test_many_threads() {
    constexpr int kThreads = 8, kEach = 3000;
    fs::path path;
    {
        const LogFile file(folder() / "threads", "test");
        path = file.path();
        CHECK(file.is_open());
        log_from(LogLevel::note);
        std::vector<std::jthread> threads;
        for (int t = 0; t < kThreads; ++t) {
            threads.emplace_back([t] {
                name_this_thread("talker " + std::to_string(t));
                for (int i = 0; i < kEach; ++i) {
                    log_note("count", "{} says {} of {}", t, i, std::string(static_cast<std::size_t>(i % 100), 'x'));
                    log_detail("count", "nobody wants to know this");
                    if (i % 200 == 0) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(3));  // or the ring would be full, see below
                    }
                }
            });
        }
    }
    std::map<int, int> next;
    std::size_t good = 0;
    int left_out = 0;
    for (const std::string& line : lines_of(path)) {
        int t = 0, i = 0;
        if (const std::size_t at = line.find("count"); at != std::string::npos) {
            CHECK(std::sscanf(line.c_str() + at, "count %d says %d of", &t, &i) == 2);
            CHECK(line.contains("talker " + std::to_string(t)) && line.ends_with(std::string(static_cast<std::size_t>(i % 100), 'x')));
            CHECK(i >= next[t]);
            next[t] = i + 1;
            ++good;
        } else if (const std::size_t many = line.find("lines were left out"); many != std::string::npos) {
            int count = 0;
            CHECK(std::sscanf(line.c_str(), "(%d lines", &count) == 1);
            left_out += count;
        }
        CHECK(!line.contains("nobody wants"));
    }
    std::println("{} lines written, {} left out", good, left_out);
    CHECK(good + static_cast<std::size_t>(left_out) == kThreads * kEach && good > 2000);
}

void test_lines() {
    fs::path path;
    {
        const LogFile file(folder() / "lines", "test");
        path = file.path();
        log_note("world", "first\nsecond\n");
        log_note("world", "{}", std::string(3000, 'y'));
        log_note("world", "");
        flush_log();
        CHECK(has(lines_of(path), "second"));
        log_from(LogLevel::error);
        log_note("world", "too quiet");
        log_from(LogLevel::note);
    }
    const auto lines = lines_of(path);
    CHECK(has(lines, "first") && has(lines, "frames") && !has(lines, "too quiet") && lines.back().contains("the end"));
    CHECK(std::ranges::all_of(lines, [](const std::string& line) { return line.size() <= 500 && !line.empty(); }));
    log_note("world", "nobody listens any more");  // must do no harm
    flush_log();
    CHECK(lines_of(path) == lines);
}

void test_files() {
    const fs::path logs = folder() / "files";
    fs::create_directories(logs);
    for (const char* name : {"test 2020-01-01 10.00.00 1.log", "test 2021-01-01 10.00.00 1.log", "test 2022-01-01 10.00.00 1.log", "test 2023-01-01 10.00.00 1.log", "test 2024-01-01 10.00.00 1.log",
                             "other 2019-01-01 10.00.00 1.log", "test notes.txt"}) {
        std::ofstream(logs / name) << "old\n";
    }
    { const LogFile file(logs, "test"); }
    CHECK(!fs::exists(logs / "test 2020-01-01 10.00.00 1.log") && fs::exists(logs / "test 2021-01-01 10.00.00 1.log"));
    CHECK(fs::exists(logs / "other 2019-01-01 10.00.00 1.log") && fs::exists(logs / "test notes.txt"));
    CHECK(std::distance(fs::directory_iterator(logs), fs::directory_iterator()) == 7);
    // No place for a log: the program goes on.
    const LogFile nowhere("/proc/no/such/place", "test");
    CHECK(!nowhere.is_open());
    log_note("world", "goes on");
}

int deep(int from) {  // until the stack is used up
    volatile char room[4096];
    room[0] = static_cast<char>(from);
    return from < 0 ? 0 : deep(from + 1) + room[0];
}

// The part of the other program.
[[noreturn, gnu::noinline]] void end_badly(std::string_view how) {
    const rlimit none{0, 0};
    ::setrlimit(RLIMIT_CORE, &none);
    name_this_thread("frames");
    const LogFile file(folder() / how, "bad");  // as in a main(): std::exit does not take it down
    std::jthread other([] {
        name_this_thread("other");
        for (int i = 0;; ++i) {
            log_note("noise", "{}", i);
            std::this_thread::sleep_for(std::chrono::microseconds(50));
        }
    });
    for (int i = 0; i < 100; ++i) {
        log_note("before", "line {}", i);
    }
    if (how == "segv") {
        volatile std::uintptr_t nowhere = 0x1234;
        *reinterpret_cast<volatile int*>(nowhere) = 1;
    } else if (how == "stack") {
        ::exit(deep(0) == 1 ? 1 : 2);
    } else if (how == "abort") {
        std::abort();
    } else if (how == "sent") {
        ::kill(::getpid(), SIGSEGV);
        std::this_thread::sleep_for(std::chrono::seconds(20));
    } else if (how == "thrown") {
        std::jthread([] { throw std::runtime_error("the moon is missing"); }).join();
    } else if (how == "must") {
        const int two = 2;
        ENGINE_MUST(two + 2 == 5);
    } else if (how == "exit") {
        std::exit(7);
    }
    ::_exit(99);
}

struct End {
    int status = 0;
    std::vector<std::string> lines;
};
End end_of_other(const std::string& how) {
    const pid_t child = ::fork();
    CHECK(child >= 0);
    if (child == 0) {
        const int nowhere = ::open("/dev/null", O_WRONLY);
        ::dup2(nowhere, STDERR_FILENO);
        ::execl("/proc/self/exe", "log_test", how.c_str(), folder().c_str(), nullptr);
        ::_exit(98);
    }
    End end;
    CHECK(::waitpid(child, &end.status, 0) == child);
    for (const auto& entry : fs::directory_iterator(folder() / how)) {
        end.lines = lines_of(entry.path());
    }
    for (int i = 0; i < 100; ++i) {
        CHECK(has(end.lines, "before   line " + std::to_string(i)));
    }
    return end;
}

void test_bad_ends() {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    constexpr bool kWatched = true;  // the sanitizer ends the program in its own way after us
#else
    constexpr bool kWatched = false;
#endif
    const auto by_signal = [&](const End& end, int signal) { return kWatched || (WIFSIGNALED(end.status) && WTERMSIG(end.status) == signal); };
    End end = end_of_other("segv");
    CHECK(by_signal(end, SIGSEGV) && has(end.lines, "ended by SIGSEGV in the thread \"frames\", address 0x1234") && has(end.lines, "that lies in"));
    end = end_of_other("stack");
    CHECK(by_signal(end, SIGSEGV) && has(end.lines, "ended by SIGSEGV"));
    end = end_of_other("sent");
    CHECK(by_signal(end, SIGSEGV) && has(end.lines, "ended by SIGSEGV"));
    end = end_of_other("abort");
    CHECK(by_signal(end, SIGABRT) && has(end.lines, "ended by SIGABRT"));
    end = end_of_other("thrown");
    CHECK(by_signal(end, SIGABRT) && has(end.lines, "nobody caught this: the moon is missing"));
    end = end_of_other("must");
    CHECK(by_signal(end, SIGABRT) && has(end.lines, "log_test.cpp:") && has(end.lines, "this must be true and is not: two + 2 == 5") && has(end.lines, "end_badly"));
    end = end_of_other("exit");
    CHECK(WIFEXITED(end.status) && WEXITSTATUS(end.status) == 7);
}

// Not folded into its caller, or the call stack would not name it.
[[gnu::noinline]] void test_should() {
    fs::path path;
    int seen = 0;
    {
        const LogFile file(folder() / "should", "test");
        path = file.path();
        for (int i = 0; i < 150; ++i) {
            if (!ENGINE_SHOULD(i % 2 == 0)) {
                ++seen;
            }
        }
        CHECK(ENGINE_SHOULD(seen == 75));
    }
    const auto lines = lines_of(path);
    const auto count = std::ranges::count_if(lines, [](const std::string& line) { return line.contains("i % 2 == 0"); });
    CHECK(seen == 75 && count == 2 && has(lines, "10 times now") && has(lines, "test_should"));
}

void measure() {
    const LogFile file(folder() / "time", "test");
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000; ++i) {
        log_note("time", "region {}, {} loaded in {:.1f} ms", i, 3, 4.5);
    }
    std::println("one line: {:.2f} us for whoever says it", std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / 1000);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3) {
        folder() = argv[2];
        end_badly(argv[1]);
    }
    name_this_thread("frames");
    test_many_threads();
    test_lines();
    test_files();
    test_should();
    test_bad_ends();
    measure();
    fs::remove_all(folder());
}
