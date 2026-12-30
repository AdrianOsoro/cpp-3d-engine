// The inside of the log: where its lines wait, and how they are taken out and written. Only for log.cpp and log_end.cpp.
//
// Lines wait in a ring of fixed size until the writer has written them. No lock and no new memory is needed to take them out, so a
// signal handler can do it as well: there a lock could be held by the very thread that was interrupted.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <thread>

#include "engine/base/log.hpp"

namespace engine::logging {

inline constexpr std::uint64_t kLines = 2048;  // a power of two
inline constexpr std::uint64_t kForErrors = 256;  // of these places are free for errors when all others are taken
inline constexpr std::size_t kLongest = 500;   // bytes of a line; a longer one is cut
inline constexpr std::size_t kMostCalls = 60;  // of a call stack; what is further out is left out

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
Ring& ring();
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<int>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);  // or a signal handler could not use them

// From here on: only what signal-safety(7) allows.

void write_all(int file, const char* text, std::size_t length);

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
void write_where(int file, std::uintptr_t address);

// Writes what is there, in order. A line that someone has begun but not finished is waited for, except at the end of the program,
// when that thread may never go on. Returns whether something important was among them.
bool take_out(Ring& all, bool at_the_end);

}  // namespace engine::logging
