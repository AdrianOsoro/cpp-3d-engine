// What the program tells about itself while it runs, for whoever looks for a mistake later.
//
//   const LogFile file(data_folder("victoria") / "logs", "victoria");   // in main()
//   log_note("world", "region {}, {} loaded in {:.1f} ms", x, z, took);
//
// Saying something costs about a microsecond, asks nothing of the heap and never waits, neither for the disk nor for the terminal:
// a thread of its own writes to both. If more is said than it can write, lines are lost, errors last of all, and the log tells how
// many and where. If the program ends by a
// mistake of its own, by an exception that nobody caught or by a signal such as SIGSEGV, what was said until then is written
// first. Only SIGKILL and a power cut leave no time: then the last lines may be missing.
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <new>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>

namespace engine {

enum class LogLevel : std::uint8_t {
    detail,   // only of interest while something is being built
    note,     // what happens in the ordinary course of things
    warning,  // the program can go on, but something is not as it should be
    error,    // something was lost or cannot be done
};

// Categories are a word each, such as "world" or "card". Each line of a longer text becomes a line of its own. Warnings and errors
// are shown in the terminal as well. Without a LogFile there is no thread for it: whoever says them writes them to the terminal,
// and everything else is dropped.
void log_line(LogLevel level, std::string_view category, std::string_view text);
void log_from(LogLevel lowest);  // drops what is below. At first `note`, and `detail` in a debug build
bool is_logged(LogLevel level);

template <typename... Values>
void log_values(LogLevel level, std::string_view category, std::format_string<Values...> how, Values&&... values) {
    std::array<char, 512> room;  // nearly all texts fit, and need nothing of the heap
    const auto made = std::format_to_n(room.data(), room.size(), how, std::forward<Values>(values)...);  // moves nothing: it only looks
    if (made.size <= std::ssize(room)) {
        log_line(level, category, {room.data(), made.out});
    } else {
        std::string all;
        try {
            // NOLINTNEXTLINE(bugprone-use-after-move): see above, nothing was moved
            all = std::vformat(how.get(), std::make_format_args(values...));
        } catch (const std::bad_alloc&) {  // the beginning is better than nothing, and whoever tells of an error must not make another
            log_line(level, category, {room.data(), room.size()});
            return;
        }
        log_line(level, category, all);
    }
}

template <typename... Values>
void log_detail(std::string_view category, std::format_string<Values...> how, Values&&... values) {
    if (is_logged(LogLevel::detail)) {
        log_values(LogLevel::detail, category, how, std::forward<Values>(values)...);
    }
}
template <typename... Values>
void log_note(std::string_view category, std::format_string<Values...> how, Values&&... values) {
    if (is_logged(LogLevel::note)) {
        log_values(LogLevel::note, category, how, std::forward<Values>(values)...);
    }
}
template <typename... Values>
void log_warning(std::string_view category, std::format_string<Values...> how, Values&&... values) {
    log_values(LogLevel::warning, category, how, std::forward<Values>(values)...);
}
template <typename... Values>
void log_error(std::string_view category, std::format_string<Values...> how, Values&&... values) {
    log_values(LogLevel::error, category, how, std::forward<Values>(values)...);
}

// Waits until all that this thread has said is in the file, but no longer than this. Not for a thread that makes frames.
void flush_log(std::chrono::milliseconds longest = std::chrono::seconds(1));

// The same when the program is about to end: 10 seconds for all such calls together, for others may have last words as well.
void flush_last_words();

// Ends the program by std::terminate, so that every handler has its turn. The log has been told the reason already.
[[noreturn]] void end_program_as_told();

// While it lives, the log goes to a new file in this folder, and signals that end the program are caught. One at a time.
class LogFile {
public:
    // Of the older files of this program the newest are kept, `kept` with the new one. A game must not fail because it cannot write
    // its log: then a line in the terminal says so, and is_open() is false.
    LogFile(const std::filesystem::path& folder, std::string_view program, std::size_t kept = 5);
    ~LogFile();
    LogFile(const LogFile&) = delete;
    LogFile& operator=(const LogFile&) = delete;

    bool is_open() const { return open_; }
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    bool open_ = false;
};

}  // namespace engine
