#include "engine/voxel/section.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

// The bytes: u8 kind, u8 bits, u16 number of palette entries, the entries as u16, then
//   kind 0 (grid): the place in the palette of each cell, `bits` (1, 2, 4, 8 or 16) for each, lowest bits first;
//   kind 1 (runs): the place in the palette (`bits` is 8 or 16) and a u8 with the length less one, again and again.
// Runs win where the ground is made of layers, the grid where blocks are mixed. pack() takes the smaller.

namespace engine {

namespace {

constexpr std::uint8_t kGrid = 0, kRuns = 1;
constexpr std::size_t kHead = 4, kLongestRun = 256;

unsigned bits_for(std::size_t entries) {
    unsigned bits = 1;
    while ((std::size_t{1} << bits) < entries) {
        bits *= 2;  // never across a byte, so one shift and one mask find a cell
    }
    return bits;
}

std::size_t u16_at(ByteView bytes, std::size_t at) { return static_cast<std::size_t>(bytes[at] | bytes[at + 1] << 8); }

// Finds the place of a number in the palette. As large as all numbers there are, so it is a plain look-up; it stays
// allocated for the thread, and only the entries that were used are wiped.
class PaletteFinder {
public:
    std::uint16_t place_of(CellId id) {
        if (places_[id] == 0) {
            entries_.push_back(id);
            places_[id] = static_cast<std::uint16_t>(entries_.size());
        }
        return static_cast<std::uint16_t>(places_[id] - 1);
    }
    const std::vector<CellId>& entries() const { return entries_; }
    void clear() {
        for (const CellId id : entries_) {
            places_[id] = 0;
        }
        entries_.clear();
    }

private:
    std::vector<std::uint16_t> places_ = std::vector<std::uint16_t>(0x10000);
    std::vector<CellId> entries_;
};

// A program for any PC (preset "ship") has this twice and takes the second where the processor has AVX-512, which looks up 32 cells at once: 2.7 us instead
// of 7.6. All else gains nothing by it that could be measured. The sanitizers cannot do with such a choice at the start, and a build for one PC needs none.
#if defined(__AVX2__) && !defined(__AVX512BW__) && defined(__GNUC__) && !defined(__clang__)
[[gnu::target_clones("default", "arch=x86-64-v4")]]
#endif
void unpack_bytes(ByteView bytes, CellsSpan cells) {
    const std::size_t entries = u16_at(bytes, 2);
    std::array<CellId, 256> small_palette{};
    for (std::size_t i = 0; i < std::min(entries, small_palette.size()); ++i) {
        small_palette[i] = static_cast<CellId>(u16_at(bytes, kHead + 2 * i));
    }
    const std::uint8_t* from = bytes.data() + kHead + 2 * entries;
    const std::uint8_t* const end = bytes.data() + bytes.size();
    const unsigned bits = bytes[1];
    const auto wide = [&](const std::uint8_t* at) { return static_cast<CellId>(u16_at(bytes, kHead + 2 * static_cast<std::size_t>(at[0] | at[1] << 8))); };
    CellId* to = cells.data();
    if (bytes[0] == kRuns) {
        for (const std::size_t step = bits / 8 + 1; from != end; from += step) {
            const std::size_t length = from[step - 1] + std::size_t{1};
            std::fill_n(to, length, bits == 8 ? small_palette[from[0]] : wide(from));
            to += length;
        }
    } else if (bits == 16) {
        for (; from != end; from += 2) {
            *to++ = wide(from);
        }
    } else {
        const unsigned mask = (1U << bits) - 1;
        for (; from != end; ++from) {
            for (unsigned shift = 0; shift < 8; shift += bits) {
                *to++ = small_palette[*from >> shift & mask];
            }
        }
    }
}

}  // namespace

PackedSection PackedSection::holding(Bytes bytes) {
    PackedSection section;
    bytes.shrink_to_fit();
    section.bytes_ = std::make_shared<const Bytes>(std::move(bytes));
    return section;
}

namespace {

// Cells that follow each other and are equal.
struct Stretch {
    std::uint16_t place;  // in the palette
    std::uint16_t first;  // of these cells
};

// Finds all stretches, in order. Most are long, so where one goes on for 32 cells they are looked at together.
void find_stretches(CellsView cells, PaletteFinder& palette, std::vector<Stretch>& out) {
    constexpr std::size_t kTogether = 32;
    CellId now = cells[0];
    out.assign(1, {palette.place_of(now), 0});
    for (std::size_t from = 0; from < kSectionCells; from += kTogether) {
        unsigned differs = 0;
        for (std::size_t i = from; i < from + kTogether; ++i) {
            differs |= static_cast<unsigned>(cells[i] ^ now);
        }
        for (std::size_t i = from; differs != 0 && i < from + kTogether; ++i) {
            if (cells[i] != now) {
                now = cells[i];
                out.push_back({palette.place_of(now), static_cast<std::uint16_t>(i)});
            }
        }
    }
}

// The places in the palette, `bits` for each.
template <unsigned kBits>
void write_grid(std::span<const std::uint16_t, kSectionCells> places, std::uint8_t* to) {
    constexpr std::size_t kInAByte = 8 / kBits;
    for (std::size_t i = 0; i < kSectionCells / kInAByte; ++i) {
        unsigned byte = 0;
        for (std::size_t j = 0; j < kInAByte; ++j) {
            byte |= static_cast<unsigned>(places[i * kInAByte + j]) << (j * kBits);
        }
        to[i] = static_cast<std::uint8_t>(byte);
    }
}

}  // namespace

PackedSection PackedSection::pack(CellsView cells) {
    thread_local PaletteFinder palette;
    thread_local std::vector<Stretch> stretches;
    palette.clear();
    find_stretches(cells, palette, stretches);
    const std::size_t entries = palette.entries().size();
    if (entries == 1) {
        return PackedSection(cells[0]);
    }
    const auto end_of = [&](std::size_t i) { return i + 1 < stretches.size() ? std::size_t{stretches[i + 1].first} : kSectionCells; };
    std::size_t runs = 0;
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        runs += (end_of(i) - stretches[i].first + kLongestRun - 1) / kLongestRun;
    }
    const unsigned grid_bits = bits_for(entries), run_bits = std::max(8U, grid_bits);
    const bool as_runs = runs * (run_bits / 8 + 1) < kSectionCells * grid_bits / 8;

