// From cells to rectangles that a graphics card can draw.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/light.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// The light at one corner of a rectangle, 10 bits: sky and lamp from 0 to 15, and how deep in a corner it lies: 0 is open, 3
// is where three solid cells meet.
constexpr std::uint32_t corner_light(int sky, int lamp, int shade) { return static_cast<std::uint32_t>(sky | lamp << 4 | shade << 8); }
constexpr int shade_of(std::uint32_t light) { return static_cast<int>(light >> 8 & 3); }

// Sixteen bytes. A graphics card reads them from a plain buffer: vertex n belongs to rectangle n / 4 and is its corner n % 4.
// All are cut into triangles the same way (0 1 2, 0 2 3), so one list of indices serves every mesh.
//   place: x, y and z of the lowest corner in sixteenths of a cell, 10 bits each: 0..512 across a section
//   look:  material in 16 bits, then the side in 3, then 1 for the other diagonal; the rest is free
//   size:  width - 1 and height - 1 in 9 bits each, then the light of corner 3 in 10
//   light: that of corners 0, 1 and 2
// Width runs along the side's u, height along its v (see looks.hpp). Corners: 0 (low u, low v), 1 (high u, low v), 2 (high,
// high), 3 (low, high). The light between them is mixed from all four by where the point lies.
struct Rectangle {
    std::uint32_t place = 0, look = 0, size = 0, light = 0;

    int x() const { return static_cast<int>(place & 0x3ff); }
    int y() const { return static_cast<int>(place >> 10 & 0x3ff); }
    int z() const { return static_cast<int>(place >> 20 & 0x3ff); }
    int width() const { return static_cast<int>(size & 0x1ff) + 1; }
    int height() const { return static_cast<int>(size >> 9 & 0x1ff) + 1; }
    std::uint16_t material() const { return static_cast<std::uint16_t>(look & 0xffff); }
    Side side() const { return static_cast<Side>(look >> 16 & 7); }
    // Crossed pictures go from the lowest x and z to the highest, or, on the other diagonal, from the highest z to the lowest.
    bool other_diagonal() const { return (look >> 19 & 1) != 0; }
    std::uint32_t light_at(int corner) const { return corner == 3 ? size >> 18 & 0x3ff : light >> 10 * corner & 0x3ff; }
    Int3 corner(int i) const;
    // Seen from outside the corners 0 1 2 3 go round anticlockwise on some sides and clockwise on the others.
    static constexpr bool anticlockwise(Side side) { return axis_of(side) == 2 ? is_positive(side) : !is_positive(side); }
    friend bool operator==(const Rectangle&, const Rectangle&) = default;
};
static_assert(sizeof(Rectangle) == 16);

// All of a section's rectangles in one array, so that it is one upload and one piece of memory. It is cut into parts, and
// most parts into sides, so that a painter can leave out what looks away from the eye or is in a closed room.
struct Mesh {
    static constexpr std::size_t kOutside = 0;  // and the two after it: the three layers of what can be seen from outside
    static constexpr std::size_t kWindows = 3;  // glass between outside and a room: solid if the room is not drawn
    static constexpr std::size_t kRooms = 4;    // likewise three layers: what stands in closed rooms
    // For each side a skirt: faces that the neighbour hides, but only as long as it is drawn as finely as this section. Where
    // it is coarser or finer, the skirt closes the crack between them.
    static constexpr std::size_t kSkirts = 7;
    static constexpr std::size_t kSidesOfAPart = 7;  // the six, and crossed pictures
    static constexpr std::size_t kGroups = kSkirts * kSidesOfAPart + 6;

    std::vector<Rectangle> rectangles;
    std::array<std::uint32_t, kGroups + 1> starts{};  // of each part's sides, part after part, then of the skirts
    std::uint8_t open_sides = 0;  // a bit for each Side through which one can look from room to room

