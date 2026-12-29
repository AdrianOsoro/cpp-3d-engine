#include "engine/base/log.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <memory>
#include <memory_resource>
#include <span>
#include <stacktrace>
#include <system_error>
#include <thread>
#include <vector>

#include "engine/base/must.hpp"
#include "engine/base/thread_name.hpp"

// Lines wait in a ring of fixed size until the writer has written them. No lock and no new memory is needed to take them out, so a
// signal handler can do it as well: there a lock could be held by the very thread that was interrupted.

namespace engine {

namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

constexpr std::uint64_t kLines = 2048;  // a power of two
constexpr std::uint64_t kForErrors = 256;  // of these places are free for errors when all others are taken
constexpr std::size_t kLongest = 500;   // bytes of a line; a longer one is cut
constexpr std::size_t kMostCalls = 60;  // of a call stack; what is further out is left out

struct Line {
    // Whose turn it is: `n` for whoever says line n, n + 1 for whoever writes it to the file, n + kLines for the next to use it.
    std::atomic<std::uint64_t> turn;
    std::uint64_t lost_before = 0;  // so many lines were lost between the one before and this one
    std::uint16_t length = 0;
    std::uint16_t category_at = 0, category_length = 0, text_at = 0;  // for the terminal, which shows no more than these two
    bool important = false;                                          // shown in the terminal, and safe on the disk at once
    std::uint16_t calls = 0;  // if not 0, this is no text but so many addresses: to find their names takes long, so the writer does it
    union {
        std::array<char, kLongest + 1> text;
        std::array<std::uintptr_t, kMostCalls> addresses;
    };
};

struct Ring {
    Ring() {
        for (std::uint64_t i = 0; i < kLines; ++i) {
            lines[i].turn.store(i, std::memory_order_relaxed);
        }
    }
    std::array<Line, kLines> lines;
    std::atomic<std::uint64_t> said = 0, written = 0;  // so many so far
    std::atomic<std::uint64_t> lost = 0;               // since the last line for which there was room
    std::atomic<bool> writing = false;                 // someone takes lines out
    std::atomic<int> file = -1;
    std::atomic<bool> stop = false;
    std::thread writer;  // here, because std::exit would wait for one that is destroyed, and nobody would have told it to stop
    std::atomic<LogLevel> lowest =
#ifdef NDEBUG
        LogLevel::note;
#else
        LogLevel::detail;
#endif
};
// Never destroyed: something may be said until the very end.
Ring& ring() {
    static Ring& one = *std::make_unique<Ring>().release();
    return one;
}
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<int>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);  // or a signal handler could not use them

// From here on until take_out(): only what signal-safety(7) allows.

void write_all(int file, const char* text, std::size_t length) {
    while (length > 0) {
        const ssize_t count = ::write(file, text, length);
        if (count < 0 && errno != EINTR) {
            return;  // nobody could be told
        }
        const auto done = static_cast<std::size_t>(count < 0 ? 0 : count);
        text += done;
        length -= done;
    }
}

// A text that is put together without asking for memory.
class ShortText {
public:
    ShortText& operator<<(std::string_view text) {
        for (const char c : text.substr(0, text_.size() - length_)) {
            text_[length_++] = c;
        }
        return *this;
    }
    ShortText& number(std::uint64_t value, unsigned base) {
        std::array<char, 24> digits{};
        std::size_t at = digits.size() - 1;
        do {
            digits[--at] = "0123456789abcdef"[value % base];
            value /= base;
        } while (value > 0);
        return *this << digits.data() + at;
    }
    void write_to(int file) const { write_all(file, text_.data(), length_); }

private:
    std::array<char, 1024> text_;
    std::size_t length_ = 0;
};

// The line of /proc/self/maps for this address tells in which file it lies. With that, addr2line finds the line of the source.
void write_where(int file, std::uintptr_t address) {
    const int maps = ::open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (maps < 0) {
        return;
    }
    std::array<char, 512> line{};
    std::size_t length = 0;
    bool found = false;
    std::array<char, 4096> piece;
    for (ssize_t count = 0; !found && (count = ::read(maps, piece.data(), piece.size())) > 0;) {
        for (ssize_t i = 0; i < count && !found; ++i) {
            const char c = piece[static_cast<std::size_t>(i)];
            if (c != '\n') {
                if (length + 1 < line.size()) {
                    line[length++] = c;
                }
                continue;
            }
            line[length] = '\0';
            std::uintptr_t ends[2]{};
            const char* at = line.data();
            for (std::uintptr_t& end : ends) {
                for (; (*at >= '0' && *at <= '9') || (*at >= 'a' && *at <= 'f'); ++at) {
                    end = end * 16 + static_cast<std::uintptr_t>(*at <= '9' ? *at - '0' : *at - 'a' + 10);
                }
                at += *at == '-' ? 1 : 0;
            }
            found = address >= ends[0] && address < ends[1];
            length = found ? length : 0;
        }
    }
    ::close(maps);
    if (found) {
        ShortText text;
        text << "    that lies in " << line.data() << "\n";
        text.write_to(file);
    }
}

