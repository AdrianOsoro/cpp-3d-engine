// The log, and above all what is left of it when the program ends badly. For that the test starts itself as another program.
#include "engine/base/log.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <print>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <vector>

#include "engine/base/must.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {
std::atomic<int> disk_takes = 0;  // milliseconds for each piece, and the terminal as well
std::atomic<int> shown_by_log = 0, shown_by_others = 0;  // pieces for the terminal, by the thread that wrote them
}  // namespace

// The linker takes this one instead of the system's: a disk and a terminal that may be slow.
extern "C" ssize_t write(int file, const void* bytes, std::size_t length) {
    if (file >= STDERR_FILENO) {
        if (disk_takes > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(disk_takes));
        }
        if (file == STDERR_FILENO) {
            ++(std::string_view(this_thread_name()) == "log" ? shown_by_log : shown_by_others);
            return static_cast<ssize_t>(length);  // nobody needs to see them
        }
    }
    return ::syscall(SYS_write, file, bytes, length);
}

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

// Whether every bracket of a JSON file has its other half. profiler_test reads such files properly.
bool is_whole(const std::vector<std::string>& lines) {
    std::string open;
    bool in_text = false;
    std::size_t pairs = 0;
    for (const std::string& line : lines) {
        for (std::size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '"') {
                in_text = !in_text;
            } else if (in_text) {
                i += line[i] == '\\' ? 1 : 0;
            } else if (line[i] == '{' || line[i] == '[') {
                open += line[i] == '{' ? '}' : ']';
            } else if (line[i] == '}' || line[i] == ']') {
                if (open.empty() || open.back() != line[i]) {
                    return false;
                }
                open.pop_back();
                ++pairs;
            }
        }
    }
    return open.empty() && !in_text && pairs > 0;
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
                        std::this_thread::sleep_for(std::chrono::milliseconds(3));  // or the ring would be full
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
        } else if (const std::size_t many = line.find("lines were lost here"); many != std::string::npos) {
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

// An error ends the game, and main() catches it: to the log that looks like any other end, so it must not say that all was well.
void test_end_after_an_error() {
    fs::path path;
    try {
        const LogFile file(folder() / "caught", "test");
        path = file.path();
        try {
            throw std::runtime_error("the graphics card is lost");
        } catch (const std::exception& error) {
            log_error("program", "{}", error.what());
        }
    } catch (...) {
        CHECK(false);
    }
    const std::vector<std::string> lines = lines_of(path);
    CHECK(has(lines, "the graphics card is lost") && lines.back().ends_with("the end of the log"));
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
    if (how.ends_with("_traced")) {
        // Someone who was there first, such as a profiler, has something to write as well.
        static const fs::path own = folder() / how.substr(0, how.size() - std::string_view("_traced").size());
        std::set_terminate([] {
            bool log_is_ready = false;  // or its last words would have to wait for whatever is done here
            for (const auto& entry : fs::directory_iterator(own)) {
                log_is_ready = log_is_ready || has(lines_of(entry.path()), "ERROR");
            }
            disk_takes = 0;  // this one has another disk
            std::ofstream(folder() / "trace.txt") << (std::current_exception() ? "an exception" : "no exception") << (log_is_ready ? ", after the log" : ", before the log");
            std::abort();
        });
        how.remove_suffix(std::string_view("_traced").size());
    } else if (how.ends_with("_profiled")) {  // as a game does it
        profiler::write_when_crashing(folder() / "crash.json");
        how.remove_suffix(std::string_view("_profiled").size());
    }
    const Timed timed("what was going on");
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
    if (how == "stuck") {  // the disk answers no more
        flush_log();
        disk_takes = 1'000'000;
        log_note("stuck", "this never arrives");  // so that there is something to wait for already
        ENGINE_MUST(how.empty());
    } else if (how == "segv") {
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
End end_of_other(const std::string& how, const std::string& more = "") {
    const pid_t child = ::fork();
    CHECK(child >= 0);
    if (child == 0) {
        const int nowhere = ::open("/dev/null", O_WRONLY);
        ::dup2(nowhere, STDERR_FILENO);
        ::execl("/proc/self/exe", "log_test", (how + more).c_str(), folder().c_str(), nullptr);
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
    // Whoever had a handler before the log gets its turn, and the reason is told once.
    for (const auto& [how, reason, seen] : {std::tuple{"thrown", "nobody caught this", "an exception"}, std::tuple{"must", "this must be true", "no exception"}}) {
        fs::remove_all(folder() / how);
        end = end_of_other(how, "_traced");
        CHECK(by_signal(end, SIGABRT) && std::ranges::count_if(end.lines, [&](const std::string& line) { return line.contains("ERROR") && line.contains("program"); }) == 1 && has(end.lines, reason));
        CHECK(has(lines_of(folder() / "trace.txt"), std::string(seen) + ", after the log"));
        fs::remove(folder() / "trace.txt");
#if ENGINE_PROFILER
        fs::remove_all(folder() / how);
        end = end_of_other(how, "_profiled");
        CHECK(by_signal(end, SIGABRT) && has(end.lines, reason));
        const auto trace = lines_of(folder() / "crash.json");
        CHECK(has(trace, "what was going on") && is_whole(trace));
        fs::remove(folder() / "crash.json");
#endif
    }
    // A disk that hangs keeps nobody else from having a turn.
    const auto begin = std::chrono::steady_clock::now();
    end = end_of_other("stuck", "_traced");
    CHECK(by_signal(end, SIGABRT) && has(lines_of(folder() / "trace.txt"), "no exception, before the log"));
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(18));  // 10 for all waits together, and what a busy computer adds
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

double microseconds(const auto& what) {
    const auto begin = std::chrono::steady_clock::now();
    what();
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
}

// How often this thread gave up the processor by itself, because it had to wait for something. Unlike a time, this does not
// depend on what else the machine has to do.
long waits_of_this_thread() {
    rusage used{};
    CHECK(::getrusage(RUSAGE_THREAD, &used) == 0);
    return used.ru_nvcsw;
}

// In the call stack only if it is not folded into its caller, and if its last call does not become a jump.
[[gnu::noinline]] bool makes_a_mistake(int i) {
    const volatile bool right = ENGINE_SHOULD(i < 0);
    return right;
}

// The disk and the terminal are as slow as can be, and far more is said than there is room for: whoever says it never waits and
// asks nothing of the heap, errors are lost last, and the log tells how many lines are missing, and where.
void test_never_waits() {
    constexpr int kNotes = 4000, kErrors = 100, kPlaces = 2048, kForErrors = 256;
    constexpr double kLongestCall = 50'000;  // microseconds; one wait for the disk would be four times that
    const std::string name = "a name that is too long for a short string";
    fs::path path;
    std::vector<double> took;
    took.reserve(kNotes + kErrors + 1);
    {
        const LogFile file(folder() / "slow", "test");
        path = file.path();
        log_note("slow", "the first line gives this thread its name");
        CHECK(makes_a_mistake(-1) && microseconds([] { log_call_stack(); }) > 0);  // the first call stack loads a library
        flush_log(std::chrono::seconds(60));
        shown_by_others = 0;
        shown_by_log = 0;
        disk_takes = 200;
        const long waits = waits_of_this_thread();
        heap::Meter meter;
        for (int i = 0; i < kNotes; ++i) {
            took.push_back(microseconds([&] { log_note("slow", "note {} of {}, {:.1f} ms", i, name, 4.5); }));
        }
        for (int i = 0; i < kErrors; ++i) {
            took.push_back(microseconds([&] { log_error("slow", "error {} of {}", i, name); }));
        }
        took.push_back(microseconds([] { makes_a_mistake(1); }));
        const heap::Count asked = meter.next_frame();
        const long waited = waits_of_this_thread() - waits;
        disk_takes = 0;
        log_error("slow", "after all others");
        std::ranges::sort(took);
        std::println("one line: {:.2f} us for whoever says it, one in a hundred over {:.2f} us, longest {:.1f} us; {} waits, heap asked {} times", took[took.size() / 2], took[took.size() - took.size() / 100], took.back(), waited, asked.asked);
        CHECK(asked.asked == 0 && asked.given_back == 0);
        CHECK(took.back() < kLongestCall);
#if !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)  // they wait themselves now and then
        CHECK(waited == 0);
#endif
    }
    int notes = 0, errors = 0, lost = 0;
    const auto lines = lines_of(path);
    for (const std::string& line : lines) {
        int number = 0;
        if (const std::size_t at = line.find("note "); at != std::string::npos && std::sscanf(line.c_str() + line.find("slow "), "slow note %d", &number) == 1) {
            CHECK(number == notes + lost);  // those that are missing are missing just here
            ++notes;
        } else if (line.contains("slow     error")) {
            CHECK(line.contains(std::format("error {} of", errors)));
            ++errors;
        } else if (std::sscanf(line.c_str(), "(%d lines were lost here", &number) == 1) {
            CHECK(errors == 0);  // all errors had room
            lost += number;
        }
    }
    std::println("{} notes written, {} lost, {} errors written", notes, lost, errors);
    CHECK(notes + lost == kNotes && errors == kErrors);
    CHECK(notes >= kPlaces - kForErrors - 2 && notes <= kPlaces - kForErrors + 10);
    CHECK(has(lines, "this should be true and is not: i < 0") && has(lines, "makes_a_mistake") && has(lines, "after all others"));
    CHECK(shown_by_others == 0 && shown_by_log >= kErrors);
}

// When even the errors have no room: they are counted like all others.
void test_too_many_errors() {
    constexpr int kErrors = 5000;
    fs::path path;
    {
        const LogFile file(folder() / "errors", "test");
        path = file.path();
        disk_takes = 200;
        for (int i = 0; i < kErrors; ++i) {
            log_error("many", "error {}", i);
        }
        disk_takes = 0;
    }
    int errors = 0, lost = 0;
    for (const std::string& line : lines_of(path)) {
        int number = 0;
        if (std::sscanf(line.c_str(), "(%d lines were lost here", &number) == 1) {
            lost += number;
        }
        errors += line.contains("many     error") ? 1 : 0;
    }
    CHECK(errors + lost == kErrors && errors >= 2040 && lost > 0);
}

void test_long_text() {
    fs::path path;
    {
        const LogFile file(folder() / "long", "test");
        path = file.path();
        log_note("long", "{}\n{}", std::string(600, 'a'), "the second line");  // more than fits without the heap
        log_note(std::string(1000, 'c'), "a long category");
    }
    CHECK(has(lines_of(path), "the second line") && has(lines_of(path), "a long category"));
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
    test_end_after_an_error();
    test_files();
    test_should();
    test_bad_ends();
    test_never_waits();
    test_too_many_errors();
    test_long_text();
    fs::remove_all(folder());
}
