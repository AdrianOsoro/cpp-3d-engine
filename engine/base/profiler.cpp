#include "engine/base/profiler.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <format>
#include <iterator>
#include <map>
#include <mutex>
#include <string_view>
#include <thread>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/base/files.hpp"
#include "engine/base/thread_name.hpp"

namespace engine::profiler {

namespace {

struct Known {
    Ring ring;
    unsigned thread = 0;     // see thread_name.hpp
    std::uint64_t since = 0;  // what the ring held before belongs to a thread that has ended
    bool in_use = true;
};

// All rings there ever were. They outlive their threads, because what a thread did last is worth reading. A new thread takes
// over the ring of one that ended so long ago that nobody would read it any more, so they do not grow in number.
Moment moment_now() {
    return moment(ticks, [] { return std::chrono::steady_clock::now(); });
}

struct Book {
    std::mutex mutex;
    std::vector<std::unique_ptr<Known>> all;
    Moment first = moment_now();
    std::filesystem::path crash_file;
    std::terminate_handler before = nullptr;
};
Book& book() {
    static Book* const the_book = new Book;  // never destroyed: threads may write until the very end
    return *the_book;
}

struct Lease {
    Known* known = nullptr;
    ~Lease() {
        if (known != nullptr) {
            const std::scoped_lock lock(book().mutex);
            known->in_use = false;
        }
        own_ring = nullptr;
    }
};
thread_local Lease lease;

struct Event {
    const char* name;
    std::uint64_t at;
};

// The writer may overtake the reader, so what was overwritten meanwhile is thrown away afterwards. An entry is written before
// `written` counts it, so the one that is being written right now is in doubt too.
std::vector<Event> events(const Known& known) {
    const Ring& ring = known.ring;
    const std::uint64_t end = ring.written.load(std::memory_order_acquire), begin = std::max(end - std::min<std::uint64_t>(end, Ring::kSize), known.since);
    std::vector<Event> out;
    out.reserve(static_cast<std::size_t>(end - begin));
    for (std::uint64_t n = begin; n < end; ++n) {
        Ring::Entry& entry = ring.entries[n % Ring::kSize];
        // NOLINTNEXTLINE(performance-no-int-to-ptr): a pointer that was written as a number, for atomic_ref wants one
        out.push_back({reinterpret_cast<const char*>(std::atomic_ref(entry.name).load(std::memory_order_acquire)), std::atomic_ref(entry.at).load(std::memory_order_acquire)});
    }
    const std::uint64_t now = ring.written.load(std::memory_order_acquire), whole_from = now + 1 - std::min<std::uint64_t>(now + 1, Ring::kSize);
    out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(std::min<std::uint64_t>(whole_from > begin ? whole_from - begin : 0, out.size())));
    return out;
}

std::string plain(std::string text) {
    std::ranges::replace_if(text, [](char c) { return (c >= 0 && c < ' ') || c == '"' || c == '\\' || c == 0x7f; }, '_');
    return text;
}

// Another thread writes the file, for this one may have died in the middle of the profiler and still hold its locks: then there is
// no file, but the program ends. Writing may take long on a busy computer, so once the locks are had it gets more time, and the
// file has its name only when it is whole. Nothing here may throw or wait for ever.
[[noreturn]] void crash() {
    static std::atomic<bool> begun = false, has_locks = false, over = false;
    const auto wait_for = [](const std::atomic<bool>& what, int seconds) {
        for (int i = 0; i < seconds * 100 && !what; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return what.load();
    };
    if (begun.exchange(true)) {
        static const std::atomic<bool> never = false;
        wait_for(never, 90);  // another thread crashed first and will end the program
    } else {
        try {
            std::thread([] {
                try {
                    {
                        const std::scoped_lock lock(book().mutex);
                    }
                    name_this_thread("crash trace");  // the names have a lock of their own
                    has_locks = true;
                    const std::filesystem::path& path = book().crash_file;
                    std::filesystem::path part = path;
                    part += ".part";
                    write_trace(part);
                    std::filesystem::rename(part, path);
                } catch (...) {  // NOLINT(bugprone-empty-catch): the first trouble is the one to tell of
                }
                has_locks = over = true;
            }).detach();
            if (wait_for(has_locks, 5)) {
                wait_for(over, 60);
            }
        } catch (...) {  // NOLINT(bugprone-empty-catch): not even a thread can be had any more
        }
    }
    if (book().before != nullptr) {
        book().before();
    }
    std::abort();
}

}  // namespace

// How long a tick is, from the clock's time and the counter's since the start.
double seconds_of_a_tick() {
    const Moment first = book().first, now = moment_now();
    return now.ticks > first.ticks ? std::chrono::duration<double>(now.time - first.time).count() / static_cast<double>(now.ticks - first.ticks) : 0;
}

Ring& take_ring() {
    Book& b = book();
    const unsigned number = this_thread_number();
    const std::scoped_lock lock(b.mutex);
    const std::uint64_t now = ticks();
    const double tick = seconds_of_a_tick();
    const auto free = std::ranges::find_if(b.all, [&](const auto& known) {
        const std::uint64_t n = known->ring.written.load(std::memory_order_acquire);
        return !known->in_use && (n == 0 || static_cast<double>(now - known->ring.entries[(n - 1) % Ring::kSize].at) * tick > kKept);
    });
    Known& known = free != b.all.end() ? **free : *b.all.emplace_back(std::make_unique<Known>());
    known.in_use = true;
    known.thread = number;
    known.since = known.ring.written.load(std::memory_order_acquire);
    lease.known = &known;
    own_ring = &known.ring;
    return known.ring;
}

std::string trace(double seconds, std::uint64_t now) {
    Book& b = book();
    const double microseconds = seconds_of_a_tick() * 1e6;
    const auto at = [&](std::uint64_t tick) { return (static_cast<double>(tick) - static_cast<double>(b.first.ticks)) * microseconds; };
    const double from = at(now) - seconds * 1e6;

    std::string out = R"({"displayTimeUnit":"ms","traceEvents":[
{"name":"process_name","ph":"M","pid":1,"tid":0,"args":{"name":"engine"}})";
    const auto to = std::back_inserter(out);
    const std::scoped_lock lock(b.mutex);
    for (const auto& one : b.all) {
        const Known& known = *one;
        if (known.thread != 0) {
            std::format_to(to, ",\n{{\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":1,\"tid\":{},\"args\":{{\"name\":\"{}\"}}}}", known.thread, plain(thread_name(known.thread)));
        }
        const auto put = [&](const Event& start, double end) {
            if (end >= from) {
                const double begin = std::max(at(start.at), from);  // cut where the file begins
                std::format_to(to, ",\n{{\"name\":\"{}\",\"ph\":\"X\",\"pid\":1,\"tid\":{},\"ts\":{:.3f},\"dur\":{:.3f}}}", start.name, known.thread, begin, std::max(end - begin, 0.0));
            }
        };
        std::vector<Event> open;
        for (const Event& event : events(known)) {
            if (event.name != nullptr) {
                open.push_back(event);
            } else if (!open.empty()) {  // or its start has been overwritten
                put(open.back(), at(event.at));
                open.pop_back();
            }
        }
        for (const Event& event : open) {
            put(event, at(now));
        }
    }
    return out + "\n]}\n";
}