    ByteWriter out;
    out.number(as_runs ? kRuns : kGrid);
    out.number(static_cast<std::uint8_t>(as_runs ? run_bits : grid_bits));
    out.number(static_cast<std::uint16_t>(entries));
    for (const CellId id : palette.entries()) {
        out.number(id);
    }
    Bytes bytes = out.take();
    const std::size_t body = bytes.size();
    bytes.resize(body + (as_runs ? runs * (run_bits / 8 + 1) : kSectionCells * grid_bits / 8));
    std::uint8_t* to = bytes.data() + body;
    if (as_runs) {
        for (std::size_t i = 0; i < stretches.size(); ++i) {
            for (std::size_t from = stretches[i].first; from < end_of(i); from += kLongestRun) {
                *to++ = static_cast<std::uint8_t>(stretches[i].place & 0xff);
                if (run_bits == 16) {
                    *to++ = static_cast<std::uint8_t>(stretches[i].place >> 8);
                }
                *to++ = static_cast<std::uint8_t>(std::min(end_of(i) - from, kLongestRun) - 1);
            }
        }
        return holding(std::move(bytes));
    }
    thread_local std::array<std::uint16_t, kSectionCells> places;
    for (std::size_t i = 0; i < stretches.size(); ++i) {
        std::fill(places.begin() + stretches[i].first, places.begin() + static_cast<std::ptrdiff_t>(end_of(i)), stretches[i].place);
    }
    switch (grid_bits) {
        case 1: write_grid<1>(places, to); break;
        case 2: write_grid<2>(places, to); break;
        case 4: write_grid<4>(places, to); break;
        case 8: write_grid<8>(places, to); break;
        default:
            for (std::size_t i = 0; i < kSectionCells; ++i) {
                to[2 * i] = static_cast<std::uint8_t>(places[i] & 0xff);
                to[2 * i + 1] = static_cast<std::uint8_t>(places[i] >> 8);
            }
    }
    return holding(std::move(bytes));
}

PackedSection PackedSection::from_bytes(Bytes bytes, std::size_t names) {
    const auto need = [](bool good) {
        if (!good) {
            throw std::runtime_error("a section is damaged");
        }
    };
    need(bytes.size() >= kHead);
    const unsigned kind = bytes[0], bits = bytes[1];
    const std::size_t entries = u16_at(bytes, 2), body = kHead + 2 * entries;
    need(entries >= 2 && entries <= kSectionCells && bytes.size() >= body);
    for (std::size_t i = 0; i < entries; ++i) {
        const std::size_t id = u16_at(bytes, kHead + 2 * i);
        need(id < names || id == kUnknown);
    }
    if (kind == kRuns) {
        need(bits == 8 || bits == 16);
        const std::size_t step = bits / 8 + 1;
        need((bytes.size() - body) % step == 0);
        std::size_t cells = 0;
        for (std::size_t at = body; at < bytes.size(); at += step) {
            need((bits == 8 ? bytes[at] : u16_at(bytes, at)) < entries);
            cells += bytes[at + step - 1] + std::size_t{1};
        }
        need(cells == kSectionCells);
    } else {
        need(kind == kGrid && bits == bits_for(entries) && bytes.size() == body + kSectionCells * bits / 8);
        // With a full palette every pattern of bits is a good one.
        if (entries != std::size_t{1} << bits) {
            for (std::size_t i = 0; i < kSectionCells; ++i) {
                const std::size_t place = bits == 16 ? u16_at(bytes, body + 2 * i)
                                                     : bytes[body + i * bits / 8] >> (i * bits % 8) & ((1U << bits) - 1);
                need(place < entries);
            }
        }
    }
    return holding(std::move(bytes));
}

std::vector<CellId> PackedSection::kinds() const {
    if (same_everywhere()) {
        return {everywhere_};
    }
    std::vector<CellId> out(u16_at(*bytes_, 2));
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<CellId>(u16_at(*bytes_, kHead + 2 * i));
    }
    return out;
}

PackedSection PackedSection::renumbered(std::span<const CellId> new_ids) const {
    const auto renumber = [&](std::size_t id) { return id == kUnknown ? kUnknown : new_ids[id]; };
    if (same_everywhere()) {
        return PackedSection(renumber(everywhere_));
    }
    Bytes bytes = *bytes_;
    for (std::size_t i = 0; i < u16_at(bytes, 2); ++i) {
        const CellId id = renumber(u16_at(bytes, kHead + 2 * i));
        bytes[kHead + 2 * i] = static_cast<std::uint8_t>(id & 0xff);
        bytes[kHead + 2 * i + 1] = static_cast<std::uint8_t>(id >> 8);
    }
    return holding(std::move(bytes));
}

void PackedSection::unpack(CellsSpan cells) const {
    if (same_everywhere()) {
        std::ranges::fill(cells, everywhere_);
    } else {
        unpack_bytes(*bytes_, cells);
    }
}

}  // namespace engine
