// From cells to rectangles that a graphics card can draw.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/corners.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// Eight bytes. Four of them make a rectangle, anticlockwise as seen from outside, and every mesh is cut into triangles the
// same way (0 1 2, 0 2 3), so one list of indices serves them all.
struct Vertex {
    std::uint32_t place = 0;  // x, y and z in sixteenths of a cell, 10 bits each: 0..512 across a section
    std::uint32_t look = 0;   // material in 16 bits, then the side in 3

    int x() const { return static_cast<int>(place & 0x3ff); }
    int y() const { return static_cast<int>(place >> 10 & 0x3ff); }
    int z() const { return static_cast<int>(place >> 20 & 0x3ff); }
    std::uint16_t material() const { return static_cast<std::uint16_t>(look & 0xffff); }
    Side side() const { return static_cast<Side>(look >> 16 & 7); }
    friend bool operator==(const Vertex&, const Vertex&) = default;
};
static_assert(sizeof(Vertex) == 8);

// All of a section's rectangles in one array, part after part, so that it is one upload and one piece of memory.
struct Mesh {
    // The first parts are the layers. Then for each side a skirt: faces that the neighbour hides, but only as long as
    // it is drawn as finely as this section. Where it is coarser or finer, the skirt closes the crack between them.
    static constexpr std::size_t kParts = kLayers + 6;
    std::vector<Vertex> vertices;
    std::array<std::uint32_t, kParts + 1> starts{};
    // Not in the corners of the rectangles, although graphics cards have often been given it so: then only faces with equal
    // shades could be joined, and a city has half as many rectangles again.
    ShadingCells shading;  // as high as the rectangles reach; nothing if no cell there shades

    std::span<const Vertex> part(std::size_t i) const { return std::span(vertices).subspan(starts[i], starts[i + 1] - starts[i]); }
    std::span<const Vertex> layer(Layer layer) const { return part(static_cast<std::size_t>(layer)); }
    std::span<const Vertex> skirt(Side side) const { return part(kLayers + index_of(side)); }
    std::size_t rectangles() const { return starts[kLayers] / 4; }  // without skirts
    bool empty() const { return vertices.empty(); }
    friend bool operator==(const Mesh&, const Mesh&) = default;
};

// The outermost cells of a section, kept apart because each neighbour needs only one of the six sides.
class Borders {
public:
    Borders() = default;  // all unknown
    static Borders of(const PackedSection& section, CellsView cells);
    static Borders of_side(const PackedSection& section, Side side);  // the others stay unknown, and must not be asked for
    // On that side, with u and v as in looks.hpp.
    CellId at(Side side, int u, int v) const {
        return cells_.empty() ? everywhere_ : cells_[(index_of(side) << 10) - first_ + static_cast<std::size_t>(v << 5 | u)];
    }

private:
    CellId everywhere_ = kUnknown;
    std::size_t first_ = 0;      // where cells_ begins, if it is one side alone
    std::vector<CellId> cells_;  // empty if all are the same
};

// A cell that touches the section only along an edge or at a corner. No face lies against it, but it can shade one.
struct RimCell {
    Int3 at;  // -1 to 32, counted from the section's corner
    CellId id = kUnknown;
};

// Turns sections into meshes. It keeps its working memory, so use one for each thread and use it again and again.
class Mesher {
public:
    // neighbours[side] is what lies beyond that side; nullptr where nothing is known.
    // What is missing from `rim` is not known, and shades nothing.
    Mesh build(const LookTable& looks, CellsView cells, const std::array<const Borders*, 6>& neighbours, std::span<const RimCell> rim = {});

private:
    static constexpr int kPadded = kSectionEdge + 2;  // one cell of each neighbour all round
    static constexpr std::size_t kRows = std::size_t{kPadded} * kPadded;
    using Rows = std::array<std::uint64_t, kRows>;  // a bit for each cell along x, a row for each y and z

    // A rectangle of a shape on its way to be joined: which can be joined at all, and where it lies.
    struct Piece {
        std::uint64_t group, extent;
        friend auto operator<=>(const Piece&, const Piece&) = default;
    };
    struct Rectangle {
        Side side;
        int plane, u0, v0, u1, v1;  // in sixteenths
    };

    static std::size_t row_at(int y, int z) { return static_cast<std::size_t>(y * kPadded + z); }
    static std::size_t cell_at(int x, int y, int z) { return row_at(y, z) * kPadded + static_cast<std::size_t>(x); }
    void take_cells(CellsView cells, const std::array<const Borders*, 6>& neighbours, std::span<const RimCell> rim);
    void sort_cells(const LookTable& looks);
    auto key_on(const LookTable& looks, Side side, int plane) const;
    void cube_faces(const LookTable& looks, Side side);
    void skirt(const LookTable& looks, Side side);
    // A step along u and along v in cells_, on a plane across this side's axis.
    static std::size_t along_u(Side side) { return cell_at(u_axis_of(side) == 0 ? 1 : 0, 0, u_axis_of(side) == 2 ? 1 : 0); }
    static std::size_t along_v(Side side) { return cell_at(0, v_axis_of(side) == 1 ? 1 : 0, v_axis_of(side) == 2 ? 1 : 0); }
    void shape_faces(const LookTable& looks);
    void join_pieces();
    ShadingCells shading_near(std::span<const Vertex> vertices) const;
    void add(std::size_t part, const Rectangle& where, std::uint32_t material);
    std::uint64_t hidden_row(Side side, int y, int z) const;

    std::array<CellId, kRows * kPadded> cells_{};
    Rows solid_{}, other_{}, closed_{}, shading_{};
    std::array<Rows, 6> hides_{};
    std::vector<std::uint32_t> shapes_;  // places in cells_
    std::vector<Piece> pieces_;
    std::array<std::vector<Vertex>, Mesh::kParts> parts_;
};

}  // namespace engine
