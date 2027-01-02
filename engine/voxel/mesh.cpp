#include "engine/voxel/mesh.hpp"

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstring>

#include "engine/voxel/cell_map.hpp"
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

Borders Borders::of_side(const PackedSection& section, Side side) {
    Borders borders;
    borders.everywhere_ = section.everywhere();
    if (section.same_everywhere()) {
        return borders;
    }
    borders.first_ = index_of(side) << 10;
    borders.cells_.resize(std::size_t{kSectionEdge} * kSectionEdge);
    CellsInOrder cells(section);
    const int along = is_positive(side) ? kSectionEdge - 1 : 0;
    const bool lying = axis_of(side) == 1;  // v is then z, and not y
    auto next = borders.cells_.begin();
    for (int v = 0; v < kSectionEdge; ++v) {
        for (int u = 0; u < kSectionEdge; ++u) {
            *next++ = cells.at(axis_of(side) == 0 ? cell_index(along, v, u) : lying ? cell_index(u, along, v) : cell_index(u, v, along));
        }
    }
    return borders;
}

Mesh Mesher::build(const LookTable& looks, CellsView cells, const std::array<const Borders*, 6>& neighbours, std::span<const RimCell> rim) {
    for (std::vector<Vertex>& part : parts_) {
        part.clear();  // here and not at the end, where nobody comes if memory runs out on the way
    }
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
    for (const std::vector<Vertex>& part : parts_) {
        mesh.vertices.insert(mesh.vertices.end(), part.begin(), part.end());
    }
    mesh.shading = shading_near(mesh.vertices);
    return mesh;
}

// Most sections have faces only in a few layers: the ground of a street needs less than 1 KB, all 34 layers would be 5 KB.
ShadingCells Mesher::shading_near(std::span<const Vertex> vertices) const {
    if (vertices.empty()) {
        return {};
    }
    int lowest = vertices[0].y(), highest = lowest;
    for (const Vertex& vertex : vertices) {
        lowest = std::min(lowest, vertex.y());
        highest = std::max(highest, vertex.y());
    }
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
        const auto p = place_on(side, is_positive(side) ? kPadded - 1 : 0, 1, 1);
        CellId* const first = cells_.data() + cell_at(p[0], p[1], p[2]);
        const std::size_t u_step = along_u(side), v_step = along_v(side);
        for (std::size_t v = 0; beyond != nullptr && v < kSectionEdge; ++v) {
            for (std::size_t u = 0; u < kSectionEdge; ++u) {
                first[u * u_step + v * v_step] = beyond->at(opposite(side), static_cast<int>(u), static_cast<int>(v));
            }
        }
    }
}

void Mesher::sort_cells(const LookTable& looks) {
    shapes_.clear();
    bool plain = false;  // the row before has only whole cubes, or nothing
    for (int y = 0; y < kPadded; ++y) {
        for (int z = 0; z < kPadded; ++z) {
            CellId* const row = cells_.data() + cell_at(0, y, z);
            if (plain && std::memcmp(row - kPadded, row, sizeof(CellId) * kPadded) == 0) {  // as in the middle of walls, of rock and of air
                const std::size_t at = row_at(y, z);
                solid_[at] = solid_[at - 1];
                other_[at] = 0;
                closed_[at] = closed_[at - 1];
                shading_[at] = shading_[at - 1];
                for (Rows& hides : hides_) {
                    hides[at] = hides[at - 1];
                }
                continue;
            }
            plain = true;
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
                    plain = false;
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
inline std::uint64_t Mesher::hidden_row(Side side, int y, int z) const {
    const auto step = kSteps[index_of(side)];
    const std::uint64_t beyond = hides_[index_of(opposite(side))][row_at(y + step[1], z + step[2])];
    return step[0] > 0 ? beyond >> 1 : step[0] < 0 ? beyond << 1 : beyond;
}

// Tells how the faces on this plane look, by their u and v in the section.
auto Mesher::key_on(const LookTable& looks, Side side, int plane) const {
    const auto p = place_on(side, plane, 1, 1);
    return [&looks, side, first = cells_.data() + cell_at(p[0], p[1], p[2]), u_step = along_u(side), v_step = along_v(side)](int u, int v) {
        return looks.face_key(first[static_cast<std::size_t>(u) * u_step + static_cast<std::size_t>(v) * v_step], side);
    };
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
        const auto key = key_on(looks, side, plane + 1);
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
    constexpr std::uint64_t kAll = (std::uint64_t{1} << kPadded) - 1;
    for (int v = 0; v < kPadded; ++v) {
        const auto i = static_cast<std::size_t>(v);
        const bool inside = v > 0 && v <= kSectionEdge;
        if (axis_of(side) != 0) {  // u runs along x, as the rows of bits do
            const int y = axis_of(side) == 1 ? plane : v, z = axis_of(side) == 1 ? v : plane;
            open[i] = ~closed_[row_at(y, z)] & kAll;
            if (inside) {
                rows[i - 1] = static_cast<std::uint32_t>((solid_[row_at(y, z)] & hidden_row(side, y, z)) >> 1);
            }
        } else {
            for (int z = 0; z < kPadded; ++z) {
                open[i] |= (~closed_[row_at(v, z)] >> plane & 1) << z;
                if (inside && z > 0 && z <= kSectionEdge) {
                    rows[i - 1] |= static_cast<std::uint32_t>((solid_[row_at(v, z)] & hidden_row(side, v, z)) >> plane & 1) << (z - 1);
                }
            }
        }
        any = any || open[i] != 0;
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
    const auto key = key_on(looks, side, plane);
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
        if (round == 0) {
            std::ranges::sort(pieces_);
        } else {  // the groups are in order already
            for (auto from = pieces_.begin(); from != pieces_.end();) {
                const auto to = std::find_if(from, pieces_.end(), [&](const Piece& piece) { return piece.group != from->group; });
                std::sort(from, to, [](const Piece& a, const Piece& b) { return a.extent < b.extent; });
                from = to;
            }
        }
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
    const int out = 10 * axis_of(where.side), u_at = 10 * u_axis_of(where.side), v_at = 10 * v_axis_of(where.side);  // where they stand in a Vertex
    const auto corner = [&](int u, int v) { return Vertex{static_cast<std::uint32_t>(where.plane << out | u << u_at | v << v_at), look}; };
    const Vertex a = corner(where.u0, where.v0), b = corner(where.u1, where.v0), c = corner(where.u1, where.v1), d = corner(where.u0, where.v1);
    // Anticlockwise from outside: u, v and the side's direction form a right-handed corner only on the south, west and lower sides.
    const bool forward = axis_of(where.side) == 2 ? is_positive(where.side) : !is_positive(where.side);
    parts_[part].insert(parts_[part].end(), forward ? std::initializer_list<Vertex>{a, b, c, d} : std::initializer_list<Vertex>{a, d, c, b});
}

}  // namespace engine
