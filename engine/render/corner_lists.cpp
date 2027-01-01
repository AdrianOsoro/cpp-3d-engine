#include "engine/render/corner_lists.hpp"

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

bool same(const ShapeCorner& a, const ShapeCorner& b) { return a.at == b.at && a.normal == b.normal && a.texture == b.texture && a.along == b.along; }  // 0 is -0

}  // namespace

Shape with_corners(const Shape& shape, std::span<const std::uint32_t> from) { return {.corners = taken(shape.corners, from), .triangles = {}, .skin = taken(shape.skin, from)}; }

bool same_corner(const Shape& a, std::uint32_t corner_a, const Shape& b, std::uint32_t corner_b) {
    return same(a.corners[corner_a], b.corners[corner_b]) && a.skin.empty() == b.skin.empty() && (a.skin.empty() || a.skin[corner_a] == b.skin[corner_b]);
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
