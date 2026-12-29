#include "engine/base/sealed_file.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <system_error>
#include <utility>

#include "engine/base/files.hpp"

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

std::optional<Bytes> read_if_there(const fs::path& path) {
    if (!fs::exists(path)) {
        return std::nullopt;
    }
    const InputFile file(path);
    return file.read(0, static_cast<std::size_t>(file.size()));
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
        const std::optional<Bytes> bytes = read_if_there(file);
        if (!bytes) {
            continue;
        }
        if (bytes->size() >= kHead) {
            ByteReader in(*bytes);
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
        std::error_code ignored;
        fs::rename(file, with_ending(file, ".damaged"), ignored);
        problem += (problem.empty() ? "" : "; ") + file.string() + " is damaged";
    }
    if (problem.empty()) {
        return std::nullopt;
    }
    return Unsealed{0, {}, std::move(problem)};
}

}  // namespace engine
