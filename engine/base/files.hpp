// Files as plain bytes. Everything throws std::runtime_error with the file's name if it cannot be done.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "engine/base/bytes.hpp"

namespace engine {

// An open file that is read in parts. Several threads may read from it.
class InputFile {
public:
    explicit InputFile(const std::filesystem::path& path);
    std::uint64_t size() const { return size_; }
    Bytes read(std::uint64_t from, std::size_t count) const;
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
    std::uint64_t size_ = 0;
    mutable std::mutex mutex_;  // the place in the stream is shared
    mutable std::ifstream stream_;
};

// Writes beside the old file and then swaps the two, so a crash or a full disk never leaves half a file.
void write_file(const std::filesystem::path& path, ByteView bytes);

}  // namespace engine
