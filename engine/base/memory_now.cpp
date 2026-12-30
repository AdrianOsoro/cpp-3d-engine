#include "engine/base/memory_now.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <charconv>
#include <string_view>

namespace engine {

// Read by hand, because a stream would ask for memory each time, and this is asked while a game runs.
std::size_t memory_now() {
    const int file = ::open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return 0;
    }
    char text[128];
    const ssize_t got = ::read(file, text, sizeof text);
    ::close(file);
    const std::string_view all(text, got > 0 ? static_cast<std::size_t>(got) : 0);
    const std::size_t space = all.find(' ');  // the second number, in pages
    std::size_t pages = 0;
    if (space != std::string_view::npos) {
        std::from_chars(all.data() + space + 1, all.data() + all.size(), pages);
    }
    return pages * static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
}

}  // namespace engine
