// A set of cells on one storey, at most 64 by 64, as one row of bits for each z. Rooms and flats have any shape, and
// most questions about them (does it hang together, do two of them share a wall) come down to a few bit operations.
#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace interior {

struct Cells {
    static constexpr int most = 64;
    std::array<std::uint64_t, most> row{};

    static bool on_sheet(int i, int j) { return i >= 0 && j >= 0 && i < most && j < most; }
    bool has(int i, int j) const { return on_sheet(i, j) && (row[static_cast<std::size_t>(j)] >> i & 1) != 0; }
    void add(int i, int j) {
        if (on_sheet(i, j)) {
            row[static_cast<std::size_t>(j)] |= std::uint64_t{1} << i;
        }
    }
    void remove(int i, int j) {
        if (on_sheet(i, j)) {
            row[static_cast<std::size_t>(j)] &= ~(std::uint64_t{1} << i);
        }
    }
    int count() const {
        int n = 0;
        for (const std::uint64_t r : row) {
            n += std::popcount(r);
        }
        return n;
    }
    bool none() const {
        for (const std::uint64_t r : row) {
            if (r != 0) {
                return false;
            }
        }
        return true;
    }

    template <typename Each>
    void each(Each f) const {
        for (int j = 0; j < most; ++j) {
            for (std::uint64_t r = row[static_cast<std::size_t>(j)]; r != 0; r &= r - 1) {
                f(std::countr_zero(r), j);
            }
        }
    }

    friend Cells operator&(Cells a, const Cells& b) {
        for (std::size_t j = 0; j < most; ++j) {
            a.row[j] &= b.row[j];
        }
        return a;
    }
    friend Cells operator|(Cells a, const Cells& b) {
        for (std::size_t j = 0; j < most; ++j) {
            a.row[j] |= b.row[j];
        }
        return a;
    }
    Cells without(const Cells& b) const {
        Cells a = *this;
        for (std::size_t j = 0; j < most; ++j) {
            a.row[j] &= ~b.row[j];
        }
        return a;
    }
    bool operator==(const Cells&) const = default;
};

struct Box {
    int i0 = Cells::most, j0 = Cells::most, i1 = -1, j1 = -1;  // both ends included
    int wide() const { return i1 - i0 + 1; }
    int deep() const { return j1 - j0 + 1; }
};

inline Box bounds(const Cells& cells) {
    Box box;
    std::uint64_t all = 0;
    for (int j = 0; j < Cells::most; ++j) {
        const std::uint64_t r = cells.row[static_cast<std::size_t>(j)];
        if (r != 0) {
            box.j0 = box.j1 < 0 ? j : box.j0;
            box.j1 = j;
            all |= r;
        }
    }
    if (all != 0) {
        box.i0 = std::countr_zero(all);
        box.i1 = 63 - std::countl_zero(all);
    }
    return box;
}

inline Cells filled(int i0, int j0, int i1, int j1) {
    Cells cells;
    for (int j = j0; j <= j1; ++j) {
        for (int i = i0; i <= i1; ++i) {
            cells.add(i, j);
        }
    }
    return cells;
}

// Everything in `cells` and right beside it; with corners also diagonally.
inline Cells spread(const Cells& cells, bool corners) {
    Cells out;
    for (std::size_t j = 0; j < Cells::most; ++j) {
        const std::uint64_t r = cells.row[j];
        const std::uint64_t wide = r | r << 1 | r >> 1, other = corners ? wide : r;
        out.row[j] |= wide;
        if (j > 0) {
            out.row[j - 1] |= other;
        }
        if (j + 1 < Cells::most) {
            out.row[j + 1] |= other;
        }
    }
    return out;
}

// What can be reached from `from` without leaving `within`.
inline Cells flood(const Cells& from, const Cells& within) {
    std::size_t top = 0, end = Cells::most;
    while (top < end && within.row[top] == 0) {
        ++top;
    }
    while (end > top && within.row[end - 1] == 0) {
        --end;
    }
    Cells seen = from & within;
    for (bool grew = true; grew;) {
        grew = false;
        // One sweep down and one up; along a row the bits run on until they hit a wall.
        const auto step = [&](std::size_t j, std::uint64_t beside) {
            const std::uint64_t free = within.row[j];
            std::uint64_t r = seen.row[j] | (beside & free);
            for (std::uint64_t before = 0; before != r;) {
                before = r;
                r |= (r << 1 | r >> 1) & free;
            }
            grew = grew || r != seen.row[j];
            seen.row[j] = r;
        };
        for (std::size_t j = top; j < end; ++j) {
            step(j, j > top ? seen.row[j - 1] : 0);
        }
        for (std::size_t j = end; j-- > top;) {
            step(j, j + 1 < end ? seen.row[j + 1] : 0);
        }
    }
    return seen;
}

inline Cells first_of(const Cells& cells) {
    Cells one;
    for (std::size_t j = 0; j < Cells::most; ++j) {
        if (cells.row[j] != 0) {
            one.row[j] = cells.row[j] & (~cells.row[j] + 1);
            break;
        }
    }
    return one;
}

inline bool in_one_piece(const Cells& cells) { return flood(first_of(cells), cells) == cells; }

}  // namespace interior
