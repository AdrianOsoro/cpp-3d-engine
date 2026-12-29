#include "engine/base/files.hpp"

#include <stdexcept>

namespace engine {

InputFile::InputFile(const std::filesystem::path& path) : path_(path) {
    // Opening a pipe would wait, perhaps for ever, for somebody who writes to it, and a folder has no size.
    if (std::error_code ignored; !std::filesystem::is_regular_file(path, ignored)) {
        throw std::runtime_error("cannot read " + path.string() + ": there is no such file");
    }
    stream_.open(path, std::ios::binary | std::ios::ate);
    if (!stream_ || stream_.tellg() < 0) {
        throw std::runtime_error("cannot read " + path.string());
    }
    size_ = static_cast<std::uint64_t>(stream_.tellg());
}

Bytes InputFile::read(std::uint64_t from, std::size_t count) const {
    if (from > size_ || count > size_ - from) {
        throw std::runtime_error(path_.string() + " is cut short");
    }
    Bytes bytes(count);
    const std::scoped_lock lock(mutex_);
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(from));
    stream_.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(count));
    if (!stream_) {
        throw std::runtime_error("cannot read " + path_.string());
    }
    return bytes;
}

void write_file(const std::filesystem::path& path, ByteView bytes) {
    std::filesystem::path beside = path;
    beside += ".part";
    {
        std::ofstream stream(beside, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        stream.close();
        if (!stream) {
            std::error_code ignored;
            std::filesystem::remove(beside, ignored);
            throw std::runtime_error("cannot write " + path.string());
        }
    }
    std::error_code problem;
    std::filesystem::rename(beside, path, problem);
    if (problem) {
        throw std::runtime_error("cannot write " + path.string() + ": " + problem.message());
    }
}

}  // namespace engine
