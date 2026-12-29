#include "engine/voxel/mesh.hpp"

#include <algorithm>
#include <bit>

#include "engine/voxel/rectangles.hpp"

// How it works. Most cells are plain cubes, so they are handled 32 at a time: one 64-bit number says for a whole row which
// cells are solid cubes, another which cells hide what touches them. "Solid here and nothing hiding it beyond" is then a
// shift and two bit operations for 32 faces. Only the faces that are left look at the cells again, to compare materials.
// Shapes such as stairs come one by one; their rectangles were worked out by the LookTable and are joined by sorting.

namespace engine {

namespace {

constexpr std::array<std::array<int, 3>, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

// The same steps in the mesher's cells, which have one more on each side.
constexpr std::array<int, 6> kPaddedSteps{1, -1, 34 * 34, -34 * 34, 34, -34};

std::array<int, 3> place_on(Side side, int along, int u, int v) {
    std::array<int, 3> p{};
    p[static_cast<std::size_t>(axis_of(side))] = along;
    p[static_cast<std::size_t>(u_axis_of(side))] = u;
    p[static_cast<std::size_t>(v_axis_of(side))] = v;
    return p;
}

template <typename Visit>
void each_bit(std::uint64_t bits, Visit visit) {
    for (; bits != 0; bits &= bits - 1) {
        visit(std::countr_zero(bits));
    }
}

}  // namespace

Int3 Rectangle::corner(int i) const {
    const int u = i == 1 || i == 2 ? width() : 0, v = i >= 2 ? height() : 0;
    if (side() == Side::crossed) {
        return {x() + u, y() + v, z() + (other_diagonal() ? width() - u : u)};
    }
    const auto p = place_on(side(), 0, u, v);
    return {x() + p[0], y() + p[1], z() + p[2]};
}

Mesh Mesher::build(const LookTable& looks, const Neighbours& around, const MeshRules& rules) {
    rules_ = rules;
    take_cells(around);
    sort_cells(looks);
    for (const Side side : kSides) {
        cube_faces(looks, side);
        skirt(looks, side);
    }
    shape_faces(looks);
    join_pieces();

    Mesh mesh;
    std::size_t total = 0;
    for (std::size_t i = 0; i < groups_.size(); ++i) {
        total += groups_[i].size();
        mesh.starts[i + 1] = static_cast<std::uint32_t>(total);
    }
    mesh.rectangles.reserve(total);
    for (std::vector<Rectangle>& group : groups_) {
        mesh.rectangles.insert(mesh.rectangles.end(), group.begin(), group.end());
        group.clear();
    }
    mesh.open_sides = rules.rooms ? open_sides() : std::uint8_t{0};
    return mesh;
}

void Mesher::take_cells(const Neighbours& around) {
    thread_local Cells middle;
    const auto take = [](const PackedSection* section, Int3 step, Padded& to, CellId if_missing) {
        const auto along = [](int s) { return s < 0 ? std::array{kSectionEdge - 1, 1, 0} : s == 0 ? std::array{0, kSectionEdge, 1} : std::array{0, 1, kPadded - 1}; };
        const auto x = along(step.x), y = along(step.y), z = along(step.z);  // from, how many, and where to
        const PackedSection missing(if_missing);
        const PackedSection& from = section != nullptr ? *section : missing;
        CellId* const target = to.data() + cell_at(x[2], y[2], z[2]);
        if (step != Int3{} || from.same_everywhere()) {
            from.unpack_part({x[0], y[0], z[0]}, {x[1], y[1], z[1]}, target, kPadded, kRows);
            return;
        }
        from.unpack(middle);
        for (int row = 0; row < kSectionEdge * kSectionEdge; ++row) {
            std::copy_n(middle.data() + cell_index(0, row / kSectionEdge, row % kSectionEdge), kSectionEdge, to.data() + cell_at(1, row / kSectionEdge + 1, row % kSectionEdge + 1));
        }
    };
    const bool lit = around.light[Neighbours::kMiddle] != nullptr;
    for (int i = 0; i < 27; ++i) {
        const Int3 step{i % 3 - 1, i / 9 - 1, i / 3 % 3 - 1};
        const std::size_t at = Neighbours::index(step);
        take(around.cells[at], step, cells_, kUnknown);
        take(lit ? around.light[at] : nullptr, step, light_, kDaylight);
    }
}

void Mesher::sort_cells(const LookTable& looks) {
    shapes_.clear();
    for (int y = 0; y < kPadded; ++y) {
        for (int z = 0; z < kPadded; ++z) {
            CellId* const row = cells_.data() + cell_at(0, y, z);
            std::uint64_t solid = 0, other = 0, closed = 0;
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
                if ((traits & LookTable::kClosed) != 0) {
                    const std::uint16_t mark = id == kUnknown ? kShut | kHidden : kShut;
                    std::for_each_n(light_.data() + cell_at(x, y, z), end - x, [mark](CellId& light) { light = mark; });
                }
                solid |= (traits & LookTable::kSolidCube) != 0 ? bits : 0;
                closed |= (traits & LookTable::kClosed) != 0 ? bits : 0;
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
    // All that must be equal in two faces to join them: material 16 bits, part 4, light 40.
    std::array<std::array<std::uint64_t, kSectionEdge>, kSectionEdge> keys;
    for (std::size_t plane = 0; plane < kSectionEdge; ++plane) {
        std::array<std::uint32_t, kSectionEdge>& rows = planes[plane];
        for (std::size_t v = 0; v < kSectionEdge; ++v) {
            each_bit(rows[v], [&](int u) {
                const auto p = place_on(side, static_cast<int>(plane) + 1, u + 1, static_cast<int>(v) + 1);
                const std::size_t at = cell_at(p[0], p[1], p[2]);
                const std::uint32_t look = looks.face_key(cells_[at], side);
                const std::size_t part = part_of(looks, at, side, look >> 16);
                if (part >= Mesh::kRooms && !rules_.rooms) {
                    rows[v] &= ~(1U << u);
                    return;
                }
                keys[v][static_cast<std::size_t>(u)] = std::uint64_t{look & 0xffff} << 44 | std::uint64_t{part} << 40 | face_light(at, side);
            });
        }
        const auto key = [&](int u, int v) { return keys[static_cast<std::size_t>(v)][static_cast<std::size_t>(u)]; };
        // Faces whose light changes from one end to the other cannot be joined that way, or the change would be stretched.
        const auto grows_u = [](std::uint64_t k) { return ((k ^ k >> 10) & 0x3ff) == 0 && ((k >> 20 ^ k >> 30) & 0x3ff) == 0; };
        const auto grows_v = [](std::uint64_t k) { return ((k ^ k >> 30) & 0x3ff) == 0 && ((k >> 10 ^ k >> 20) & 0x3ff) == 0; };
        join_squares(rows, key, grows_u, grows_v, [&](int u0, int v0, int u1, int v1) {
            const std::uint64_t all = key(u0, v0);
            add((all >> 40 & 15) * Mesh::kSidesOfAPart + index_of(side), {side, (static_cast<int>(plane) + (is_positive(side) ? 1 : 0)) * kFine, u0 * kFine, v0 * kFine, u1 * kFine, v1 * kFine},
                static_cast<std::uint32_t>(all >> 44), all & 0xffffffffff);
        });
    }
}

// Where in the mesh a face belongs: to what one sees from outside, to a window, or to a closed room.
std::size_t Mesher::part_of(const LookTable& looks, std::size_t cell, Side side, std::size_t layer) const {
    const auto step = static_cast<std::ptrdiff_t>(kPaddedSteps[index_of(side)]);
    const auto at = static_cast<std::ptrdiff_t>(cell);
    const auto light = [&](std::ptrdiff_t place) { return light_[static_cast<std::size_t>(place)]; };
    if (is_outside(light(at))) {
        return Mesh::kOutside + layer;
    }
    if (!is_outside(light(at + step))) {
        return Mesh::kRooms + layer;
    }
    const std::uint16_t behind = light(at - step);
    const bool window = layer == static_cast<std::size_t>(Layer::see_through) && (looks.passage(cells_[cell]) & LookTable::stops(axis_of(side))) != 0 && !is_outside(behind) && (behind & kShut) == 0;
    return window ? Mesh::kWindows : Mesh::kOutside + layer;
}

// The light of a whole face at its four corners, ten bits each. Around every corner lie four cells in front of the face. The
// light there is the mean of those that light can enter; the others make the corner darker.
std::uint64_t Mesher::face_light(std::size_t cell, Side side) const {
    constexpr std::uint16_t kLevels = 0xff;
    constexpr std::uint64_t kAll = 1 | 1 << 10 | 1 << 20 | 1 << 30;
    const auto front = static_cast<std::ptrdiff_t>(cell) + kPaddedSteps[index_of(side)];
    const std::uint16_t own = light_[static_cast<std::size_t>(front)];
    if (!rules_.corners) {
        return kAll * (own & kLevels);
    }
    constexpr std::array<std::ptrdiff_t, 3> kAxes{1, static_cast<std::ptrdiff_t>(kRows), kPadded};
    const std::ptrdiff_t du = kAxes[static_cast<std::size_t>(u_axis_of(side))], dv = kAxes[static_cast<std::size_t>(v_axis_of(side))];
    std::array<std::uint16_t, 9> near;
    bool equal = true;
    for (std::size_t i = 0; i < 9; ++i) {
        near[i] = light_[static_cast<std::size_t>(front + (static_cast<std::ptrdiff_t>(i % 3) - 1) * du + (static_cast<std::ptrdiff_t>(i / 3) - 1) * dv)];
        equal = equal && ((near[i] ^ own) & (kLevels | kShut)) == 0;
    }
    if (equal) {
        return kAll * (own & kLevels);
    }
    const auto corner = [&](std::size_t beside_u, std::size_t beside_v, std::size_t across) {
        const std::uint16_t a = near[beside_u], b = near[beside_v], c = near[across];
        int sky = sky_of(own), lamp = lamp_of(own), lit = 1, shade = 0;
        const auto count = [&](std::uint16_t light) {
            if ((light & kShut) == 0) {
                sky += sky_of(light);
                lamp += lamp_of(light);
                ++lit;
            } else if ((light & kHidden) == 0) {  // what is not known must not leave a dark line along the edge of the loaded world
                ++shade;
            }
        };
        count(a);
        count(b);
        if ((a & b & kShut) != 0) {
            shade += shade == 2 ? 1 : 0;  // the cell across cannot be seen from here
        } else {
            count(c);
        }
        const auto mean = [&](int sum) { return (2 * sum + lit) / (2 * lit); };
        return std::uint64_t{corner_light(mean(sky), mean(lamp), shade)};
    };
    return corner(3, 1, 0) | corner(5, 1, 2) << 10 | corner(5, 7, 8) << 20 | corner(3, 7, 6) << 30;
}

// Through which sides one can look from one room into the next, or into the same one's other part.
std::uint8_t Mesher::open_sides() const {
    std::uint8_t open = 0;
    for (const Side side : kSides) {
        bool found = false;
        for (int v = 1; v <= kSectionEdge && !found; ++v) {
            for (int u = 1; u <= kSectionEdge && !found; ++u) {
                const auto p = place_on(side, is_positive(side) ? kSectionEdge : 1, u, v);
                const auto at = static_cast<std::ptrdiff_t>(cell_at(p[0], p[1], p[2]));
                const std::uint16_t here = light_[static_cast<std::size_t>(at)], there = light_[static_cast<std::size_t>(at + kPaddedSteps[index_of(side)])];
                found = ((here | there) & kShut) == 0 && !(is_outside(here) && is_outside(there));
            }
        }
        open |= static_cast<std::uint8_t>(found ? 1U << index_of(side) : 0U);
    }
    return open;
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
            // Rooms are not drawn from so far away that a neighbour could be of another level.
            open[i] |= std::uint64_t{is_outside(light_[cell_at(p[0], p[1], p[2])])} << u;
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
    // A hidden face has no light of its own: it gets that of the open place just above it, or daylight.
    const auto key = [&](int u, int v) {
        const auto p = place_on(side, plane, u + 1, v + 1);
        const std::size_t at = cell_at(p[0], p[1], p[2]), above = at + kRows, higher = above + kRows;
        const std::uint16_t light = (light_[above] & kShut) == 0 ? light_[above] : higher < light_.size() && (light_[higher] & kShut) == 0 ? light_[higher] : kDaylight;
        return std::uint64_t{looks.face_key(cells_[at], side) & 0xffff} << 8 | (light & 0xffU);
    };
    const auto always = [](std::uint64_t) { return true; };
    join_squares(rows, key, always, always, [&](int u0, int v0, int u1, int v1) {
        const std::uint64_t both = key(u0, v0);
        add(Mesh::kSkirts * Mesh::kSidesOfAPart + index_of(side), {side, is_positive(side) ? kSectionEdge * kFine : 0, u0 * kFine, v0 * kFine, u1 * kFine, v1 * kFine},
            static_cast<std::uint32_t>(both >> 8), (both & 0xff) * (1 | 1 << 10 | 1 << 20 | 1 << 30));
    });
}

void Mesher::shape_faces(const LookTable& looks) {
    pieces_.clear();
    for (const std::uint32_t at : shapes_) {
        const CellId id = cells_[at];
        const std::array<int, 3> cell{static_cast<int>(at % kPadded) - 1, static_cast<int>(at / kRows) - 1, static_cast<int>(at / kPadded % kPadded) - 1};
        const std::uint16_t own = light_[at];
        if ((looks.traits(id) & LookTable::kCrossed) != 0) {
            const std::size_t part = (is_outside(own) ? Mesh::kOutside : Mesh::kRooms) + (looks.face_key(id, Side::east) >> 16);
            for (const ShapeFace& picture : looks.faces(id)) {
                if (part < Mesh::kRooms || rules_.rooms) {
                    const std::uint32_t shape = static_cast<std::uint32_t>(cell[0] * kFine + picture.u0) | static_cast<std::uint32_t>(cell[1] * kFine + picture.v0) << 10 |
                                                static_cast<std::uint32_t>(cell[2] * kFine + picture.u0) << 20;
                    const std::uint32_t level = own & 0xffU;
                    groups_[part * Mesh::kSidesOfAPart + index_of(Side::crossed)].push_back(
                        {shape, (looks.face_key(id, Side::east) & 0xffff) | static_cast<std::uint32_t>(Side::crossed) << 16 | std::uint32_t{picture.plane} << 19,
                         static_cast<std::uint32_t>(picture.u1 - picture.u0 - 1) | static_cast<std::uint32_t>(picture.v1 - picture.v0 - 1) << 9 | level << 18, level | level << 10 | level << 20});
                }
            }
            continue;
        }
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
            const std::uint32_t look = looks.face_key(id, face.side);
            const std::size_t part = part_of(looks, at, face.side, look >> 16);
            if (part >= Mesh::kRooms && !rules_.rooms) {
                continue;
            }
            // Small faces have one light: the brighter one of their own cell and the one they look into.
            const std::uint16_t front = light_[static_cast<std::size_t>(static_cast<std::ptrdiff_t>(at) + kPaddedSteps[index_of(face.side)])];
            const bool shut = (front & kShut) != 0;
            const std::uint64_t light = corner_light(std::max(sky_of(own), shut ? 0 : sky_of(front)), std::max(lamp_of(own), shut ? 0 : lamp_of(front)), 0);
            const auto in_section = [&](int axis, int fine) { return static_cast<std::uint64_t>(cell[static_cast<std::size_t>(axis)] * kFine + fine); };
            const int u = u_axis_of(face.side), v = v_axis_of(face.side);
            pieces_.push_back({light << 40 | std::uint64_t{part} << 32 | std::uint64_t{look & 0xffff} << 16 | std::uint64_t{index_of(face.side)} << 12 | in_section(axis_of(face.side), face.plane),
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
        add((piece.group >> 32 & 0xff) * Mesh::kSidesOfAPart + (piece.group >> 12 & 7), {static_cast<Side>(piece.group >> 12 & 7), static_cast<int>(piece.group & 0xfff), ten_bits(10), ten_bits(30), ten_bits(0), ten_bits(20)},
            static_cast<std::uint32_t>(piece.group >> 16 & 0xffff), (piece.group >> 40) * (1 | 1 << 10 | 1 << 20 | 1 << 30));
    }
}

void Mesher::add(std::size_t group, const Where& where, std::uint32_t material, std::uint64_t light) {
    const auto low = place_on(where.side, where.plane, where.u0, where.v0);
    groups_[group].push_back({static_cast<std::uint32_t>(low[0] | low[1] << 10 | low[2] << 20), material | static_cast<std::uint32_t>(where.side) << 16,
                              static_cast<std::uint32_t>(where.u1 - where.u0 - 1) | static_cast<std::uint32_t>(where.v1 - where.v0 - 1) << 9 | static_cast<std::uint32_t>(light >> 30 & 0x3ff) << 18,
                              static_cast<std::uint32_t>(light & 0x3fffffff)});
}

}  // namespace engine