std::uint64_t scopes() {
    const std::scoped_lock lock(book().mutex);
    std::uint64_t entries = 0;
    for (const auto& known : book().all) {
        entries += known->ring.written.load(std::memory_order_relaxed);
    }
    return entries / 2;
}

double seconds_of_a_scope() {
    constexpr int kTimes = 10'000;
    double best = 1;  // others use the processor too, so the quickest of several tries
    for (int attempt = 0; attempt < 10; ++attempt) {
        const auto before = std::chrono::steady_clock::now();
        for (int i = 0; i < kTimes; ++i) {
            const TimedIf<true> timed("cost of a scope");
        }
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count() / kTimes);
    }
    return best;
}

std::optional<Culprit> slowest_within(Name of) {
    if (own_ring == nullptr) {
        return std::nullopt;
    }
    std::vector<Event> all;
    {
        const std::scoped_lock lock(book().mutex);
        all = events(*lease.known);
    }
    // From the end back to the start of the scope: an end lies deeper, a start less deep.
    const std::string_view wanted = of.text();
    std::size_t begin = all.size(), end = 0;
    std::vector<std::size_t> ends;
    for (std::size_t i = all.size(); i-- > 0 && begin == all.size();) {
        if (all[i].name == nullptr) {
            ends.push_back(i);
        } else if (!ends.empty()) {  // or it has not ended yet
            if (all[i].name == wanted) {
                begin = i;
                end = ends.back();
            }
            ends.pop_back();
        }
    }
    if (begin == all.size()) {
        return std::nullopt;
    }
    struct Open {
        std::string_view name;
        std::uint64_t at, within;
    };
    std::vector<Open> open;
    std::map<std::string_view, std::uint64_t> alone;
    for (std::size_t i = begin; i <= end; ++i) {
        if (all[i].name != nullptr) {
            open.push_back({all[i].name, all[i].at, 0});
            continue;
        }
        const Open done = open.back();
        open.pop_back();
        const std::uint64_t took = all[i].at - done.at;
        alone[done.name] += took - std::min(took, done.within);
        if (!open.empty()) {
            open.back().within += took;
        }
    }
    const auto most = std::ranges::max_element(alone, {}, [](const auto& entry) { return entry.second; });
    const double tick = seconds_of_a_tick();
    return Culprit{std::string(most->first), static_cast<double>(most->second) * tick, static_cast<double>(all[end].at - all[begin].at) * tick};
}

void write_trace(const std::filesystem::path& path, double seconds) {
    const std::string text = trace(seconds);
    write_file(path, ByteView(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

void write_when_crashing(const std::filesystem::path& path) {
    Book& b = book();
    b.crash_file = path;
    if (const std::terminate_handler before = std::set_terminate(crash); before != crash) {
        b.before = before;
    }
}

}  // namespace engine::profiler
