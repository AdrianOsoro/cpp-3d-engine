#include "engine/voxel/mesh.hpp"

#include <algorithm>
#include <bit>
#include <concepts>
#include <ranges>

#include "engine/voxel/rectangles.hpp"

// How it works. Most cells are plain cubes, so they are handled 32 at a time: one 64-bit number says for a whole row which
// cells are solid cubes, another which cells hide what touches them. "Solid here and nothing hiding it beyond" is then a
// shift and two bit operations for 32 faces. Only the faces that are left look at the cells again, to compare materials.
// Shapes such as stairs come one by one; their rectangles were worked out by the LookTable and are joined by sorting.

namespace engine {

namespace {

constexpr std::array<std::array<int, 3>, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

std::array<int, 3> place_on(Side side, int along, int u, int v) {
    std::array<int, 3> p{};
    p[static_cast<std::size_t>(axis_of(side))] = along;
    p[static_cast<std::size_t>(u_axis_of(side))] = u;
    p[static_cast<std::size_t>(v_axis_of(side))] = v;
    return p;
}

// Calls visit(i) for each bit i that is set, from the lowest up.
template <std::invocable<int> Visit>
void each_bit(std::uint64_t bits, Visit visit) {
    for (; bits != 0; bits &= bits - 1) {
        visit(std::countr_zero(bits));
    }
}

}  // namespace

Borders Borders::of(const PackedSection& section, CellsView cells) {
    Borders borders;
    borders.everywhere_ = section.everywhere();
    if (section.same_everywhere()) {
        return borders;
    }
    borders.cells_.reserve(6 * 1024);
    for (const Side side : kSides) {
        for (int v = 0; v < kSectionEdge; ++v) {
            for (int u = 0; u < kSectionEdge; ++u) {
                const auto p = place_on(side, is_positive(side) ? kSectionEdge - 1 : 0, u, v);
                borders.cells_.push_back(cells[cell_index(p[0], p[1], p[2])]);
            }
        }
    }
    return borders;
}

Mesh Mesher::build(const LookTable& looks, CellsView cells, const std::array<const Borders*, 6>& neighbours, std::span<const RimCell> rim) {
    take_cells(cells, neighbours, rim);
    sort_cells(looks);
    for (const Side side : kSides) {
        cube_faces(looks, side);
        skirt(looks, side);
    }
    shape_faces(looks);
    join_pieces();

    Mesh mesh;
    std::size_t total = 0;
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        total += parts_[i].size();
        mesh.starts[i + 1] = static_cast<std::uint32_t>(total);
    }
    mesh.vertices.reserve(total);
    for (std::vector<Vertex>& part : parts_) {
        mesh.vertices.insert(mesh.vertices.end(), part.begin(), part.end());
        part.clear();
    }
    mesh.shading = shading_near(mesh.vertices);
    return mesh;
}

// Most sections have faces only in a few layers: the ground of a street needs less than 1 KB, all 34 layers would be 5 KB.
ShadingCells Mesher::shading_near(std::span<const Vertex> vertices) const {
    if (vertices.empty()) {
        return {};
    }
    const auto [lowest, highest] = std::ranges::minmax(vertices | std::views::transform(&Vertex::y));
    // One cell further for the neighbours of the outermost faces, and another in case the card rounds a place just beyond them.
    const int low = std::max(lowest / 16 - 2, -1), high = std::min((highest + 15) / 16 + 1, kSectionEdge);
    ShadingCells shading(low, high);
    std::uint64_t any = 0;
    for (int y = low; y <= high; ++y) {
        for (int z = -1; z <= kSectionEdge; ++z) {
            const std::uint64_t row = shading_[row_at(y + 1, z + 1)];
            shading.set_row(y, z, row);
            any |= row;
        }
    }
    return any != 0 ? shading : ShadingCells();
}

