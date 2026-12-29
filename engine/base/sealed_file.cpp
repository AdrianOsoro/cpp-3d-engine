#include "engine/base/sealed_file.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <string>
#include <system_error>
#include <utility>

namespace engine {

namespace {

namespace fs = std::filesystem;

constexpr std::size_t kHead = 4 + 4 + 8 + 8;

std::uint64_t seal_of(ByteView content, std::uint32_t version) { return checksum(content) ^ version * 0x9e3779b97f4a7c15U; }  // odd, so no two versions give the same

[[noreturn]] void refuse(const fs::path& path, int error) { throw std::runtime_error("cannot write " + path.string() + ": " + std::system_category().message(error)); }

// The standard library has no way to say "to the disk, now", so here the system is asked directly.
class Descriptor {
public:
    Descriptor(const fs::path& path, int flags) : path_(path) {
        do {
            number_ = ::open(path.c_str(), flags | O_CLOEXEC, 0644);
        } while (number_ < 0 && errno == EINTR);
        if (number_ < 0) {
            refuse(path, errno);
        }
    }
    ~Descriptor() {
        if (number_ >= 0) {
            ::close(number_);
        }
    }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;

    void write(ByteView bytes) {
        while (!bytes.empty()) {
            const ssize_t count = ::write(number_, bytes.data(), bytes.size());
            if (count < 0 && errno != EINTR) {
                refuse(path_, errno);
            }
            bytes = bytes.subspan(static_cast<std::size_t>(std::max<ssize_t>(count, 0)));
        }
    }
    void to_disk() {
        while (::fsync(number_) != 0) {
            if (errno != EINTR) {
                refuse(path_, errno);
            }
        }
    }
    void close() {
        // Some file systems say only now that the disk is full. The number is free again in any case.
        if (::close(std::exchange(number_, -1)) != 0 && errno != EINTR) {
            refuse(path_, errno);
        }
    }

private:
    fs::path path_;
    int number_ = -1;
};

fs::path with_ending(fs::path path, const char* ending) { return path += ending; }

struct Contents {
    enum class State : std::uint8_t { missing, unreadable, read } state = State::missing;
    Bytes bytes;
};
// `unreadable`: the disk itself says that it cannot (EIO). That is how btrfs and the like show a spoiled block. Throws for all
// other reasons, such as missing rights or too many open files: then the file is most likely whole.
Contents contents_of(const fs::path& path) {
    const auto failed = [&] {
        if (errno != EIO) {
            throw std::runtime_error("cannot read " + path.string() + ": " + std::system_category().message(errno));
        }
        return Contents{Contents::State::unreadable, {}};
    };
    int number = -1;
    do {
        number = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    } while (number < 0 && errno == EINTR);
    if (number < 0) {
        return errno == ENOENT ? Contents{} : failed();
    }
    struct Closing {
        int number;
        ~Closing() { ::close(number); }
    } const closing{number};
    Contents out{Contents::State::read, {}};
    constexpr std::size_t kAtOnce = 1U << 16;
    for (std::size_t length = 0;;) {
        out.bytes.resize(length + kAtOnce);
        const ssize_t count = ::read(number, out.bytes.data() + length, kAtOnce);
        if (count < 0 && errno != EINTR) {
            return failed();
        }
        length += static_cast<std::size_t>(std::max<ssize_t>(count, 0));
        out.bytes.resize(length);
        if (count == 0) {
            return out;
        }
    }
}

// The file gets another name, so that it can be looked at and the next save does not make it the older one, which would push
// out a good one. It never takes the place of one that was set aside before.
void set_aside(const fs::path& file) {
    std::error_code problem;
    fs::path to = with_ending(file, ".damaged");
    for (int i = 2; fs::exists(to, problem) && i < 1000; ++i) {
        to = with_ending(file, (".damaged" + std::to_string(i)).c_str());
    }
    fs::rename(file, to, problem);
    if (problem) {
        throw std::runtime_error(file.string() + " is damaged and cannot be set aside: " + problem.message());
    }
}

}  // namespace

fs::path older_of(const fs::path& path) { return with_ending(path, ".older"); }

void write_sealed(const fs::path& path, std::string_view what, std::uint32_t version, ByteView content) {
    ByteWriter out;
    for (const char c : what.substr(0, 4)) {
        out.number(static_cast<std::uint8_t>(c));
    }
    out.number(version);
    out.number(std::uint64_t{content.size()});
    out.number(seal_of(content, version));
    out.bytes(content);

    const fs::path fresh = with_ending(path, ".part"), second_name = with_ending(path, ".older.part");
    std::error_code ignored;
    try {
        {
            Descriptor file(fresh, O_WRONLY | O_CREAT | O_TRUNC);
            file.write(out.view());
            file.to_disk();
            file.close();
        }
        std::error_code problem;
        if (fs::exists(path)) {
            // The old file keeps its name until the new one takes it, so there is never a moment without either.
            fs::remove(second_name, ignored);
            fs::create_hard_link(path, second_name, problem);
            if (problem) {  // a disk that knows no second names
                fs::copy_file(path, second_name, fs::copy_options::overwrite_existing);
            }
            fs::rename(second_name, older_of(path));
        }
        fs::rename(fresh, path);
        Descriptor(path.has_parent_path() ? path.parent_path() : fs::path("."), O_RDONLY | O_DIRECTORY).to_disk();  // the names
    } catch (const fs::filesystem_error& error) {
        fs::remove(fresh, ignored);
        throw std::runtime_error("cannot write " + path.string() + ": " + error.code().message());
    } catch (...) {
        fs::remove(fresh, ignored);
        throw;
    }
}

std::optional<Unsealed> read_sealed(const fs::path& path, std::string_view what, std::uint32_t newest_version) {
    std::string problem;
    for (const fs::path& file : {path, older_of(path)}) {
        const Contents contents = contents_of(file);
        if (contents.state == Contents::State::missing) {
            continue;
        }
        if (contents.bytes.size() >= kHead) {
            ByteReader in(contents.bytes);
            const bool right = std::ranges::equal(in.bytes(4), what, {}, {}, [](char c) { return static_cast<std::uint8_t>(c); });
            const auto version = in.number<std::uint32_t>();
            const auto length = in.number<std::uint64_t>(), seal = in.number<std::uint64_t>();
            if (right && version != 0 && length == in.left()) {
                const ByteView content = in.bytes(in.left());
                if (seal_of(content, version) == seal) {
                    if (version > newest_version) {
                        throw NewerVersion(file.string() + " was saved by a newer version of this program");
                    }
                    return Unsealed{version, Bytes(content.begin(), content.end()), std::move(problem)};
                }
            }
        }
        set_aside(file);
        problem += (problem.empty() ? "" : "; ") + file.string() + (contents.state == Contents::State::unreadable ? " cannot be read from the disk any more" : " is damaged");
    }
    if (problem.empty()) {
        return std::nullopt;
    }
    return Unsealed{0, {}, std::move(problem)};
}

}  // namespace engine
