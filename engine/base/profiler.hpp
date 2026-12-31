// What every thread did in the last seconds, to find out why one frame took too long. It is always on, because a hitch that
// one has to provoke again with a tool attached is seldom found.
//
//   const Timed timed("mesh");  // from here to the end of the scope
//
// Each thread writes start and end into a ring of its own, so nobody waits for anybody. Whoever wants to look makes a file of
// all rings that Chrome (chrome://tracing) and Perfetto (ui.perfetto.dev) can show. With -DENGINE_PROFILER=OFF all scopes
// vanish from the program.
#pragma once

#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>

#ifndef ENGINE_PROFILER
#define ENGINE_PROFILER 1
#endif

namespace engine {

namespace profiler {

inline constexpr double kKept = 10;  // seconds

// The name of a scope: a text in the program itself, so that a pointer to it is enough, for ever. A name that would break the
// file is a mistake that the compiler finds.
class Name {
public:
    consteval Name(const char* text) : text_(text) {
        for (const char* c = text; *c != 0; ++c) {
            if (*c < ' ' || *c == '"' || *c == '\\' || *c == 0x7f) {
                // NOLINTNEXTLINE(bugprone-std-exception-baseclass): never thrown, it stops the compiler
                throw "a name of a scope is made of plain letters";
            }
        }
    }
    const char* text() const { return text_; }

private:
    const char* text_;
};

// Ticks of the processor's own counter, which is several times quicker to read than the clock. trace() works out how long one is.
inline std::uint64_t ticks() {
#if defined(__x86_64__)
    return __builtin_ia32_rdtsc();
#else
    return static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

struct Moment {  // the counter and the clock at the same time
    std::uint64_t ticks = 0;
    std::chrono::steady_clock::time_point time;
};
// The thread may be made to wait between reading the one and the other, and then they do not belong together: so several tries,
// and the one with the least between.
template <std::invocable ReadTicks, std::invocable ReadTime>
Moment moment(ReadTicks read_ticks, ReadTime read_time) {
    Moment best;
    std::uint64_t least = std::numeric_limits<std::uint64_t>::max();
    for (int attempt = 0; attempt < 5; ++attempt) {
        const std::uint64_t before = read_ticks();
        const auto time = read_time();
        if (const std::uint64_t between = read_ticks() - before; between < least) {
            least = between;
            best = {before + between / 2, time};
        }
    }
    return best;
}

// What one thread did. Only that thread writes; anybody may read at the same time (see events() in the .cpp).
class Ring {
public:
    static constexpr std::size_t kSize = 1U << 17;  // starts and ends: over 6000 scopes a second for ten seconds. 2 MB
    struct Entry {
        std::uint64_t name, at;  // a start has a name, an end has 0
    };
    Ring() : entries(std::make_unique_for_overwrite<Entry[]>(kSize)) {}

    void write(const char* name, std::uint64_t now = ticks()) {
        const std::uint64_t n = written.load(std::memory_order_relaxed);
        Entry& entry = entries[n % kSize];
        std::atomic_ref(entry.name).store(reinterpret_cast<std::uint64_t>(name), std::memory_order_release);
        std::atomic_ref(entry.at).store(now, std::memory_order_release);
        written.store(n + 1, std::memory_order_release);
    }

    std::unique_ptr<Entry[]> entries;
    std::atomic<std::uint64_t> written = 0;  // so far in all
};

inline constinit thread_local Ring* own_ring = nullptr;
Ring& take_ring();  // for a thread that has none yet
inline Ring& this_ring() { return own_ring != nullptr ? *own_ring : take_ring(); }
double seconds_of_a_tick();  // the longer the program runs, the more exact

// Everything of the last `seconds`, in Chrome's trace format, each thread under its name (thread_name.hpp). Scopes that have not
// ended yet reach to the end. May be called on any thread while the others go on.
std::string trace(double seconds = kKept, std::uint64_t now = ticks());
void write_trace(const std::filesystem::path& path, double seconds = kKept);
// Where the time of the last whole scope called `of` went, on the calling thread: the scope within it that took longest by
// itself, without what lies within that one in turn. It may be `of` itself. Nothing if there was no such scope.
struct Culprit {
    std::string name;
    double seconds = 0;  // by itself, all its calls together
    double of = 0;       // how long the whole took
};
std::optional<Culprit> slowest_within(Name of);
// How many scopes the threads have begun and ended so far, all together.
std::uint64_t scopes();
// What one costs here and now: tried a few thousand times on the calling thread, whose ring is full of it afterwards.
double seconds_of_a_scope();
// If the program ends because of an exception that nobody catches, the file is written first.
void write_when_crashing(const std::filesystem::path& path);

// Says which frames are worth a file: those over the limit, but not the many that follow at once from the same cause, or from
// writing the file, and not more than a few in all.
class SlowFrames {
public:
    explicit SlowFrames(double limit = 0.033, double rest = kKept, int most = 20) : limit_(limit), rest_(rest), left_(most) {}
    // `seconds` without what was waited on purpose. `beat`: from one picture of the screen to the next, if frames wait for it. On
    // a slow screen every frame takes that long, and only one that misses the beat is slow.
    bool is_worth_a_file(double seconds, double beat = 0) {
        const double quiet = since_;
        since_ += seconds;
        if (!(seconds > std::max(limit_, 1.5 * beat)) || quiet < rest_ || left_ == 0) {
            return false;
        }
        --left_;
        since_ = 0;
        return true;
    }

private:
    double limit_, rest_;
    int left_;
    double since_ = 0;  // the last file, or the start: loading the first seconds is never smooth
};

}  // namespace profiler

template <bool kOn>
class TimedIf {
public:
    explicit TimedIf(profiler::Name) {}
    ~TimedIf() {}  // so that nobody is warned of a scope that is never used
};
template <>
class [[nodiscard]] TimedIf<true> {
public:
    explicit TimedIf(profiler::Name name) : ring_(profiler::this_ring()) { ring_.write(name.text()); }
    ~TimedIf() { ring_.write(nullptr); }
    TimedIf(const TimedIf&) = delete;
    TimedIf& operator=(const TimedIf&) = delete;

private:
    profiler::Ring& ring_;
};
using Timed = TimedIf<ENGINE_PROFILER != 0>;

}  // namespace engine