void Mesher::take_cells(CellsView cells, const std::array<const Borders*, 6>& neighbours, std::span<const RimCell> rim) {
    cells_.fill(kUnknown);
    for (const RimCell& cell : rim) {
        cells_[cell_at(cell.at.x + 1, cell.at.y + 1, cell.at.z + 1)] = cell.id;
    }
    for (int y = 0; y < kSectionEdge; ++y) {
        for (int z = 0; z < kSectionEdge; ++z) {
            std::copy_n(cells.data() + cell_index(0, y, z), kSectionEdge, cells_.data() + cell_at(1, y + 1, z + 1));
        }
    }
    for (const Side side : kSides) {
        const Borders* beyond = neighbours[index_of(side)];
        for (int v = 0; beyond != nullptr && v < kSectionEdge; ++v) {
            for (int u = 0; u < kSectionEdge; ++u) {
                const auto p = place_on(side, is_positive(side) ? kPadded - 1 : 0, u + 1, v + 1);
                cells_[cell_at(p[0], p[1], p[2])] = beyond->at(opposite(side), u, v);
            }
        }
    }
}

void Mesher::sort_cells(const LookTable& looks) {
    shapes_.clear();
    for (int y = 0; y < kPadded; ++y) {
        for (int z = 0; z < kPadded; ++z) {
            CellId* const row = cells_.data() + cell_at(0, y, z);
            std::uint64_t solid = 0, other = 0, closed = 0, shading = 0;
            std::array<std::uint64_t, 6> hides{};
            for (int x = 0; x < kPadded;) {
                // Neighbours along x are mostly equal, so a whole run is handled at once.
                int end = x + 1;
                while (end < kPadded && row[end] == row[x]) {
                    ++end;
                }
                const CellId id = row[x];
                const std::uint16_t traits = looks.traits(id);
                const std::uint64_t bits = ((std::uint64_t{1} << (end - x)) - 1) << x;
                solid |= (traits & LookTable::kSolidCube) != 0 ? bits : 0;
                closed |= (traits & LookTable::kClosed) != 0 ? bits : 0;
                shading |= (traits & LookTable::kShades) != 0 ? bits : 0;
                for (const Side side : kSides) {
                    hides[index_of(side)] |= (traits & LookTable::hides(side)) != 0 ? bits : 0;
                }
                if ((traits & (LookTable::kOtherCube | LookTable::kShape)) != 0) {
                    for (; x < end; ++x) {
                        std::uint16_t own = traits;
                        if ((traits & LookTable::kFillsUnderItself) != 0 && y + 1 < kPadded) {
                            const CellId above = cells_[cell_at(x, y + 1, z)];
                            if (looks.traits(above) != 0 && above != kUnknown && looks.body(above) == looks.body(id)) {
                                row[x] = looks.filled(id);
                                own = looks.traits(row[x]);
                            }
                        }
                        const bool inside = x > 0 && y > 0 && z > 0 && x < kPadded - 1 && y < kPadded - 1 && z < kPadded - 1;
                        if ((own & LookTable::kOtherCube) != 0) {
                            other |= std::uint64_t{1} << x;
                        } else if (inside && (own & LookTable::kShape) != 0) {
                            shapes_.push_back(static_cast<std::uint32_t>(cell_at(x, y, z)));
                        }
                    }
                }
                x = end;
            }
            const std::size_t at = row_at(y, z);
            solid_[at] = solid;
            other_[at] = other;
            closed_[at] = closed;
            shading_[at] = shading;
            for (std::size_t side = 0; side < 6; ++side) {
                hides_[side][at] = hides[side];
            }
        }
    }
}

// The cells of a row whose `side` is hidden by the cell beyond.
std::uint64_t Mesher::hidden_row(Side side, int y, int z) const {
    const Rows& beyond = hides_[index_of(opposite(side))];
    switch (side) {
        case Side::east: return beyond[row_at(y, z)] >> 1;
        case Side::west: return beyond[row_at(y, z)] << 1;
        case Side::up: return beyond[row_at(y + 1, z)];
        case Side::down: return beyond[row_at(y - 1, z)];
        case Side::south: return beyond[row_at(y, z + 1)];
        case Side::north: return beyond[row_at(y, z - 1)];
    }
    return 0;
}

