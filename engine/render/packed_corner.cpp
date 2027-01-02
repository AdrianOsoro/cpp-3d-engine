#include "engine/render/packed_corner.hpp"

#include <algorithm>
#include <cmath>

#include "engine/render/exact.hpp"

namespace engine {

namespace {

constexpr double kMost = 32767;             // of an SNORM of 16 bits; -32768 is not used, for it would be less than -1
constexpr double kMostOfFifteen = 16383;

std::int16_t number_of(double v) { return static_cast<std::int16_t>(std::floor(std::clamp(v, -1.0, 1.0) * kMost + 0.5)); }
float from_number(std::int16_t v) { return std::max(static_cast<float>(v) / static_cast<float>(kMost), -1.0F); }

std::array<double, 2> on_square(Vec3 way, Exact3 otherwise) {
    const Exact3 n = unit_or(exact(way), otherwise);
    const double sum = std::abs(n.x) + std::abs(n.y) + std::abs(n.z);
    double x = n.x / sum, y = n.y / sum;
    if (n.z < 0) {
        const double was = x;
        x = (1 - std::abs(y)) * (was < 0 ? -1 : 1);
        y = (1 - std::abs(was)) * (y < 0 ? -1 : 1);
    }
    return {x, y};
}
std::array<std::int16_t, 2> folded(Vec3 way, Exact3 otherwise) {
    const auto [x, y] = on_square(way, otherwise);
    return {number_of(x), number_of(y)};
}

}  // namespace

CardCorner card_corner(const ShapeCorner& corner) {
    const auto [x, y] = on_square({corner.along[0], corner.along[1], corner.along[2]}, {1, 0, 0});
    const auto first = static_cast<std::uint32_t>(static_cast<std::uint16_t>(number_of(x))), second = static_cast<std::uint32_t>(static_cast<std::int32_t>(std::floor(y * kMostOfFifteen + 0.5)));
    return {.at = corner.at, .normal = folded(corner.normal, {0, 1, 0}), .along = first | second << 17 | (corner.along[3] < 0 ? 0x10000U : 0U), .texture = corner.texture};
}
ShapeCorner corner_of(const CardCorner& corner) {
    const Vec3 along = opened(from_number(static_cast<std::int16_t>(corner.along & 0xffffU)), static_cast<float>(static_cast<std::int32_t>(corner.along) >> 17) / static_cast<float>(kMostOfFifteen));
    return {.at = corner.at, .normal = opened(from_number(corner.normal[0]), from_number(corner.normal[1])), .texture = corner.texture, .along = {along.x, along.y, along.z, (corner.along & 0x10000U) != 0 ? -1.0F : 1.0F}};
}

}  // namespace engine
