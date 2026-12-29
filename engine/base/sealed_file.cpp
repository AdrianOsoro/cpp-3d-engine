#include "engine/base/sealed_file.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <set>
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

namespace {

constexpr std::string_view kListFile = "ALL ";
constexpr std::uint32_t kListVersion = 1;

fs::path part_of(const fs::path& path) { return with_ending(path, ".part"); }

void folder_to_disk(const fs::path& path) {  // the names in it
    Descriptor(path.has_parent_path() ? path.parent_path() : fs::path("."), O_RDONLY | O_DIRECTORY).to_disk();
}

// Writes the file beside its place, to the disk. Returns the checksum of all its bytes.
std::uint64_t write_part(const fs::path& path, std::string_view what, std::uint32_t version, ByteView content) {
    ByteWriter out;
    for (const char c : what.substr(0, 4)) {
        out.number(static_cast<std::uint8_t>(c));
    }
    out.number(version);
    out.number(std::uint64_t{content.size()});
    out.number(seal_of(content, version));
    out.bytes(content);
    Descriptor file(part_of(path), O_WRONLY | O_CREAT | O_TRUNC);
    file.write(out.view());
    file.to_disk();
    file.close();
    return checksum(out.view());
}

// The part takes its place, and the file that was there becomes the older one.
void take_place(const fs::path& path) {
    const fs::path second_name = with_ending(path, ".older.part");
    if (fs::exists(path)) {
        // The old file keeps its name until the new one takes it, so there is never a moment without either.
        std::error_code problem;
        fs::remove(second_name, problem);
        fs::create_hard_link(path, second_name, problem);
        if (problem) {  // a disk that knows no second names
            fs::copy_file(path, second_name, fs::copy_options::overwrite_existing);
        }
        fs::rename(second_name, older_of(path));
    }
    fs::rename(part_of(path), path);
}

// Calls it, and says which file it was about if that fails.
template <typename Action>
void about(const fs::path& path, Action action) {
    try {
        action();
    } catch (const fs::filesystem_error& error) {
        throw std::runtime_error("cannot write " + path.string() + ": " + error.code().message());
    }
}

}  // namespace

void write_sealed(const fs::path& path, std::string_view what, std::uint32_t version, ByteView content) {
    try {
        about(path, [&] {
            write_part(path, what, version, content);
            take_place(path);
            folder_to_disk(path);
        });
    } catch (...) {
        std::error_code ignored;
        fs::remove(part_of(path), ignored);
        throw;
    }
}

void write_sealed_together(const fs::path& list, std::span<const SealedFile> files) {
    finish_together(list);
    if (files.size() < 2) {
        for (const SealedFile& file : files) {
            write_sealed(file.path, file.what, file.version, file.content);
        }
        return;
    }
    try {
        ByteWriter names;
        names.number(static_cast<std::uint32_t>(files.size()));
        std::set<fs::path> folders;
        for (const SealedFile& file : files) {
            about(file.path, [&] {
                names.text(file.path.lexically_relative(list.parent_path()).generic_string());
                names.number(write_part(file.path, file.what, file.version, file.content));
            });
            folders.insert(file.path.parent_path());
        }
        for (const fs::path& folder : folders) {
            folder_to_disk(folder / "any");
        }
        write_sealed(list, kListFile, kListVersion, names.view());
    } catch (...) {
        std::error_code ignored;
        for (const SealedFile& file : files) {
            fs::remove(part_of(file.path), ignored);
        }
        throw;
    }
    finish_together(list);
}

void finish_together(const fs::path& list) {
    about(list, [&] {
        if (const std::optional<Unsealed> found = read_sealed(list, kListFile, kListVersion); found && found->version != 0) {
            ByteReader in(found->content);
            std::set<fs::path> folders;
            for (auto count = in.number<std::uint32_t>(); count > 0; --count) {
                const fs::path path = list.parent_path() / in.text();
                const auto sum = in.number<std::uint64_t>();
                // Without a part the file has taken its place already. A part of another content belongs to a save that came to nothing.
                if (const std::optional<Bytes> part = read_if_there(part_of(path)); part && checksum(*part) == sum) {
                    take_place(path);
                }
                folders.insert(path.parent_path());
            }
            for (const fs::path& folder : folders) {
                folder_to_disk(folder / "any");
            }
            // Only now, when all are in their places on the disk too, may the list go.
            fs::remove(older_of(list));
            fs::remove(list);
            folder_to_disk(list);
        }
    });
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