void Mesher::cube_faces(const LookTable& looks, Side side) {
    constexpr std::uint64_t kInside = 0xffffffffULL << 1;
    const auto step = kSteps[index_of(side)];
    const auto onward = static_cast<std::ptrdiff_t>(step[0] + kPadded * (step[2] + kPadded * step[1]));
    std::array<std::array<std::uint32_t, kSectionEdge>, kSectionEdge> planes{};  // plane, then v: bits along u
    for (int y = 1; y <= kSectionEdge; ++y) {
        for (int z = 1; z <= kSectionEdge; ++z) {
            const std::uint64_t open = ~hidden_row(side, y, z) & kInside;
            std::uint64_t shows = solid_[row_at(y, z)] & open;
            each_bit(other_[row_at(y, z)] & open, [&](int x) {
                const std::size_t at = cell_at(x, y, z);
                const CellId beyond = cells_[static_cast<std::size_t>(static_cast<std::ptrdiff_t>(at) + onward)];
                const ShapeFace whole{side, true, 0, 0, 0, kFine, kFine};
                const bool same = looks.traits(beyond) != 0 && looks.body(beyond) == looks.body(cells_[at]) && looks.covers(beyond, opposite(side), whole);
                shows |= same ? 0 : std::uint64_t{1} << x;
            });
            if (shows == 0) {
                continue;
            }
            const auto row = static_cast<std::uint32_t>(shows >> 1);
            const auto iy = static_cast<std::size_t>(y - 1), iz = static_cast<std::size_t>(z - 1);
            if (axis_of(side) == 1) {
                planes[iy][iz] = row;
            } else if (axis_of(side) == 2) {
                planes[iz][iy] = row;
            } else {
                each_bit(row, [&](int x) { planes[static_cast<std::size_t>(x)][iy] |= 1U << iz; });
            }
        }
    }
    for (int plane = 0; plane < kSectionEdge; ++plane) {
        const auto key = [&](int u, int v) {
            const auto p = place_on(side, plane + 1, u + 1, v + 1);
            return looks.face_key(cells_[cell_at(p[0], p[1], p[2])], side);
        };
        join_squares(planes[static_cast<std::size_t>(plane)], key, [&](int u0, int v0, int u1, int v1) {
            const std::uint32_t both = key(u0, v0);
            add(both >> 16, {side, (plane + (is_positive(side) ? 1 : 0)) * kFine, u0 * kFine, v0 * kFine, u1 * kFine, v1 * kFine}, both & 0xffff);
        });
    }
}

void Mesher::skirt(const LookTable& looks, Side side) {
    // A neighbour of another level is at most about two cells higher or lower, so only hidden faces that close to an open
    // place are needed. Without this limit every section under the ground would have six full walls.
    constexpr int kReach = 2;
    const int plane = is_positive(side) ? kSectionEdge : 1;
    std::array<std::uint64_t, kPadded> open{}, near{};
    std::array<std::uint32_t, kSectionEdge> rows{};
    bool any = false;
    const auto bit = [](std::uint64_t row, int x) { return row >> x & 1; };
    for (int v = 0; v < kPadded; ++v) {
        for (int u = 0; u < kPadded; ++u) {
            const auto p = place_on(side, plane, u, v);
            const std::size_t row = row_at(p[1], p[2]);
            const auto i = static_cast<std::size_t>(v);
            open[i] |= (bit(closed_[row], p[0]) ^ 1) << u;
            if (u > 0 && v > 0 && u <= kSectionEdge && v <= kSectionEdge) {
                const std::uint64_t hidden = bit(solid_[row] & hidden_row(side, p[1], p[2]), p[0]);
                rows[i - 1] |= static_cast<std::uint32_t>(hidden << (u - 1));
            }
        }
        any = any || open[static_cast<std::size_t>(v)] != 0;
    }
    if (!any) {
        return;
    }
    for (int v = 0; v < kPadded; ++v) {
        std::uint64_t row = open[static_cast<std::size_t>(v)];
        row |= row << 1 | row >> 1;
        row |= row << 1 | row >> 1;
        for (int w = std::max(0, v - kReach); w <= std::min(kPadded - 1, v + kReach); ++w) {
            near[static_cast<std::size_t>(w)] |= row;
        }
    }
    for (std::size_t v = 0; v < rows.size(); ++v) {
        rows[v] &= static_cast<std::uint32_t>(near[v + 1] >> 1);
    }
    const auto key = [&](int u, int v) {
        const auto p = place_on(side, plane, u + 1, v + 1);
        return looks.face_key(cells_[cell_at(p[0], p[1], p[2])], side);
    };
    join_squares(rows, key, [&](int u0, int v0, int u1, int v1) {
        add(kLayers + index_of(side), {side, is_positive(side) ? kSectionEdge * kFine : 0, u0 * kFine, v0 * kFine, u1 * kFine, v1 * kFine}, key(u0, v0) & 0xffff);
    });
}

