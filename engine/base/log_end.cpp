#include "engine/base/log_end.hpp"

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
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <string>

#include "engine/base/log.hpp"
#include "engine/base/log_ring.hpp"
#include "engine/base/must.hpp"

namespace engine {

using namespace logging;

namespace {

using namespace std::chrono_literals;

struct Caught {
    int signal;
    const char* name;
};
constexpr std::array kCaught{Caught{SIGSEGV, "SIGSEGV"}, Caught{SIGBUS, "SIGBUS"}, Caught{SIGFPE, "SIGFPE"}, Caught{SIGILL, "SIGILL"}, Caught{SIGABRT, "SIGABRT"}};
std::array<struct sigaction, kCaught.size()> old_actions;
std::atomic<bool> ending = false;
std::atomic<pthread_t> ending_thread{};

// From here on until on_signal(): only what signal-safety(7) allows.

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

}  // namespace

void logging::catch_the_end() {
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
}

void logging::leave_the_end_alone() {
    for (std::size_t i = 0; i < kCaught.size(); ++i) {
        ::sigaction(kCaught[i].signal, &old_actions[i], nullptr);
    }
    std::set_terminate(old_terminate);
}

void end_program_as_told() {
    flush_last_words();
    reason_is_told = true;
    std::terminate();
}

void flush_last_words() {
    static const auto end = std::chrono::steady_clock::now() + 10s;
    flush_log(std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()));
}

}  // namespace engine
