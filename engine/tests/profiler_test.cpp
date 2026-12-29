// The rings of the profiler: what they cost, that nothing in them is wrong while others write, and that they find the part of
// a frame that took too long.
#include "engine/base/profiler.hpp"

#include <algorithm>
#include <chrono>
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

void test_nesting() {
    name_this_thread("frames");
    {
        const Timed outer("outer");
        work(2);
        {
            const Timed inner("inner");
            work(3);
        }
        work(1);
    }
    const Timed open("still open");
    work(1);
    const Trace trace = read(profiler::trace());
    const std::vector<Span> outer = trace.of("outer"), inner = trace.of("inner"), unfinished = trace.of("still open");
    CHECK(outer.size() == 1 && inner.size() == 1 && unfinished.size() == 1);
    CHECK(outer[0].length > 5.9 && inner[0].length > 2.9 && inner[0].length < outer[0].length - 2.5 && unfinished[0].length > 0.9);
    CHECK(inner[0].start > outer[0].start + 1.9 && inner[0].start + inner[0].length <= outer[0].start + outer[0].length + 0.001);
    CHECK(trace.threads.at(outer[0].thread) == "frames");
    // Only the time that was asked for.
    work(30);
    { const Timed late("late"); }
    const Trace end = read(profiler::trace(0.02));
    CHECK(end.of("outer").empty() && end.of("late").size() == 1 && end.of("still open").size() == 1 && end.of("still open")[0].length < 21);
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
        for (int i = 0; i < 8; ++i) {
            errands.send([] {
                const Timed timed("an errand");
                work(1);
            });
        }
        work(20);
    }
    const Trace trace = read(profiler::trace());
    CHECK(trace.of("a job").size() == 64);
    for (const Span& span : trace.of("a job")) {
        CHECK(trace.threads.at(span.thread).starts_with("jobs") || trace.threads.at(span.thread) == "frames");
    }
    CHECK(!trace.of("an errand").empty());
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
            const Timed a("first");
            const Timed b("second");
            const Timed c("third");
        }
    });
    std::size_t seen = 0;
    for (int i = 0; i < 12; ++i) {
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
    CHECK(seen > 1000);
}

void test_culprit() {
    CHECK(!profiler::slowest_within("nothing of this name"));
    for (int i = 0; i < 3; ++i) {
        const Timed frame("frame");
        work(1);
        {
            const Timed timed("harmless");
            work(2);
            if (i == 1) {
                for (int part = 0; part < 4; ++part) {  // no single one is long
                    const Timed hidden("the culprit");
                    work(3);
                }
            }
        }
        if (i == 2) {
            const auto found = profiler::slowest_within("frame");  // the last one that is whole
            CHECK(found && found->name == "the culprit" && found->seconds > 0.0118 && found->of > 0.0148 && found->seconds < found->of);
        }
    }
    CHECK(profiler::slowest_within("frame")->name == "harmless");

    profiler::SlowFrames slow(0.033, 1, 2);
    CHECK(!slow.is_worth_a_file(0.5));  // at the start all is slow
    for (int i = 0; i < 100; ++i) {
        CHECK(!slow.is_worth_a_file(0.016));
    }
    CHECK(slow.is_worth_a_file(0.05) && !slow.is_worth_a_file(0.05));
    CHECK(!slow.is_worth_a_file(1) && slow.is_worth_a_file(0.2) && !slow.is_worth_a_file(2) && !slow.is_worth_a_file(2));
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

// Something small that the compiler cannot leave out, with a scope round it or without.
template <bool kOn>
double nanoseconds() {
    constexpr int kRounds = 200'000;
    double best = std::numeric_limits<double>::infinity();  // others use the processor too, so the quickest of many tries
    for (int attempt = 0; attempt < 30; ++attempt) {
        const Stopwatch watch;
        for (int i = 0; i < kRounds; ++i) {
            const TimedIf<kOn> timed("cost");
            asm volatile("" : : "r"(i) : "memory");
        }
        best = std::min(best, watch.seconds() / kRounds * 1e9);
    }
    return best;
}
void test_cost() {
    const double with = nanoseconds<true>(), without = nanoseconds<false>();
    std::println("a scope costs {:.1f} ns, and {:.1f} ns when it is compiled away", with, without);
#if defined(NDEBUG) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)
    CHECK(with < 50 && without < 1.5);
#endif
    CHECK(sizeof(TimedIf<false>) == 1);
}

}  // namespace

int main() {
    test_nesting();
    test_threads();
    test_culprit();
    test_cost();
    test_reading_while_writing();
    test_crash();
}
