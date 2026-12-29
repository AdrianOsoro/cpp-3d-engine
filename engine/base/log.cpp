#include "engine/base/log.hpp"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <memory>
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
constexpr std::size_t kLongest = 500;   // bytes of a line; a longer one is cut

struct Line {
    // Whose turn it is: `n` for whoever says line n, n + 1 for whoever writes it to the file, n + kLines for the next to use it.
    std::atomic<std::uint64_t> turn;
    std::uint16_t length = 0;
    bool important = false;
    std::array<char, kLongest + 1> text;
};

struct Ring {
    Ring() {
        for (std::uint64_t i = 0; i < kLines; ++i) {
            lines[i].turn.store(i, std::memory_order_relaxed);
        }
    }
    std::array<Line, kLines> lines;
    std::atomic<std::uint64_t> said = 0, written = 0;  // so many so far
    std::atomic<std::uint64_t> dropped = 0;            // because the ring was full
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

// Writes what is there, in order. A line that someone has begun but not finished is waited for, except at the end of the program,
// when that thread may never go on. Returns whether something important was among them.
bool take_out(Ring& all, bool at_the_end) {
    const int file = all.file.load();
    bool important = false;
    for (std::uint64_t next = all.written.load(); next < all.said.load(); ++next) {
        Line& line = all.lines[next % kLines];
        if (line.turn.load(std::memory_order_acquire) == next + 1) {
            write_all(file, line.text.data(), line.length);
            important = important || line.important;
            line.turn.store(next + kLines, std::memory_order_release);
        } else if (!at_the_end) {
            break;
        }
        all.written.store(next + 1);
    }
    return important;
}

// A text that is put together without asking for memory.
class ShortText {
public:
    ShortText& operator<<(const char* text) {
        for (; *text != '\0' && length_ < text_.size(); ++text) {
            text_[length_++] = *text;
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

[[noreturn]] void on_terminate() {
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
    log_line(LogLevel::error, "program", why);
    log_call_stack(1);
    flush_log();
    std::abort();
}

void write_until_stopped() {
    name_this_thread("log");
    Ring& all = ring();
    std::uint64_t told = 0;
    while (true) {
        const std::uint64_t seen = all.said.load();
        if (!all.writing.exchange(true)) {
            const bool important = take_out(all, false);
            if (const std::uint64_t dropped = all.dropped.load(); dropped != told) {
                const std::string line = std::format("({} lines were left out, because there was no more room)\n", dropped - told);
                write_all(all.file, line.data(), line.size());
                told = dropped;
            }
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

std::string stamp(const char* how) {
    timespec now{};
    ::clock_gettime(CLOCK_REALTIME, &now);
    tm local{};
    ::localtime_r(&now.tv_sec, &local);
    std::array<char, 64> text{};
    const std::size_t length = std::strftime(text.data(), text.size(), how, &local);
    return std::string(text.data(), length) + (std::string_view(how).ends_with("%S") && std::string_view(how).starts_with("%H:") ? std::format(".{:03}", now.tv_nsec / 1'000'000) : "");
}

void say(Ring& all, std::string_view line, bool important) {
    // For something important it is worth waiting a little for room. A frame never waits for anything else.
    for (int tries = important ? 100 : 1;; std::this_thread::sleep_for(1ms)) {
        std::uint64_t number = all.said.load();
        while (true) {
            Line& place = all.lines[number % kLines];
            const std::uint64_t turn = place.turn.load(std::memory_order_acquire);
            if (turn == number) {
                if (all.said.compare_exchange_weak(number, number + 1)) {
                    place.length = static_cast<std::uint16_t>(std::min(line.size(), kLongest));
                    std::ranges::copy(line.substr(0, place.length), place.text.begin());
                    place.text[place.length++] = '\n';
                    place.important = important;
                    place.turn.store(number + 1, std::memory_order_release);
                    all.said.notify_one();
                    return;
                }
            } else if (turn < number) {
                break;  // full
            } else {
                number = all.said.load();
            }
        }
        if (--tries == 0) {
            ++all.dropped;
            return;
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
    const std::string head = std::format("{} {} {:15} {:8} ", stamp("%H:%M:%S"), kNames[static_cast<std::size_t>(level)], this_thread_name(), category);
    while (true) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        const std::string line = head + std::string(text.substr(0, end));
        if (important) {
            const std::string shown = std::format("{}: {}\n", category, text.substr(0, end));
            write_all(STDERR_FILENO, shown.data(), shown.size());
        }
        if (to_file) {
            say(all, line, important);
        }
        if (end + 1 >= text.size()) {
            return;
        }
        text.remove_prefix(end + 1);
    }
}

void flush_log() {
    Ring& all = ring();
    const std::uint64_t said = all.said.load();
    for (int i = 0; i < 1000 && all.file.load() >= 0 && all.written.load() < said; ++i) {
        std::this_thread::sleep_for(1ms);
    }
}

LogFile::LogFile(const fs::path& folder, std::string_view program, std::size_t kept) {
    Ring& all = ring();
    ENGINE_MUST(all.file.load() < 0);  // one at a time
    const std::string begins = std::string(program) + " ";
    std::error_code problem;
    fs::create_directories(folder, problem);
    path_ = folder / (begins + stamp("%Y-%m-%d %H.%M.%S") + " " + std::to_string(::getpid()) + ".log");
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
    open_ = true;
    all.writer = std::thread(write_until_stopped);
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
    static const int at_exit = std::atexit(flush_log);  // for whoever leaves by std::exit
    static_cast<void>(at_exit);
    log_line(LogLevel::note, "log", begins + "begins, " + stamp("%Y-%m-%d %H:%M"));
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
    all.stop = true;
    say(all, stamp("%H:%M:%S") + " the end, as it should be", true);  // wakes the writer as well
    all.writer.join();
    ::close(all.file.exchange(-1));
}

}  // namespace engine