// The names of the functions if there is time to look for them; that reads files and needs memory. Otherwise what addr2line needs.
void write_calls(int file, std::span<const std::uintptr_t> addresses, bool at_the_end) {
    static_assert(sizeof(std::stacktrace_entry) == sizeof(std::uintptr_t) && std::is_trivially_copyable_v<std::stacktrace_entry>);
    for (const std::uintptr_t address : addresses) {
        if (at_the_end) {
            ShortText text;
            text << "    called from 0x";
            text.number(address, 16) << "\n";
            text.write_to(file);
            write_where(file, address);
            continue;
        }
        const std::string text = "    " + std::to_string(std::bit_cast<std::stacktrace_entry>(address)) + "\n";
        write_all(file, text.data(), text.size());
        write_all(STDERR_FILENO, text.data(), text.size());
    }
}

void write_lost(int file, std::uint64_t lost) {
    if (lost > 0) {
        ShortText text;
        text << "(";
        text.number(lost, 10) << " lines were lost here: more was said than could be written)\n";
        text.write_to(file);
    }
}

// Writes what is there, in order. A line that someone has begun but not finished is waited for, except at the end of the program,
// when that thread may never go on. Returns whether something important was among them.
bool take_out(Ring& all, bool at_the_end) {
    const int file = all.file.load();
    bool important = false;
    for (std::uint64_t next = all.written.load(); next < all.said.load(); ++next) {
        Line& line = all.lines[next % kLines];
        if (line.turn.load(std::memory_order_acquire) == next + 1) {
            write_lost(file, line.lost_before);
            if (line.calls > 0) {
                write_calls(file, std::span(line.addresses).first(line.calls), at_the_end);
            } else {
                const std::string_view text(line.text.data(), line.length);
                write_all(file, text.data(), text.size());
                if (line.important) {
                    ShortText shown;
                    shown << text.substr(line.category_at, line.category_length) << ": " << text.substr(line.text_at);
                    shown.write_to(STDERR_FILENO);
                }
            }
            important = important || line.important;
            line.turn.store(next + kLines, std::memory_order_release);
        } else if (!at_the_end) {
            return important;
        }
        all.written.store(next + 1);
    }
    write_lost(file, all.lost.exchange(0));  // nothing was said after them
    return important;
}

struct Caught {
    int signal;
    const char* name;
};
constexpr std::array kCaught{Caught{SIGSEGV, "SIGSEGV"}, Caught{SIGBUS, "SIGBUS"}, Caught{SIGFPE, "SIGFPE"}, Caught{SIGILL, "SIGILL"}, Caught{SIGABRT, "SIGABRT"}};
std::array<struct sigaction, kCaught.size()> old_actions;
std::atomic<bool> ending = false;
std::atomic<pthread_t> ending_thread{};

void wait_a_moment() {
    const timespec moment{0, 1'000'000};
    ::nanosleep(&moment, nullptr);
}

