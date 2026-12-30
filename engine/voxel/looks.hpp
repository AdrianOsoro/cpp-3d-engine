// How each number in a cell looks: its shape, its materials, and whether light passes. The game fills in a list of Look;
// the LookTable works out once what the mesher would otherwise have to find out for every single cell.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/voxel/section.hpp"

namespace engine {

// x runs east, y up, z south. A side's opposite differs in the lowest bit only, and side / 2 is its axis.
enum class Side : std::uint8_t { east, west, up, down, south, north };
inline constexpr std::array kSides{Side::east, Side::west, Side::up, Side::down, Side::south, Side::north};
constexpr std::size_t index_of(Side side) { return static_cast<std::size_t>(side); }
constexpr Side opposite(Side side) { return static_cast<Side>(static_cast<std::uint8_t>(side) ^ 1); }
constexpr int axis_of(Side side) { return static_cast<int>(side) / 2; }
constexpr bool is_positive(Side side) { return (static_cast<unsigned>(side) & 1) == 0; }

// Places on a side are measured along two of the axes, u and v: z and y on the east and west sides, x and z on the upper and
// lower ones, x and y on the south and north ones.
constexpr int u_axis_of(Side side) { return axis_of(side) == 0 ? 2 : 0; }
constexpr int v_axis_of(Side side) { return axis_of(side) == 1 ? 2 : 1; }

enum class Layer : std::uint8_t {
    solid,        // drawn first; hides what lies behind it
    cut_out,      // has holes, such as leaves and bars: each point is there or not
    see_through,  // tints what lies behind it, such as glass: drawn last, from far to near
    water,        // see view/water.hpp. A painter that was told of no water shows it as solid
};
inline constexpr std::size_t kLayers = 4;

// In sixteenths of a cell, as fine as the shapes of a block game need. 0..16 is the whole width.
inline constexpr int kFine = 16;
struct Box {
    std::array<std::uint8_t, 3> low{0, 0, 0}, high{kFine, kFine, kFine};
    friend bool operator==(const Box&, const Box&) = default;
};

struct Material {
    float red = 1, green = 0, blue = 1;  // of linear light, so that light can be added up
    float opacity = 1;
    bool glows = false;
    float rough = 1;  // 0: a mirror, 1: dull. See view/surface.hpp
    float metal = 0;  // 1: metal
    std::uint8_t pattern = 0;  // which of the painter's patterns, counted from 1, and 0 for none. Only on what is solid
    std::uint8_t water = 0;  // for Layer::water: which of the painter's waters, counted from 1
    friend bool operator==(const Material&, const Material&) = default;
};

struct Look {
    bool empty = false;
    Layer layer = Layer::solid;
    // Faces between two cells of the same body are left out, even if they are see-through: a pond has no walls inside.
    std::uint16_t body = 0;
    std::array<std::uint16_t, 6> material{};  // one for each Side
    std::vector<Box> boxes;                   // none means that it fills its cell
    // Water reaches a little below the top of its cell, but fills it if there is more water above.
    bool fills_under_itself = false;
    // It hides the upper side of what lies under it, although its layer is not solid: far water, whose bed nobody sees. The banks beside
    // it stay, for its surface is not always as high as its cells (see WaterTops in view/level_cells.hpp).
    bool hides_ground = false;
    std::uint8_t light = 0;  // how brightly it lights the cells round it, up to 15. See cell_light.hpp
};

// Coarse cells stand for many small ones, so for them everything is a plain solid cube, or water, or nothing if it is thin.
std::vector<Look> far_looks(std::span<const Look> looks);

// A rectangle on the surface of a shape, in sixteenths from the cell's corner.
struct ShapeFace {
    Side side = Side::up;
    bool at_border = false;  // lies on the cell's own side, where a neighbour may hide it
    std::uint8_t plane = 0;  // how far along the side's axis
    std::uint8_t u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};

class LookTable {
public:
    // looks[id] belongs to the cells that hold id.
    explicit LookTable(std::span<const Look> looks);

    // One small number tells the mesher what to do with a cell; most cells need nothing else.
    static constexpr std::uint16_t kSolidCube = 1, kOtherCube = 2, kShape = 4, kClosed = 8, kFillsUnderItself = 16, kShades = 32, kFillsFarCells = 64;
    // `hides(side)`: that side of it covers what lies beyond. kClosed: all six do. kFillsFarCells: it counts where cells are put together.
    // kShades: a whole cube that keeps light of the sky from the faces round it. Leaves do; glass, water and what glows do not. See corners.hpp.
    static constexpr std::uint16_t hides(Side side) { return static_cast<std::uint16_t>(0x100U << index_of(side)); }
    std::uint16_t traits(CellId id) const { return traits_[id]; }

    std::uint16_t body(CellId id) const { return bodies_[id]; }
    // Material in the lower 16 bits, layer above: faces with equal keys can be joined.
    std::uint32_t face_key(CellId id, Side side) const { return keys_[id * std::size_t{6} + index_of(side)]; }
    int light(CellId id) const { return lights_[id]; }
    CellId filled(CellId id) const { return filled_[id]; }
    std::span<const ShapeFace> faces(CellId id) const {
        return std::span(faces_).subspan(first_face_[id], first_face_[id + std::size_t{1}] - first_face_[id]);
    }
    // Whether the shape reaches its own `side` everywhere in this rectangle.
    bool covers(CellId id, Side side, const ShapeFace& where) const;

private:
    using Cover = std::array<std::uint16_t, kFine>;  // a row of bits along u for each v
    void add(const Look& look, CellId id);

    std::vector<std::uint16_t> traits_;  // for all 65536 numbers, so that no look-up needs a check
    std::vector<std::uint16_t> bodies_;
    std::vector<std::uint8_t> lights_;
    std::vector<std::uint32_t> keys_;
    std::vector<CellId> filled_;
    std::vector<std::uint32_t> first_face_;
    std::vector<ShapeFace> faces_;
    std::vector<std::array<Cover, 6>> covers_;
};

}  // namespace engine
