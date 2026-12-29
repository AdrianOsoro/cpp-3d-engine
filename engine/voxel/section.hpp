// A section: 32 x 32 x 32 cells, the unit that is loaded, meshed and drawn as a whole. A cell holds a number; what the
// number means is up to the game, which keeps a list of names for them (see region_file.hpp).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/base/ints.hpp"

namespace engine {

using CellId = std::uint16_t;
inline constexpr CellId kEmpty = 0;
// Nobody has said yet what is here. It is not drawn, and it hides what touches it, so that the edge of what is loaded
// does not show as a wall.
inline constexpr CellId kUnknown = 0xffff;

inline constexpr int kSectionEdge = 32;
inline constexpr std::size_t kSectionCells = 32 * 32 * 32;

// Layer by layer from the bottom: the ground is made of layers, so equal cells lie next to each other in memory.
constexpr std::size_t cell_index(int x, int y, int z) {
    return static_cast<std::size_t>(y << 10 | z << 5 | x);
}

using CellsView = std::span<const CellId, kSectionCells>;
using CellsSpan = std::span<CellId, kSectionCells>;
using Cells = std::array<CellId, kSectionCells>;  // 64 KB: keep a few to work in, and the world itself packed

// A section as small as it easily gets: the few numbers that occur in it (its palette), and for each cell only the place in
// that palette. The same bytes stand in the file and in memory, so loading is only checking.
// The bytes never change once they are made, so copies share them: a whole region is copied in microseconds.
class PackedSection {
public:
    PackedSection() = default;  // all empty
    explicit PackedSection(CellId everywhere) : everywhere_(everywhere) {}

    static PackedSection pack(CellsView cells);
    // Checks everything unpack() relies on and throws std::runtime_error if it is wrong. Every number must be below `names`
    // or be kUnknown.
    static PackedSection from_bytes(Bytes bytes, std::size_t names);

    void unpack(CellsSpan cells) const;

    // Nine in ten sections are nothing but air or nothing but rock. They have no bytes at all.
    bool same_everywhere() const { return bytes_ == nullptr; }
    CellId everywhere() const { return everywhere_; }
    std::vector<CellId> kinds() const;  // the numbers in it, each once, kUnknown too
    ByteView bytes() const { return bytes_ ? ByteView(*bytes_) : ByteView(); }

    // The same section where id now means new_ids[id]. Only the palette changes, so this takes next to no time.
    PackedSection renumbered(std::span<const CellId> new_ids) const;

    friend bool operator==(const PackedSection& a, const PackedSection& b) {
        return a.everywhere_ == b.everywhere_ && (a.bytes_ == b.bytes_ || (a.bytes_ && b.bytes_ && *a.bytes_ == *b.bytes_));
    }

private:
    static PackedSection holding(Bytes bytes);

    CellId everywhere_ = kEmpty;
    std::shared_ptr<const Bytes> bytes_;
};

}  // namespace engine
