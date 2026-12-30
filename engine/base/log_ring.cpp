#include "engine/base/log_ring.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <bit>
#include <cerrno>
#include <memory>
#include <span>
#include <stacktrace>
#include <string>
#include <type_traits>

namespace engine::logging {

Ring& ring() {
    static Ring& one = *std::make_unique<Ring>().release();
    return one;
}

// From here on, unless a comment says otherwise: only what signal-safety(7) allows.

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

namespace {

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

}  // namespace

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

}  // namespace engine::logging
