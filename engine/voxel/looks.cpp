#include "engine/voxel/looks.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>

#include "engine/voxel/rectangles.hpp"

namespace engine {

namespace {

// Which of a cell's 16 x 16 x 16 fine cells a shape fills. Overlapping boxes simply fill the same ones, so what is left
// is the true surface, without the faces where boxes touch inside a stair.
class FineCells {
public:
    explicit FineCells(std::span<const Box> boxes) {
        for (const Box& box : boxes) {
            for (std::size_t i = 0; i < 3; ++i) {
                if (box.low[i] >= box.high[i] || box.high[i] > kFine) {
                    throw std::invalid_argument("a box of a shape is empty or leaves its cell");
                }
            }
            const auto bits = [&](std::size_t axis) { return static_cast<std::uint16_t>((1U << box.high[axis]) - (1U << box.low[axis])); };
            for (std::size_t y = box.low[1]; y < box.high[1]; ++y) {
                for (std::size_t z = box.low[2]; z < box.high[2]; ++z) {
                    along_x_[y][z] |= bits(0);
                }
                for (std::size_t x = box.low[0]; x < box.high[0]; ++x) {
                    along_z_[y][x] |= bits(2);
                }
            }
        }
    }
    // In the terms of a side: a bit for each u, `depth` cells along its axis.
    std::uint32_t row(Side side, std::size_t depth, std::size_t v) const { return axis_of(side) == 0 ? along_z_[v][depth] : axis_of(side) == 1 ? along_x_[depth][v] : along_x_[v][depth]; }
    std::size_t count() const {
        std::size_t sum = 0;
        for (const Rows& rows : along_x_) {
            for (const std::uint16_t row : rows) {
                sum += static_cast<std::size_t>(std::popcount(row));
            }
        }
        return sum;
    }

private:
    using Rows = std::array<std::uint16_t, kFine>;
    std::array<Rows, kFine> along_x_{}, along_z_{};  // the same cells twice: for each y and z a bit for each x, and for each y and x one for each z
};

}  // namespace

std::vector<Look> far_looks(std::span<const Look> looks) {
    constexpr std::size_t kLeast = std::size_t{kFine} * kFine * kFine / 4;  // a slab counts, a fence or a sign does not
    std::vector<Look> far(looks.begin(), looks.end());
    for (Look& look : far) {
        look.empty = look.empty || (!look.boxes.empty() && FineCells(look.boxes).count() < kLeast);
        look.layer = look.layer == Layer::water ? Layer::water : Layer::solid;
        look.hides_ground = look.layer == Layer::water;
        look.boxes.clear();
        look.fills_under_itself = false;
    }
    return far;
}

LookTable::LookTable(std::span<const Look> looks) : traits_(0x10000), lights_(0x10000) {
    const auto fill = std::ranges::count(looks, true, &Look::fills_under_itself);
    if (looks.size() + static_cast<std::size_t>(fill) >= kUnknown) {
        throw std::length_error("too many looks");
    }
    first_face_.push_back(0);
    std::vector<Look> filled;
    for (std::size_t id = 0; id < looks.size(); ++id) {
        add(looks[id], static_cast<CellId>(id));
        if (looks[id].fills_under_itself) {
            // The full form gets a number of its own behind all the others.
            traits_[id] |= kFillsUnderItself;
            filled_.back() = static_cast<CellId>(looks.size() + filled.size());
            filled.push_back(looks[id]);
            filled.back().boxes.clear();
        }
    }
    for (const Look& look : filled) {
        add(look, static_cast<CellId>(bodies_.size()));
    }
    traits_[kUnknown] = kClosed | kFillsFarCells;
    for (const Side side : kSides) {
        traits_[kUnknown] |= hides(side);
    }
}

void LookTable::add(const Look& look, CellId id) {
    if (look.light > 15) {
        throw std::invalid_argument("a look gives more light than 15");
    }
    bodies_.push_back(look.body);
    lights_[id] = look.light;
    filled_.push_back(id);
    for (const std::uint16_t material : look.material) {
        keys_.push_back(material | static_cast<std::uint32_t>(look.layer) << 16);
    }
    covers_.emplace_back();
    std::uint16_t& traits = traits_[id];
    const bool solid = look.layer == Layer::solid;
    if (look.empty) {
        traits = 0;
    } else if (look.boxes.empty()) {
        traits = solid ? kSolidCube | kClosed | kFillsFarCells : look.hides_ground ? kOtherCube | kFillsFarCells | hides(Side::down) : kOtherCube;
        traits |= look.layer != Layer::see_through && look.layer != Layer::water && look.light == 0 ? kShades : std::uint16_t{0};
        for (const Side side : kSides) {
            covers_.back()[index_of(side)].fill(0xffff);
            traits |= solid ? hides(side) : std::uint16_t{0};
        }
    } else {
        traits = kShape;
        const FineCells fine(look.boxes);
        for (const Side side : kSides) {
            const int out = is_positive(side) ? 1 : -1, border = is_positive(side) ? kFine - 1 : 0;
            for (int depth = 0; depth < kFine; ++depth) {
                std::array<std::uint32_t, kFine> rows{};
                for (std::size_t v = 0; v < rows.size(); ++v) {
                    const std::uint32_t beyond = depth == border ? 0 : fine.row(side, static_cast<std::size_t>(depth + out), v);
                    rows[v] = fine.row(side, static_cast<std::size_t>(depth), v) & ~beyond;
                }
                if (depth == border) {
                    Cover& cover = covers_.back()[index_of(side)];
                    std::ranges::transform(rows, cover.begin(), [](std::uint32_t row) { return static_cast<std::uint16_t>(row); });
                    if (solid && std::ranges::all_of(cover, [](std::uint16_t row) { return row == 0xffff; })) {
                        traits |= hides(side);
                    }
                }
                join_squares(rows, [](int, int) { return 0; }, [&](int u0, int v0, int u1, int v1) {
                    const auto small = [](int value) { return static_cast<std::uint8_t>(value); };
                    faces_.push_back({side, depth == border, small(depth + (is_positive(side) ? 1 : 0)), small(u0), small(v0), small(u1), small(v1)});
                });
            }
        }
    }
    first_face_.push_back(static_cast<std::uint32_t>(faces_.size()));
}

bool LookTable::covers(CellId id, Side side, const ShapeFace& where) const {
    const Cover& cover = covers_[id][index_of(side)];
    const auto wanted = static_cast<unsigned>((1U << where.u1) - (1U << where.u0));
    for (std::size_t v = where.v0; v < where.v1; ++v) {
        if ((cover[v] & wanted) != wanted) {
            return false;
        }
    }
    return true;
}

}  // namespace engine
