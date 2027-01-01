#include "engine/rigid/soft/soft_plans.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

#include "engine/base/trig.hpp"

namespace engine::rigid {

namespace {

constexpr float kKinds = 3;  // of ties along the threads: over 1, 4 and 16 cells. Each has its share of the stiffness

}  // namespace

SoftPlan cloth(const ClothPlan& plan) {
    if (plan.across < 1 || plan.down < 1 || !(plan.wide > 0) || !(plan.high > 0) || !(plan.weighs > 0) || !(plan.stiff > 0)) {
        throw std::invalid_argument("a cloth needs cells, a size, a weight and some stiffness");
    }
    SoftPlan out;
    const auto cells_wide = static_cast<float>(plan.across), cells_high = static_cast<float>(plan.down);
    const float x = plan.wide / cells_wide, y = plan.high / cells_high;
    const auto number = [&](int column, int row) { return static_cast<std::uint32_t>(row * (plan.across + 1) + column); };
    for (int row = 0; row <= plan.down; ++row) {
        for (int column = 0; column <= plan.across; ++column) {
            out.points.push_back({(static_cast<float>(column) - cells_wide / 2) * x, (cells_high / 2 - static_cast<float>(row)) * y, 0});
            const float share = (column == 0 || column == plan.across ? 0.5f : 1) * (row == 0 || row == plan.down ? 0.5f : 1);
            out.weighs.push_back(plan.weighs * x * y * share);
        }
    }
    // A tie stands for the strip of cloth on both sides of it. A strip at the edge is half as wide.
    const auto tie = [&](std::uint32_t one, std::uint32_t two, float gives) { out.ties.push_back({one, two, gives}); };
    const float slant = trig::hypot(x, y), slanted = slant / (plan.stiff * std::max(plan.slants, 1e-4f) * std::min(x, y) / 2);
    for (int row = 0; row <= plan.down; ++row) {
        for (int column = 0; column <= plan.across; ++column) {
            const float wide = row == 0 || row == plan.down ? 0.5f : 1, high = column == 0 || column == plan.across ? 0.5f : 1;
            if (column < plan.across) {
                tie(number(column, row), number(column + 1, row), kKinds * x / (plan.stiff * y * wide));
            }
            if (row < plan.down) {
                tie(number(column, row), number(column, row + 1), kKinds * y / (plan.stiff * x * high));
            }
            if (column < plan.across && row < plan.down) {
                tie(number(column, row), number(column + 1, row + 1), slanted), tie(number(column + 1, row), number(column, row + 1), slanted);
            }
            // A strip whose middle point is off by l a / 2 is bent by the angle a over the length l, and that takes bends * width * a^2 / 2l.
            if (plan.bends > 0 && column + 2 <= plan.across) {
                out.bends.push_back({number(column, row), number(column + 1, row), number(column + 2, row), x * x * x / (plan.bends * y * wide)});
            }
            if (plan.bends > 0 && row + 2 <= plan.down) {
                out.bends.push_back({number(column, row), number(column, row + 1), number(column, row + 2), y * y * y / (plan.bends * x * high)});
            }
        }
    }
    // The rest of the stiffness lies in ropes along the threads. A small step hands a pull on only from point to point, so without them a light net would
    // stretch under a heavy crate far more than it should. They begin elsewhere in each row, or one would see where.
    for (const int cells : {4, 16}) {
        for (int row = 0; row <= plan.down; ++row) {
            for (int from = 0, to = 1 + row * 5 % cells; from < plan.across; from = to, to += cells) {
                to = std::min(to, plan.across);
                out.ties.push_back({number(from, row), number(to, row), kKinds * static_cast<float>(to - from) * x / (plan.stiff * y * (row == 0 || row == plan.down ? 0.5f : 1)), true});
            }
        }
        for (int column = 0; column <= plan.across; ++column) {
            for (int from = 0, to = 1 + column * 5 % cells; from < plan.down; from = to, to += cells) {
                to = std::min(to, plan.down);
                out.ties.push_back({number(column, from), number(column, to), kKinds * static_cast<float>(to - from) * y / (plan.stiff * x * (column == 0 || column == plan.across ? 0.5f : 1)), true});
            }
        }
    }
    for (int row = 0; row < plan.down; ++row) {
        for (int column = 0; column < plan.across; ++column) {
            const std::uint32_t a = number(column, row), b = number(column, row + 1), c = number(column + 1, row + 1), d = number(column + 1, row);
            if ((row + column) % 2 == 0) {  // by turns, so that it has no way in which it likes to fold
                out.skin.insert(out.skin.end(), {a, b, c, a, c, d});
            } else {
                out.skin.insert(out.skin.end(), {a, b, d, b, c, d});
            }
        }
    }
    out.brakes = 0.03f;
    return out;
}

SoftPlan solid(std::array<int, 3> cells, const std::function<Vec3(Vec3 corner)>& place, float density, float stiff) {
    if (std::ranges::any_of(cells, [](int n) { return n < 1; }) || !(density > 0) || !(stiff > 0)) {
        throw std::invalid_argument("something solid needs cells, a weight and some stiffness");
    }
    SoftPlan out;
    out.stiff = stiff;
    const auto number = [&](int x, int y, int z) { return static_cast<std::uint32_t>((z * (cells[1] + 1) + y) * (cells[0] + 1) + x); };
    for (int z = 0; z <= cells[2]; ++z) {
        for (int y = 0; y <= cells[1]; ++y) {
            for (int x = 0; x <= cells[0]; ++x) {
                out.points.push_back(place({static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)}));
            }
        }
    }
    out.weighs.assign(out.points.size(), 0);
    // Six pieces round the diagonal of each cell (Kuhn), so that those of neighbours fit together: from its low corner along the three axes, in each order.
    constexpr std::array<std::array<int, 3>, 6> kOrders{{{0, 1, 2}, {1, 2, 0}, {2, 0, 1}, {0, 2, 1}, {2, 1, 0}, {1, 0, 2}}};
    for (int z = 0; z < cells[2]; ++z) {
        for (int y = 0; y < cells[1]; ++y) {
            for (int x = 0; x < cells[0]; ++x) {
                for (std::size_t order = 0; order < kOrders.size(); ++order) {
                    std::array<int, 3> at{x, y, z};
                    std::array<std::uint32_t, 4> piece{number(x, y, z)};
                    for (std::size_t i = 0; i < 3; ++i) {
                        ++at[static_cast<std::size_t>(kOrders[order][i])];
                        piece[i + 1] = number(at[0], at[1], at[2]);
                    }
                    if (order >= 3) {
                        std::swap(piece[1], piece[2]);  // the other three are mirrored
                    }
                    out.pieces.push_back(piece);
                    const Vec3 a = out.points[piece[0]], one = out.points[piece[1]] - a, two = out.points[piece[2]] - a, three = out.points[piece[3]] - a;
                    for (const std::uint32_t corner : piece) {
                        out.weighs[corner] += density * std::abs(dot(cross(one, two), three)) / 24;
                    }
                }
            }
        }
    }
    // The six sides, cut by the same diagonals as the pieces behind them.
    const auto side = [&](int wide, int high, const auto& at, bool turned) {
        for (int i = 0; i < wide; ++i) {
            for (int k = 0; k < high; ++k) {
                const std::uint32_t a = at(i, k), b = at(i + 1, k), c = at(i + 1, k + 1), d = at(i, k + 1);
                if (turned) {
                    out.skin.insert(out.skin.end(), {a, c, b, a, d, c});
                } else {
                    out.skin.insert(out.skin.end(), {a, b, c, a, c, d});
                }
            }
        }
    };
    for (const bool far : {false, true}) {
        side(cells[0], cells[1], [&](int i, int k) { return number(i, k, far ? cells[2] : 0); }, !far);
        side(cells[1], cells[2], [&](int i, int k) { return number(far ? cells[0] : 0, i, k); }, !far);
        side(cells[2], cells[0], [&](int i, int k) { return number(k, far ? cells[1] : 0, i); }, !far);
    }
    return out;
}

SoftPlan soft_box(Vec3 half, std::array<int, 3> cells, float density, float stiff) {
    const Vec3 size{2 * half.x / static_cast<float>(cells[0]), 2 * half.y / static_cast<float>(cells[1]), 2 * half.z / static_cast<float>(cells[2])};
    return solid(cells, [&](Vec3 c) { return Vec3{c.x * size.x - half.x, c.y * size.y - half.y, c.z * size.z - half.z}; }, density, stiff);
}

// A cube blown up to a ball so that its cells stay about as large as each other.
SoftPlan soft_ball(float radius, int cells, float density, float stiff) {
    const float half = static_cast<float>(cells) / 2;
    return solid({cells, cells, cells}, [&](Vec3 c) {
        const Vec3 on = (c - Vec3{half, half, half}) * (1 / half), square{on.x * on.x, on.y * on.y, on.z * on.z};
        return Vec3{on.x * std::sqrt(1 - square.y / 2 - square.z / 2 + square.y * square.z / 3), on.y * std::sqrt(1 - square.z / 2 - square.x / 2 + square.z * square.x / 3), on.z * std::sqrt(1 - square.x / 2 - square.y / 2 + square.x * square.y / 3)} * radius;
    }, density, stiff);
}

}  // namespace engine::rigid
