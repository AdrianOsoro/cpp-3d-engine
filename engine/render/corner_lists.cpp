#include "engine/render/corner_lists.hpp"

#include <array>
#include <tuple>

namespace engine {

namespace {

template <typename One>
std::vector<One> taken(const std::vector<One>& all, std::span<const std::uint32_t> from) {
    std::vector<One> out;
    if (!all.empty()) {
        out.reserve(from.size());
        for (const std::uint32_t one : from) {
            out.push_back(all[one]);
        }
    }
    return out;
}

auto numbers(const ShapeCorner& c) {  // all of it
    return std::array{c.at.x, c.at.y, c.at.z, c.normal.x, c.normal.y, c.normal.z, c.texture[0], c.texture[1], c.along[0], c.along[1], c.along[2], c.along[3]};
}

}  // namespace

Shape with_corners(const Shape& shape, std::span<const std::uint32_t> from) {
    return {.corners = taken(shape.corners, from), .triangles = {}, .skin = taken(shape.skin, from), .extra = taken(shape.extra, from)};
}

std::partial_ordering order_of(const Shape& a, std::uint32_t corner_a, const Shape& b, std::uint32_t corner_b) {
    if (const auto order = numbers(a.corners[corner_a]) <=> numbers(b.corners[corner_b]); std::is_neq(order)) {
        return order;
    }
    const auto skin = [](const Shape& shape, std::uint32_t corner) { return shape.skin.empty() ? SkinCorner{} : shape.skin[corner]; };
    const SkinCorner skin_a = skin(a, corner_a), skin_b = skin(b, corner_b);
    if (const auto order = std::tuple(a.skin.empty(), skin_a.bones, skin_a.shares) <=> std::tuple(b.skin.empty(), skin_b.bones, skin_b.shares); std::is_neq(order)) {
        return order;
    }
    const auto extra = [](const Shape& shape, std::uint32_t corner) { return shape.extra.empty() ? ShapeExtra{} : shape.extra[corner]; };
    const ShapeExtra extra_a = extra(a, corner_a), extra_b = extra(b, corner_b);
    return std::tuple(a.extra.empty(), extra_a.texture, extra_a.colour) <=> std::tuple(b.extra.empty(), extra_b.texture, extra_b.colour);
}

std::vector<std::uint32_t> in_order_of_use(std::span<std::uint32_t> triangles, std::size_t corners) {
    std::vector<std::uint32_t> place(corners, UINT32_MAX), from;
    from.reserve(corners);
    for (std::uint32_t& corner : triangles) {
        std::uint32_t& to = place[corner];
        if (to == UINT32_MAX) {
            to = static_cast<std::uint32_t>(from.size());
            from.push_back(corner);
        }
        corner = to;
    }
    return from;
}

}  // namespace engine
