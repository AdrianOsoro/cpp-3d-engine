// Files that must survive a power cut and notice damage: saved games. (Files that are made once and only read afterwards
// need no more than write_file.)
//   4 letters that say what it is, u32 version, u64 length of the rest, u64 seal, then the rest.
// The seal is the rest's checksum with the version mixed in: a damaged version must not pass for a newer one. All of this has
// to stay so in every version.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/base/bytes.hpp"

namespace engine {

// The file is whole, but a newer program wrote it. It must be left alone.
struct NewerVersion : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The same file again beside it, one save older.
std::filesystem::path older_of(const std::filesystem::path& path);

// First everything is written to a file beside it and brought to the disk; then the old file gets a second name; then the new
// one takes its place. Whenever the power goes, a whole file has this name. Throws std::runtime_error if it cannot be done,
// and then the newest whole file is still there.
void write_sealed(const std::filesystem::path& path, std::string_view what, std::uint32_t version, ByteView content);

struct SealedFile {
    std::filesystem::path path;
    std::string_view what;
    std::uint32_t version = 0;
    Bytes content;
};
// Several files that belong together: whenever the program or the power ends, either all of them are the new ones or none,
// once finish_together() has been called. All are first written beside the old ones; then a list of them, `list`, is brought to the
// disk, and with it the matter is decided; then each takes its place. They must lie in or below the folder of the list.
// Throws std::runtime_error if it cannot be done. Were they decided on by then, the next call of either function finishes it.
// `witness` is a file whose content every program changes when it begins to use the folder, after finish_together(). By it a list is
// told from one that is out of date because somebody else has written since.
void write_sealed_together(const std::filesystem::path& list, const std::filesystem::path& witness, std::span<const SealedFile> files);
// To be called before any of the files is read: puts in their places those that were decided on, if the program ended in between.
// Only if that is possible for all: when another program has written here since, or one of them is lost, none is put anywhere. They
// and the list are set aside then, and this returns what to tell the player. Otherwise it returns nothing.
std::string finish_together(const std::filesystem::path& list);

struct Unsealed {
    std::uint32_t version = 0;
    Bytes content;
    std::string problem;  // not empty if the newest file was damaged and an older one had to do
};
// The newest whole one of the two files, or nothing if there is neither. A damaged file is given the name ....damaged (or
// ....damaged2 and so on), so that it can be looked at and never pushes out a good one. Damaged is also one that the disk itself
// cannot read (EIO). If both are damaged there is only a `problem`, and version 0. Throws NewerVersion, and std::runtime_error if a
// file is there but cannot be read for another reason: it is most likely whole, so nobody should go on with an older one.
std::optional<Unsealed> read_sealed(const std::filesystem::path& path, std::string_view what, std::uint32_t newest_version);

}  // namespace engine
