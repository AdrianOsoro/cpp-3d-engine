#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>

#include "engine/scene/scene_record.hpp"

namespace engine {

namespace {

namespace fs = std::filesystem;

[[noreturn]] void refuse(const fs::path& file, int error) { throw std::runtime_error("cannot write " + file.string() + ": " + std::system_category().message(error)); }

// The standard library has no way to say "to the disk, now".
class Open {
public:
    Open(const fs::path& path, int flags, const fs::path& about) : about_(about) {
        do {
            number_ = ::open(path.c_str(), flags | O_CLOEXEC, 0644);
        } while (number_ < 0 && errno == EINTR);
        if (number_ < 0) {
            refuse(about_, errno);
        }
    }
    ~Open() {
        if (number_ >= 0) {
            ::close(number_);
        }
    }
    Open(const Open&) = delete;
    Open& operator=(const Open&) = delete;

    void write(std::string_view text) {
        while (!text.empty()) {
            const ssize_t count = ::write(number_, text.data(), text.size());
            if (count < 0 && errno != EINTR) {
                refuse(about_, errno);
            }
            text.remove_prefix(static_cast<std::size_t>(std::max<ssize_t>(count, 0)));
        }
    }
    void to_disk() {
        while (::fsync(number_) != 0) {
            if (errno != EINTR) {
                refuse(about_, errno);
            }
        }
    }
    void close() {
        // Some file systems say only now that the disk is full. The number is free again in any case.
        if (::close(std::exchange(number_, -1)) != 0 && errno != EINTR) {
            refuse(about_, errno);
        }
    }

private:
    const fs::path& about_;
    int number_ = -1;
};

}  // namespace

void write_through(const fs::path& file, std::string_view text) {
    fs::path beside = file;
    beside += ".part";
    try {
        Open part(beside, O_WRONLY | O_CREAT | O_TRUNC, file);
        part.write(text);
        part.to_disk();  // before it gets the name, or after a power cut the name could stand for nothing
        part.close();
        std::error_code problem;
        fs::rename(beside, file, problem);
        if (problem) {
            refuse(file, problem.value());
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(beside, ignored);
        throw;
    }
    Open(file.has_parent_path() ? file.parent_path() : fs::path("."), O_RDONLY | O_DIRECTORY, file).to_disk();  // the names in it
}

}  // namespace engine
