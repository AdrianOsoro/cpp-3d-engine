// A game written down while it is played, so that it can be played again: a head that the game fills as it likes, then one
// piece for each second. Every piece carries its length and checksum and is handed to the system at once, so after a crash all
// but the last second is there.
//   "RECD", u32 version, then pieces: u32 length, u64 checksum of the content with the piece's number mixed in, the content.
//   The first piece is the head.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "engine/base/bytes.hpp"

namespace engine {

class RecordingWriter {
public:
    // Both throw std::runtime_error if the disk does not take it.
    RecordingWriter(const std::filesystem::path& path, ByteView head);
    void add(ByteView piece);

private:
    std::filesystem::path path_;
    std::ofstream stream_;
    std::uint64_t pieces_ = 0;
};

struct Recording {
    Bytes head;
    std::vector<Bytes> pieces;
    std::string problem;  // not empty if the end is cut off or damaged: the pieces before it are whole
};
// Throws std::runtime_error if there is no whole head, or if another version wrote it.
Recording read_recording(const std::filesystem::path& path);

}  // namespace engine