void on_signal(int signal, siginfo_t* info, void* context) {
    const int saved_errno = errno;
    if (ending.exchange(true)) {
        // Another thread is at it already and will end the program. If it is this one, something is wrong in here: end at once.
        while (ending_thread.load() != ::pthread_self()) {
            wait_a_moment();
        }
        ::_exit(128 + signal);
    }
    ending_thread = ::pthread_self();
    Ring& all = ring();
    // The writer may be in the middle of a line. If it is the one that was interrupted, it never comes to the end of it.
    for (int i = 0; i < 200 && all.writing.exchange(true); ++i) {
        wait_a_moment();
    }
    take_out(all, true);
    std::size_t which = 0;
    while (which + 1 < kCaught.size() && kCaught[which].signal != signal) {
        ++which;
    }
    std::uintptr_t instruction = 0;
#if defined(__x86_64__)
    instruction = static_cast<std::uintptr_t>(static_cast<const ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
    instruction = static_cast<std::uintptr_t>(static_cast<const ucontext_t*>(context)->uc_mcontext.pc);
#endif
    std::array<char, 32> thread{};
    if (const int comm = ::open("/proc/thread-self/comm", O_RDONLY | O_CLOEXEC); comm >= 0) {
        const ssize_t length = ::read(comm, thread.data(), thread.size() - 1);
        thread[static_cast<std::size_t>(std::max<ssize_t>(length, 1)) - 1] = '\0';  // without the end of the line
        ::close(comm);
    }
    ShortText text;
    text << "The program was ended by " << kCaught[which].name << " in the thread \"" << thread.data() << "\"";
    if (signal != SIGABRT) {
        text << ", address 0x";
        text.number(reinterpret_cast<std::uintptr_t>(info->si_addr), 16);
    }
    text << ", instruction 0x";
    text.number(instruction, 16) << "\n";
    text.write_to(all.file);
    text.write_to(STDERR_FILENO);
    write_where(all.file, instruction);
    ::fsync(all.file);
    // Now whoever was there before may do its part, or the system, which can keep a picture of the memory.
    ::sigaction(signal, &old_actions[which], nullptr);
    if (info->si_code <= 0 || signal == SIGABRT) {
        ::raise(signal);  // someone sent it: it would not come again by itself
    }
    errno = saved_errno;
}

// From here on everything is allowed again.

std::terminate_handler old_terminate = nullptr;

// The log is not the only one that has something to write at such an end: whoever was there before gets its turn as well, and only
// the standard library's own handler is left out, since it would say the reason a second time.
[[noreturn]] void leave_to_older() {
#ifdef __GLIBCXX__
    const bool has_more = old_terminate != nullptr && old_terminate != __gnu_cxx::__verbose_terminate_handler;
#else
    const bool has_more = old_terminate != nullptr;
#endif
    if (has_more) {
        old_terminate();
    }
    std::abort();
}

std::atomic<bool> reason_is_told = false;

[[noreturn]] void on_terminate() {
    if (reason_is_told) {
        leave_to_older();
    }
    std::string why = "std::terminate was called";
    if (const std::exception_ptr thrown = std::current_exception()) {
        try {
            std::rethrow_exception(thrown);
        } catch (const std::exception& error) {
            why = std::string("nobody caught this: ") + error.what();
        } catch (...) {
            why = "nobody caught something that is no std::exception";
        }
    }
    flush_last_words();  // makes room for what follows
    log_line(LogLevel::error, "program", why);
    log_call_stack(1);
    flush_last_words();
    leave_to_older();
}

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

void end_program_as_told() {
    flush_last_words();
    reason_is_told = true;
    std::terminate();
}

void flush_log(std::chrono::milliseconds longest) {
    Ring& all = ring();
    const std::uint64_t said = all.said.load();
    const auto end = std::chrono::steady_clock::now() + longest;
    while (all.file.load() >= 0 && all.written.load() < said && std::chrono::steady_clock::now() < end) {
        std::this_thread::sleep_for(1ms);
    }
}

void flush_last_words() {
    static const auto end = std::chrono::steady_clock::now() + 10s;
    flush_log(std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()));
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
    // The names begin with the time, so their order is that of their age.
    std::vector<fs::path> files;
    for (fs::directory_iterator at(folder, problem), end; !problem && at != end; at.increment(problem)) {
        if (const std::string name = at->path().filename().string(); name.starts_with(begins) && name.ends_with(".log")) {
            files.push_back(at->path());
        }
    }
    std::ranges::sort(files);
    for (std::size_t i = 0; i + std::max<std::size_t>(kept, 1) < files.size(); ++i) {
        if (files[i] != path_) {
            fs::remove(files[i], problem);
        }
    }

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
    // A handler needs a stack of its own when the ordinary one is used up. Only this thread gets one.
    static std::array<std::byte, 1 << 16> other_stack;
    stack_t stack{};
    stack.ss_sp = other_stack.data();
    stack.ss_size = other_stack.size();
    stack_t present{};
    if (::sigaltstack(nullptr, &present) == 0 && (present.ss_flags & SS_DISABLE) != 0) {
        ::sigaltstack(&stack, nullptr);
    }
    struct sigaction action {};
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    ::sigemptyset(&action.sa_mask);
    for (std::size_t i = 0; i < kCaught.size(); ++i) {
        ::sigaction(kCaught[i].signal, &action, &old_actions[i]);
    }
    old_terminate = std::set_terminate(on_terminate);
    static const int at_exit = std::atexit([] { flush_log(); });  // for whoever leaves by std::exit
    static_cast<void>(at_exit);
    log_line(LogLevel::note, "log", begins + "begins, " + date("%Y-%m-%d %H:%M"));
}

LogFile::~LogFile() {
    if (!open_) {
        return;
    }
    for (std::size_t i = 0; i < kCaught.size(); ++i) {
        ::sigaction(kCaught[i].signal, &old_actions[i], nullptr);
    }
    std::set_terminate(old_terminate);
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
