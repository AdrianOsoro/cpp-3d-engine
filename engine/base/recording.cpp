#include "engine/base/recording.hpp"

#include <format>
#include <stdexcept>
#include <utility>

#include "engine/base/files.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kMagic = 0x44434552;  // "RECD"
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kLongestPiece = 1 << 20;  // a second is a few kilobytes

// With its number, so that pieces that were lost or changed places are noticed too.
std::uint64_t seal(ByteView piece, std::uint64_t number) { return checksum(piece) ^ (number + 1) * 0x9e3779b97f4a7c15; }

}  // namespace

RecordingWriter::RecordingWriter(const std::filesystem::path& path, ByteView head) : path_(path), stream_(path, std::ios::binary | std::ios::trunc) {
    ByteWriter start;
    start.number(kMagic);
    start.number(kVersion);
    stream_.write(reinterpret_cast<const char*>(start.view().data()), static_cast<std::streamsize>(start.size()));
    add(head);
}

void RecordingWriter::add(ByteView piece) {
    if (piece.size() > kLongestPiece) {
        throw std::length_error("a piece of a recording is too long");
    }
    ByteWriter out;
    out.number(static_cast<std::uint32_t>(piece.size()));
    out.number(seal(piece, pieces_++));
    out.bytes(piece);
    stream_.write(reinterpret_cast<const char*>(out.view().data()), static_cast<std::streamsize>(out.size()));
    stream_.flush();
    if (!stream_) {
        throw std::runtime_error(std::format("cannot write {}", path_.string()));
    }
}

Recording read_recording(const std::filesystem::path& path) {
    const InputFile file(path);
    const auto wrong = [&](std::string_view what) { return std::runtime_error(std::format("{}: {}", path.string(), what)); };
    std::uint64_t at = 8;
    if (file.size() < at) {
        throw wrong("this is no recording");
    }
    const Bytes start = file.read(0, 8);
    ByteReader reader(start);
    if (reader.number<std::uint32_t>() != kMagic) {
        throw wrong("this is no recording");
    }
    if (const auto version = reader.number<std::uint32_t>(); version != kVersion) {
        throw wrong(std::format("version {} of a recording cannot be read, only {}", version, kVersion));
    }
    Recording out;
    for (std::uint64_t number = 0; at < file.size(); ++number) {
        const std::uint64_t left = file.size() - at;
        std::uint32_t length = 0;
        std::uint64_t sum = 0;
        if (left >= 12) {
            const Bytes head = file.read(at, 12);
            ByteReader numbers(head);
            length = numbers.number<std::uint32_t>();
            sum = numbers.number<std::uint64_t>();
        }
        if (left < 12 || length > left - 12 || length > kLongestPiece) {
            out.problem = "the end is cut off";
            break;
        }
        Bytes piece = file.read(at + 12, length);
        if (seal(piece, number) != sum) {
            out.problem = std::format("piece {} is damaged", number);
            break;
        }
        at += 12 + length;
        if (number == 0) {
            out.head = std::move(piece);
        } else {
            out.pieces.push_back(std::move(piece));
        }
        if (number == 0 && at == file.size()) {
            return out;
        }
    }
    if (out.head.empty()) {
        throw wrong("its head is damaged or missing");
    }
    return out;
}

}  // namespace engine