    std::span<const Rectangle> group(std::size_t i) const { return std::span(rectangles).subspan(starts[i], starts[i + 1] - starts[i]); }
    std::span<const Rectangle> part(std::size_t i) const {
        const std::size_t first = i * kSidesOfAPart;
        return std::span(rectangles).subspan(starts[first], starts[first + kSidesOfAPart] - starts[first]);
    }
    std::span<const Rectangle> outside(Layer layer) const { return part(kOutside + static_cast<std::size_t>(layer)); }
    std::span<const Rectangle> room(Layer layer) const { return part(kRooms + static_cast<std::size_t>(layer)); }
    std::span<const Rectangle> skirt(Side side) const { return group(kSkirts * kSidesOfAPart + index_of(side)); }
    std::size_t count() const { return starts[kSkirts * kSidesOfAPart]; }  // without skirts
    std::size_t count_in_rooms() const { return count() - starts[kRooms * kSidesOfAPart]; }
    std::size_t bytes() const { return rectangles.size() * sizeof(Rectangle); }
    bool empty() const { return rectangles.empty(); }
    friend bool operator==(const Mesh&, const Mesh&) = default;
};

// A section and the 26 that touch it: the light in a corner comes from cells that lie across its edges too. nullptr where
// nothing is known; without the light of its own section it is broad daylight everywhere.
struct Neighbours {
    std::array<const PackedSection*, 27> cells{}, light{};
    static constexpr std::size_t index(Int3 step) { return static_cast<std::size_t>((step.y + 1) * 9 + (step.z + 1) * 3 + step.x + 1); }  // steps of -1, 0, 1
    static constexpr std::size_t kMiddle = 13;
};

struct MeshRules {
    bool corners = true;  // light changes smoothly and corners are darker; else each face has one light
    bool rooms = true;    // what is in closed rooms is wanted at all
};

// Turns sections into meshes. It keeps its working memory, so use one for each thread and use it again and again.
class Mesher {
public:
    Mesh build(const LookTable& looks, const Neighbours& around, const MeshRules& rules = {});

private:
    static constexpr int kPadded = kSectionEdge + 2;  // one cell of each neighbour all round
    static constexpr std::size_t kRows = std::size_t{kPadded} * kPadded;
    using Rows = std::array<std::uint64_t, kRows>;  // a bit for each cell along x, a row for each y and z
    using Padded = std::array<CellId, kRows * kPadded>;
    // Beside the light of a cell: that light cannot enter it, and that nothing is known of it.
    static constexpr std::uint16_t kShut = 0x200, kHidden = 0x400;

    // A rectangle of a shape on its way to be joined: which can be joined at all, and where it lies.
    struct Piece {
        std::uint64_t group, extent;
        friend auto operator<=>(const Piece&, const Piece&) = default;
    };
    struct Where {
        Side side;
        int plane, u0, v0, u1, v1;  // in sixteenths
    };

    static std::size_t row_at(int y, int z) { return static_cast<std::size_t>(y * kPadded + z); }
    static std::size_t cell_at(int x, int y, int z) { return row_at(y, z) * kPadded + static_cast<std::size_t>(x); }
    void take_cells(const Neighbours& around);
    void sort_cells(const LookTable& looks);
    std::uint8_t open_sides() const;
    void cube_faces(const LookTable& looks, Side side);
    std::uint64_t face_light(std::size_t cell, Side side) const;
    std::size_t part_of(const LookTable& looks, std::size_t cell, Side side, std::size_t layer) const;
    void skirt(const LookTable& looks, Side side);
    void shape_faces(const LookTable& looks);
    void join_pieces();
    void add(std::size_t group, const Where& where, std::uint32_t material, std::uint64_t light);
    std::uint64_t hidden_row(Side side, int y, int z) const;

    MeshRules rules_;
    Padded cells_{}, light_{};
    Rows solid_{}, other_{}, closed_{};
    std::array<Rows, 6> hides_{};
    std::vector<std::uint32_t> shapes_;  // places in cells_
    std::vector<Piece> pieces_;
    std::array<std::vector<Rectangle>, Mesh::kGroups> groups_;
};

}  // namespace engine
