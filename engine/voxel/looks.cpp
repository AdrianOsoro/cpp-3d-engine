#include "engine/voxel/looks.hpp"

#include <algorithm>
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
            for (int y = box.low[1]; y < box.high[1]; ++y) {
                for (int z = box.low[2]; z < box.high[2]; ++z) {
                    for (int x = box.low[0]; x < box.high[0]; ++x) {
                        filled_[index(x, y, z)] = true;
                    }
                }
            }
        }
    }
    // In the terms of a side: `depth` along its axis, then u and v.
    bool at(Side side, int depth, int u, int v) const {
        std::array<int, 3> p{};
        p[static_cast<std::size_t>(axis_of(side))] = depth;
        p[static_cast<std::size_t>(u_axis_of(side))] = u;
        p[static_cast<std::size_t>(v_axis_of(side))] = v;
        return filled_[index(p[0], p[1], p[2])];
    }
    // Whether every straight line along the axis meets something.
    bool closes(int axis) const {
        const Side side = static_cast<Side>(2 * axis);
        for (int i = 0; i < kFine * kFine; ++i) {
            bool met = false;
            for (int depth = 0; depth < kFine && !met; ++depth) {
                met = at(side, depth, i % kFine, i / kFine);
            }
            if (!met) {
                return false;
            }
        }
        return true;
    }
    std::size_t count() const { return static_cast<std::size_t>(std::ranges::count(filled_, true)); }

private:
    static std::size_t index(int x, int y, int z) { return static_cast<std::size_t>((y * kFine + z) * kFine + x); }
    std::array<bool, std::size_t{kFine} * kFine * kFine> filled_{};
};

}  // namespace

std::vector<Look> far_looks(std::span<const Look> looks) {
    constexpr std::size_t kLeast = std::size_t{kFine} * kFine * kFine / 4;  // a slab counts, a fence or a sign does not
    std::vector<Look> far(looks.begin(), looks.end());
    for (Look& look : far) {
        if (!look.empty && !look.boxes.empty()) {
            const FineCells fine(look.boxes);
            const bool closes = look.layer != Layer::cut_out && (fine.closes(0) || fine.closes(2));
            look.empty = look.crossed || (fine.count() < kLeast && !closes);
        }
        look.layer = look.layer == Layer::see_through && !look.fills_under_itself ? Layer::see_through : Layer::solid;
        look.boxes.clear();
        look.fills_under_itself = look.crossed = false;
    }
    return far;
}

LookTable::LookTable(std::span<const Look> looks) : traits_(0x10000), passages_(0x10000) {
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
    traits_[kUnknown] = kClosed;
    passages_[kUnknown] = static_cast<std::uint16_t>(kAllSides | stops(0) | stops(1) | stops(2));
    for (const Side side : kSides) {
        traits_[kUnknown] |= hides(side);
    }
}

void LookTable::add(const Look& look, CellId id) {
    bodies_.push_back(look.body);
    filled_.push_back(id);
    for (const std::uint16_t material : look.material) {
        keys_.push_back(material | static_cast<std::uint32_t>(look.layer) << 16);
    }
    covers_.emplace_back();
    if (look.lamp > kFullLight || look.dims > 3) {
        throw std::invalid_argument("a look shines or dims more than there is light");
    }
    std::uint16_t& traits = traits_[id];
    std::uint16_t& passage = passages_[id];
    passage = static_cast<std::uint16_t>(look.dims << 6 | look.lamp << 12);
    // Leaves and bars have holes, and water is no wall.
    const bool may_stop = look.layer != Layer::cut_out && !look.fills_under_itself;
    const bool solid = look.layer == Layer::solid;
    if (look.empty) {
        traits = 0;
    } else if (look.boxes.empty()) {
        traits = solid ? kSolidCube | kClosed : kOtherCube;
        for (const Side side : kSides) {
            covers_.back()[index_of(side)].fill(0xffff);
            traits |= solid ? hides(side) : std::uint16_t{0};
        }
        passage |= static_cast<std::uint16_t>((solid ? kAllSides : 0) | (may_stop ? stops(0) | stops(1) | stops(2) : 0));
    } else if (look.crossed) {
        if (look.boxes.size() != 1) {
            throw std::invalid_argument("crossed pictures need one box that says how large they are");
        }
        const FineCells checked(look.boxes);
        const Box& box = look.boxes[0];
        traits = kShape | kCrossed;
        for (const std::uint8_t diagonal : {std::uint8_t{0}, std::uint8_t{1}}) {
            faces_.push_back({Side::crossed, false, diagonal, box.low[0], box.low[1], box.high[0], box.high[1]});
        }
    } else {
        traits = kShape;
        const FineCells fine(look.boxes);
        for (int axis = 0; axis < 3; ++axis) {
            passage |= may_stop && fine.closes(axis) ? stops(axis) : std::uint16_t{0};
        }
        for (const Side side : kSides) {
            const int out = is_positive(side) ? 1 : -1, border = is_positive(side) ? kFine - 1 : 0;
            for (int depth = 0; depth < kFine; ++depth) {
                std::array<std::uint32_t, kFine> rows{};
                for (int v = 0; v < kFine; ++v) {
                    for (int u = 0; u < kFine; ++u) {
                        const bool shows = fine.at(side, depth, u, v) && (depth == border || !fine.at(side, depth + out, u, v));
                        rows[static_cast<std::size_t>(v)] |= shows ? 1U << u : 0;
                    }
                }
                if (depth == border) {
                    Cover& cover = covers_.back()[index_of(side)];
                    std::ranges::transform(rows, cover.begin(), [](std::uint32_t row) { return static_cast<std::uint16_t>(row); });
                    if (solid && std::ranges::all_of(cover, [](std::uint16_t row) { return row == 0xffff; })) {
                        traits |= hides(side);
                        passage |= blocks_light(side);
                    }
                }
                const auto yes = [](int) { return true; };
                join_squares(rows, [](int, int) { return 0; }, yes, yes, [&](int u0, int v0, int u1, int v1) {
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