void Mesher::shape_faces(const LookTable& looks) {
    pieces_.clear();
    for (const std::uint32_t at : shapes_) {
        const CellId id = cells_[at];
        const std::array<int, 3> cell{static_cast<int>(at % kPadded) - 1, static_cast<int>(at / kRows) - 1, static_cast<int>(at / kPadded % kPadded) - 1};
        for (const ShapeFace& face : looks.faces(id)) {
            if (face.at_border) {
                const auto step = kSteps[index_of(face.side)];
                const CellId beyond = cells_[cell_at(cell[0] + 1 + step[0], cell[1] + 1 + step[1], cell[2] + 1 + step[2])];
                const std::uint16_t traits = looks.traits(beyond);
                const Side towards_us = opposite(face.side);
                if ((traits & LookTable::hides(towards_us)) != 0) {
                    continue;
                }
                const bool may_hide = traits != 0 && (looks.body(beyond) == looks.body(id) || looks.face_key(beyond, towards_us) >> 16 == static_cast<std::uint32_t>(Layer::solid));
                if (may_hide && looks.covers(beyond, towards_us, face)) {
                    continue;
                }
            }
            const auto in_section = [&](int axis, int fine) { return static_cast<std::uint64_t>(cell[static_cast<std::size_t>(axis)] * kFine + fine); };
            const int u = u_axis_of(face.side), v = v_axis_of(face.side);
            pieces_.push_back({std::uint64_t{looks.face_key(id, face.side)} << 16 | std::uint64_t{index_of(face.side)} << 12 | in_section(axis_of(face.side), face.plane),
                               in_section(v, face.v0) << 30 | in_section(v, face.v1) << 20 | in_section(u, face.u0) << 10 | in_section(u, face.u1)});
        }
    }
}

// Two rectangles become one if they lie in one plane, look the same, and have a whole edge in common. Sorting puts such
// pairs next to each other: once for edges along v, then once more, with the halves of `extent` swapped, for those along u.
void Mesher::join_pieces() {
    constexpr std::uint64_t kHalf = (1U << 20) - 1;
    for (int round = 0; round < 2; ++round) {
        std::ranges::sort(pieces_);
        std::size_t kept = 0;
        for (const Piece& piece : pieces_) {
            Piece* last = kept > 0 ? &pieces_[kept - 1] : nullptr;
            if (last != nullptr && last->group == piece.group && last->extent >> 20 == piece.extent >> 20 && (last->extent & 0x3ff) == (piece.extent >> 10 & 0x3ff)) {
                last->extent = (last->extent & ~std::uint64_t{0x3ff}) | (piece.extent & 0x3ff);
            } else {
                pieces_[kept++] = piece;
            }
        }
        pieces_.resize(kept);
        for (Piece& piece : pieces_) {
            piece.extent = (piece.extent & kHalf) << 20 | piece.extent >> 20;
        }
    }
    for (const Piece& piece : pieces_) {
        const auto ten_bits = [&](int shift) { return static_cast<int>(piece.extent >> shift & 0x3ff); };
        add(piece.group >> 32, {static_cast<Side>(piece.group >> 12 & 7), static_cast<int>(piece.group & 0xfff), ten_bits(10), ten_bits(30), ten_bits(0), ten_bits(20)},
            static_cast<std::uint32_t>(piece.group >> 16 & 0xffff));
    }
}

void Mesher::add(std::size_t part, const Rectangle& where, std::uint32_t material) {
    const std::uint32_t look = material | static_cast<std::uint32_t>(where.side) << 16;
    const auto corner = [&](int u, int v) {
        const auto p = place_on(where.side, where.plane, u, v);
        return Vertex{static_cast<std::uint32_t>(p[0] | p[1] << 10 | p[2] << 20), look};
    };
    const Vertex a = corner(where.u0, where.v0), b = corner(where.u1, where.v0), c = corner(where.u1, where.v1), d = corner(where.u0, where.v1);
    // Anticlockwise from outside: u, v and the side's direction form a right-handed corner only on the south, west and lower sides.
    const bool forward = axis_of(where.side) == 2 ? is_positive(where.side) : !is_positive(where.side);
    parts_[part].insert(parts_[part].end(), forward ? std::initializer_list<Vertex>{a, b, c, d} : std::initializer_list<Vertex>{a, d, c, b});
}

}  // namespace engine
