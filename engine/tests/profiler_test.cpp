// The rings of the profiler: what they cost, that nothing in them is wrong while others write, and that they find the part of
// a frame that took too long.
#include "engine/base/profiler.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <print>
#include <stdexcept>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/watched_memory.hpp"

using namespace engine;

namespace {

void work(double milliseconds) {
    for (const Stopwatch watch; watch.milliseconds() < milliseconds;) {
    }
}

struct Span {
    std::string name;
    int thread = 0;
    double start = 0, length = 0;
};
struct Trace {
    std::vector<Span> spans;
    std::map<int, std::string> threads;
    std::vector<Span> of(std::string_view name) const {
        std::vector<Span> out;
        std::ranges::copy_if(spans, std::back_inserter(out), [&](const Span& span) { return span.name == name; });
        return out;
    }
};
// Reads the file as strictly as a browser would, one thing on a line.
Trace read(const std::string& text) {
    Trace out;
    std::size_t lines = 0;
    CHECK(text.starts_with("{\"displayTimeUnit\":\"ms\",\"traceEvents\":[\n") && text.ends_with("}\n]}\n"));
    for (std::size_t at = text.find('\n') + 1, end = 0; (end = text.find('\n', at)) != text.npos; at = end + 1) {
        std::string line = text.substr(at, end - at);
        if (line == "]}") {
            CHECK(end + 1 == text.size());
            break;
        }
        const bool last = text.compare(end, 3, "\n]}") == 0;
        CHECK(last != line.ends_with(','));
        ++lines;
        char name[100] = {};
        int thread = 0, used = 0;
        double start = 0, length = 0;
        if (std::sscanf(line.c_str(), R"({"name":"%99[^"]","ph":"X","pid":1,"tid":%d,"ts":%lf,"dur":%lf}%n)", name, &thread, &start, &length, &used) == 4 && used > 0) {
            CHECK(length >= 0 && start >= -1);
            out.spans.push_back({name, thread, start / 1000, length / 1000});
        } else {
            CHECK(std::sscanf(line.c_str(), R"({"name":"thread_name","ph":"M","pid":1,"tid":%d,"args":{"name":"%99[^"]"}}%n)", &thread, name, &used) == 2 || line.contains("process_name"));
            out.threads[thread] = name;
        }
    }
    CHECK(lines > 0);
    return out;
}

// A clock that the test sets itself, so that it knows how long everything took, however busy the computer is.
class SetClock {
public:
    void begin(profiler::Name name) { profiler::this_ring().write(name.text(), now); }
    void end() { profiler::this_ring().write(nullptr, now); }
    void pass(double milliseconds) { now += static_cast<std::uint64_t>(milliseconds / 1000 / tick_); }
    std::uint64_t now = profiler::ticks();

private:
    double tick_ = profiler::seconds_of_a_tick();
};
bool near(double a, double b) { return std::abs(a - b) < 0.01 * b; }  // how long a tick is, is measured, and a little better each time

void test_nesting() {
    name_this_thread("nesting");
    SetClock clock;
    clock.begin("outer");
    clock.pass(2);
    clock.begin("inner");
    clock.pass(3);
    clock.end();
    clock.pass(1);
    clock.end();
    clock.begin("still open");
    clock.pass(4);
    const Trace trace = read(profiler::trace(profiler::kKept, clock.now));
    const std::vector<Span> outer = trace.of("outer"), inner = trace.of("inner"), unfinished = trace.of("still open");
    CHECK(outer.size() == 1 && inner.size() == 1 && unfinished.size() == 1);
    CHECK(near(outer[0].length, 6) && near(inner[0].length, 3) && near(unfinished[0].length, 4));
    CHECK(near(inner[0].start - outer[0].start, 2) && near(unfinished[0].start - outer[0].start, 6));
    CHECK(trace.threads.at(outer[0].thread) == "nesting");
    // Only the time that was asked for.
    clock.pass(30);
    clock.begin("late");
    clock.pass(1);
    clock.end();
    const Trace end = read(profiler::trace(0.02, clock.now));
    CHECK(end.of("outer").empty() && end.of("late").size() == 1 && end.of("still open").size() == 1 && near(end.of("still open")[0].length, 20));
}

// The thread is interrupted between the counter and the clock in all tries but one. A tick is a nanosecond here, so both must
// say the same.
void test_interrupted_reading() {
    std::uint64_t now = 1'000'000;
    std::size_t tries = 0;
    const std::array<std::uint64_t, 5> halts{5'000'000, 70'000, 20, 900'000, 3000};
    const profiler::Moment read = profiler::moment([&] { return now; },
                                                   [&] {
                                                       now += halts.at(tries++);
                                                       return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(now));
                                                   });
    const auto clock = std::chrono::duration_cast<std::chrono::nanoseconds>(read.time.time_since_epoch()).count();
    CHECK(tries == 5 && std::abs(static_cast<double>(clock) - static_cast<double>(read.ticks)) <= 20);
}

