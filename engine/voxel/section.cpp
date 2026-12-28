#include "engine/voxel/section.hpp"

#include <algorithm>
#include <stdexcept>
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

}  // namespace

PackedSection PackedSection::pack(CellsView cells) {
    thread_local PaletteFinder palette;
    thread_local std::array<std::uint16_t, kSectionCells> places;
    palette.clear();
    std::size_t runs = 0, run = kLongestRun;
    std::uint16_t place = 0;
    for (std::size_t i = 0; i < kSectionCells; ++i) {
        const bool goes_on = i > 0 && cells[i] == cells[i - 1];
        if (!goes_on) {
            place = palette.place_of(cells[i]);
        }
        if (!goes_on || run == kLongestRun) {
            ++runs;
            run = 0;
        }
        ++run;
        places[i] = place;
    }
    const std::size_t entries = palette.entries().size();
    if (entries == 1) {
        return PackedSection(cells[0]);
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
    PackedSection packed;
    if (as_runs) {
        for (std::size_t i = 0; i < kSectionCells;) {
            std::size_t end = i + 1;
            while (end < kSectionCells && end - i < kLongestRun && places[end] == places[i]) {
                ++end;
            }
            if (run_bits == 8) {
                out.number(static_cast<std::uint8_t>(places[i]));
            } else {
                out.number(places[i]);
            }
            out.number(static_cast<std::uint8_t>(end - i - 1));
            i = end;
        }
        packed.bytes_ = out.take();
        packed.bytes_.shrink_to_fit();
        return packed;
    }
    packed.bytes_ = out.take();
    const std::size_t body = packed.bytes_.size();
    packed.bytes_.resize(body + kSectionCells * grid_bits / 8);
    std::uint8_t* to = packed.bytes_.data() + body;
    if (grid_bits == 16) {
        for (std::size_t i = 0; i < kSectionCells; ++i) {
            to[2 * i] = static_cast<std::uint8_t>(places[i] & 0xff);
            to[2 * i + 1] = static_cast<std::uint8_t>(places[i] >> 8);
        }
    } else {
        const std::size_t in_a_byte = 8 / grid_bits;
        for (std::size_t i = 0; i < kSectionCells; i += in_a_byte) {
            unsigned byte = 0;
            for (std::size_t j = 0; j < in_a_byte; ++j) {
                byte |= static_cast<unsigned>(places[i + j]) << (j * grid_bits);
            }
            to[i / in_a_byte] = static_cast<std::uint8_t>(byte);
        }
    }
    return packed;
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
    PackedSection packed;
    packed.bytes_ = std::move(bytes);
    return packed;
}

PackedSection PackedSection::renumbered(std::span<const CellId> new_ids) const {
    const auto renumber = [&](std::size_t id) { return id == kUnknown ? kUnknown : new_ids[id]; };
    PackedSection out = *this;
    if (same_everywhere()) {
        out.everywhere_ = renumber(everywhere_);
        return out;
    }
    for (std::size_t i = 0; i < u16_at(bytes_, 2); ++i) {
        const CellId id = renumber(u16_at(bytes_, kHead + 2 * i));
        out.bytes_[kHead + 2 * i] = static_cast<std::uint8_t>(id & 0xff);
        out.bytes_[kHead + 2 * i + 1] = static_cast<std::uint8_t>(id >> 8);
    }
    return out;
}

void PackedSection::unpack_part(Int3 low, Int3 count, CellId* to, std::size_t step_z, std::size_t step_y) const {
    const auto each_row = [&](auto row) {
        for (int y = 0; y < count.y; ++y) {
            for (int z = 0; z < count.z; ++z) {
                row(cell_index(low.x, low.y + y, low.z + z), to + static_cast<std::size_t>(z) * step_z + static_cast<std::size_t>(y) * step_y);
            }
        }
    };
    const auto width = static_cast<std::size_t>(count.x);
    if (same_everywhere()) {
        each_row([&](std::size_t, CellId* row) { std::fill_n(row, width, everywhere_); });
        return;
    }
    const std::uint8_t* const palette = bytes_.data() + kHead;
    const std::uint8_t* const body = palette + 2 * u16_at(bytes_, 2);
    const unsigned bits = bytes_[1];
    const auto look_up = [&](std::size_t place) { return static_cast<CellId>(palette[2 * place] | palette[2 * place + 1] << 8); };
    if (bytes_[0] == kGrid) {
        each_row([&](std::size_t from, CellId* row) {
            for (std::size_t i = from; i < from + width; ++i) {
                *row++ = look_up(bits == 16 ? static_cast<std::size_t>(body[2 * i] | body[2 * i + 1] << 8) : body[i * bits / 8] >> (i * bits % 8) & ((1U << bits) - 1));
            }
        });
        return;
    }
    // The rows come in the same order as the runs, so one walk along the runs finds them all.
    const std::size_t step = bits / 8 + 1;
    const std::uint8_t* run = body;
    std::size_t end = run[step - 1] + std::size_t{1};  // the first cell behind this run
    each_row([&](std::size_t from, CellId* row) {
        for (std::size_t i = from; i < from + width;) {
            while (end <= i) {
                run += step;
                end += run[step - 1] + std::size_t{1};
            }
            const std::size_t last = std::min(end, from + width);
            row = std::fill_n(row, last - i, look_up(bits == 8 ? run[0] : static_cast<std::size_t>(run[0] | run[1] << 8)));
            i = last;
        }
    });
}

void PackedSection::unpack(CellsSpan cells) const {
    if (same_everywhere()) {
        std::ranges::fill(cells, everywhere_);
        return;
    }
    const std::size_t entries = u16_at(bytes_, 2);
    std::array<CellId, 256> small_palette{};
    for (std::size_t i = 0; i < std::min(entries, small_palette.size()); ++i) {
        small_palette[i] = static_cast<CellId>(u16_at(bytes_, kHead + 2 * i));
    }
    const std::uint8_t* from = bytes_.data() + kHead + 2 * entries;
    const std::uint8_t* const end = bytes_.data() + bytes_.size();
    const unsigned bits = bytes_[1];
    const auto wide = [&](const std::uint8_t* at) { return static_cast<CellId>(u16_at(bytes_, kHead + 2 * static_cast<std::size_t>(at[0] | at[1] << 8))); };
    CellId* to = cells.data();
    if (bytes_[0] == kRuns) {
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

}  // namespace engine