// The true clock is behind all this: what surely lasted a while is not shorter in the file.
void test_true_clock() {
    {
        const Timed timed("five milliseconds");
        work(5);
    }
    const std::vector<Span> spans = read(profiler::trace()).of("five milliseconds");
    CHECK(spans.size() == 1 && spans[0].length > 4.9);
}

// Every thread that works for others is in the file under its name, and so is one that has ended.
void test_threads() {
    {
        Jobs jobs(4);
        jobs.for_each(64, [](std::size_t) {
            const Timed timed("a job");
            work(0.2);
        });
        Errands errands(2);
        std::atomic<int> done = 0;
        for (int i = 0; i < 8; ++i) {
            errands.send([&done] {
                {
                    const Timed timed("an errand");
                    work(1);
                }
                ++done;
            });
        }
        for (const Stopwatch watch; done < 8;) {
            CHECK(watch.seconds() < 300);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    const Trace trace = read(profiler::trace());
    CHECK(trace.of("a job").size() == 64);
    for (const Span& span : trace.of("a job")) {
        CHECK(trace.threads.at(span.thread).starts_with("jobs") || trace.threads.at(span.thread) == "frames");
    }
    CHECK(trace.of("an errand").size() == 8);
    for (const Span& span : trace.of("an errand")) {
        CHECK(trace.threads.at(span.thread).starts_with("errands"));
    }
}

// One writes as fast as it can, far more than the ring holds, while another reads: no scope may come out mixed up.
void test_reading_while_writing() {
    std::atomic<bool> stop = false;
    std::jthread writer([&] {
        name_this_thread("writer");
        while (!stop) {
            for (int i = 0; i < 20'000; ++i) {  // nearly the whole ring at once
                const Timed a("first");
                const Timed b("second");
                const Timed c("third");
            }
            // A reader that is interrupted while it copies would otherwise find all of it written over, every time.
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    std::size_t seen = 0;
    const Stopwatch since_start;
    for (int i = 0; i < 12 || seen <= 1000; ++i) {  // on a busy computer the writer may not get its turn at once
        CHECK(since_start.seconds() < 300);
        work(10);
        const Trace trace = read(profiler::trace());
        std::vector<Span> spans = trace.spans;
        std::erase_if(spans, [&](const Span& span) { return trace.threads.at(span.thread) != "writer"; });
        seen += spans.size();
        CHECK(spans.size() <= profiler::Ring::kSize / 2 + 3);
        for (const Span& span : spans) {
            CHECK(span.name == "first" || span.name == "second" || span.name == "third");
        }
        // In the order in which they ended: third, second, first.
        for (std::size_t n = 3; n + 6 < spans.size(); ++n) {  // at both ends some are cut in half
            CHECK((spans[n].name == "third") == (spans[n + 1].name == "second"));
            CHECK(spans[n].start + spans[n].length <= spans[n + 1].start + spans[n + 1].length + 0.001);
        }
    }
    stop = true;
}

void test_culprit() {
    CHECK(!profiler::slowest_within("nothing of this name"));
    SetClock clock;
    for (int i = 0; i < 3; ++i) {
        clock.begin("frame");
        clock.pass(1);
        clock.begin("harmless");
        clock.pass(2);
        for (int part = 0; i == 1 && part < 4; ++part) {  // no single one is long
            clock.begin("the culprit");
            clock.pass(1.5);
            clock.end();
        }
        clock.end();
        if (i == 2) {
            const auto found = profiler::slowest_within("frame");  // the last one that is whole
            CHECK(found && found->name == "the culprit" && near(found->seconds, 0.006) && near(found->of, 0.009));
        }
        clock.end();
    }
    const auto last = profiler::slowest_within("frame");
    CHECK(last && last->name == "harmless" && near(last->seconds, 0.002) && near(last->of, 0.003));

    profiler::SlowFrames slow(0.033, 1, 2);
    CHECK(!slow.is_worth_a_file(0.5));  // at the start all is slow
    for (int i = 0; i < 100; ++i) {
        CHECK(!slow.is_worth_a_file(0.016));
    }
    CHECK(slow.is_worth_a_file(0.05) && !slow.is_worth_a_file(0.05));
    CHECK(!slow.is_worth_a_file(1) && slow.is_worth_a_file(0.2) && !slow.is_worth_a_file(2) && !slow.is_worth_a_file(2));

    profiler::SlowFrames slow_screen(0.033, 1, 1);  // 24 pictures a second
    for (int i = 0; i < 100; ++i) {
        CHECK(!slow_screen.is_worth_a_file(1 / 24.0, 1 / 24.0));
    }
    CHECK(slow_screen.is_worth_a_file(2 / 24.0, 1 / 24.0));
}

// A program that dies of an exception leaves its file behind.
void test_crash() {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / ("profiler_test_" + std::to_string(getpid()) + ".json");
    std::fflush(stdout);
    const pid_t child = fork();
    if (child == 0) {
        std::freopen("/dev/null", "w", stderr);
        profiler::write_when_crashing(path);
        const Timed timed("the last thing");
        std::thread([] { throw std::runtime_error("nobody catches this"); }).join();
    }
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child && !(WIFEXITED(status) && WEXITSTATUS(status) == 0));
    std::ifstream file(path);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    CHECK(read(text).of("the last thing").size() == 1);
    std::filesystem::remove(path);
}

// The exception that nobody catches comes from the profiler itself, in the middle of writing, while it holds its own lock. The
// program must end all the same.
void test_crash_within() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("profiler_test_" + std::to_string(getpid()));
    std::filesystem::create_directories(folder);
    std::vector<pid_t> children;  // side by side, for each waits a few seconds for a file that cannot come
    for (const bool stays_out : {false, true}) {  // the memory is there again for the handler, or it is not
        for (long after = 0; after < 40; after += 3) {
            std::fflush(stdout);
            const pid_t child = fork();
            if (child == 0) {
                std::freopen("/dev/null", "w", stderr);
                alarm(150);  // ends it if it waits for ever
                profiler::write_when_crashing(folder / (std::to_string(getpid()) + ".json"));
                const Timed timed("the last thing");
                std::vector<std::jthread> others;  // the last one of them crashes while the first one does
                for (int i = 0; i < 2; ++i) {
                    others.emplace_back([after, stays_out, i] {
                        std::this_thread::sleep_for(std::chrono::milliseconds(5 * i));
                        watched_memory::stays_out = stays_out;
                        watched_memory::refuse_after = after;
                        profiler::trace();
                        watched_memory::refuse_after = -1;
                    });
                }
                others.clear();
                _exit(0);
            }
            CHECK(child > 0);
            children.push_back(child);
        }
    }
    int in_the_middle = 0;
    for (const pid_t child : children) {
        int status = 0;
        CHECK(waitpid(child, &status, 0) == child);
        CHECK(!(WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM));
        in_the_middle += WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
    }
    int whole = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() == ".json") {
            std::ifstream file(entry.path());
            read({std::istreambuf_iterator<char>(file), {}});  // no file is cut off
            ++whole;
        }
    }
    std::filesystem::remove_all(folder);
    std::println("{} crashes while the profiler was writing, {} files", in_the_middle, whole);
    CHECK(in_the_middle > 4);
}

// Something small that the compiler cannot leave out, with a scope round it or without.
enum class What { scope, no_scope, two_ticks };
template <What kWhat>
double nanoseconds() {
    constexpr int kRounds = 200'000;
    const Stopwatch watch;
    for (int i = 0; i < kRounds; ++i) {
        const TimedIf<kWhat == What::scope> timed("cost");
        const std::uint64_t now = kWhat == What::two_ticks ? profiler::ticks() + profiler::ticks() : 0;
        asm volatile("" : : "r"(i), "r"(now) : "memory");
    }
    return watch.seconds() / kRounds * 1e9;
}
void test_cost() {
    double with = std::numeric_limits<double>::infinity(), without = with, ticks = with;
    // How many nanoseconds it is depends on the computer and on what else runs there. But it must not be much more than reading the
    // counter at both ends, and nothing if it is compiled away. Others use the processor too, so the quickest of many tries
    // counts, and all three take turns.
    const auto cheap = [&] { return with < 4 * ticks && without < with / 4; };
    for (int attempt = 0; attempt < 30 || (attempt < 1000 && !cheap()); ++attempt) {
        with = std::min(with, nanoseconds<What::scope>());
        without = std::min(without, nanoseconds<What::no_scope>());
        ticks = std::min(ticks, nanoseconds<What::two_ticks>());
#if !defined(NDEBUG) || defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
        if (attempt >= 29) {
            break;  // here it costs what it costs
        }
#endif
    }
    std::println("a scope costs {:.1f} ns, {:.1f} ns when it is compiled away; to read the counter twice costs {:.1f} ns", with, without, ticks);
#if defined(NDEBUG) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
    CHECK(cheap());
#endif
    CHECK(sizeof(TimedIf<false>) == 1);
}

}  // namespace

int main() {
    name_this_thread("frames");
    test_true_clock();
    test_interrupted_reading();
    std::jthread(test_nesting).join();  // a thread of its own: the clock that is set runs ahead of the true one
    std::jthread(test_culprit).join();
    test_threads();
    test_cost();
    test_reading_while_writing();
    test_crash();
    test_crash_within();
}
