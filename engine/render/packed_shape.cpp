#include "engine/render/packed_shape.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "engine/render/exact.hpp"

namespace engine {

namespace {

constexpr double kMost = 32767;             // of an SNORM of 16 bits; -32768 is not used, for it would be less than -1
constexpr float kMostDegrees = 0.0038F;     // half a step each way, where the square is stretched most, in the middle of a face: sqrt(6) * sqrt(3) / 65534 radians, and some for floats
constexpr float kLargest = std::numeric_limits<float>::max();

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

double packed_way(float v, float middle, float half) { return half > 0 ? (static_cast<double>(v) - static_cast<double>(middle)) / static_cast<double>(half) : 0; }
float unpacked_way(std::int16_t v, float middle, float half) {  // in doubles, or a box as large as floats go would be left by rounding
    return static_cast<float>(std::clamp(static_cast<double>(middle) + static_cast<double>(half) * (v / kMost), -static_cast<double>(kLargest), static_cast<double>(kLargest)));
}

constexpr double kMostOfFifteen = 16383;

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

PackedBox box_round(std::span<const Shape* const> shapes) {
    Vec3 low{kLargest, kLargest, kLargest}, high{-kLargest, -kLargest, -kLargest};
    bool any = false;
    for (const Shape* const shape : shapes) {
        for (const ShapeCorner& corner : shape->corners) {
            low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
            high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
            any = true;
        }
    }
    if (!any) {
        return {};
    }
    PackedBox out;
    const auto one = [](float from, float to, float& middle, float& half) {
        middle = static_cast<float>((static_cast<double>(from) + static_cast<double>(to)) * 0.5);
        const double reach = std::max(static_cast<double>(to) - static_cast<double>(middle), static_cast<double>(middle) - static_cast<double>(from));
        half = static_cast<float>(reach);
        half = static_cast<double>(half) < reach ? std::nextafter(half, std::numeric_limits<float>::infinity()) : half;
    };
    one(low.x, high.x, out.middle.x, out.half.x), one(low.y, high.y, out.middle.y, out.half.y), one(low.z, high.z, out.middle.z, out.half.z);
    return out;
}

PackedShape packed(const Shape& shape, const PackedBox& box) {
    must_fit(shape);
    PackedShape out{.box = box, .corners = {}, .triangles = shape.triangles, .skin = shape.skin, .extra = shape.extra};
    out.corners.reserve(shape.corners.size());
    for (const ShapeCorner& from : shape.corners) {
        const Exact3 at{packed_way(from.at.x, box.middle.x, box.half.x), packed_way(from.at.y, box.middle.y, box.half.y), packed_way(from.at.z, box.middle.z, box.half.z)};
        const bool inside = std::abs(at.x) <= 1 && std::abs(at.y) <= 1 && std::abs(at.z) <= 1 && (box.half.x > 0 || from.at.x == box.middle.x) && (box.half.y > 0 || from.at.y == box.middle.y) &&
                            (box.half.z > 0 || from.at.z == box.middle.z);
        if (!inside) {  // or the box is none
            throw std::invalid_argument("a shape sticks out of the box that it is to be packed in");
        }
        out.corners.push_back({.at = {number_of(at.x), number_of(at.y), number_of(at.z)},
                               .side = static_cast<std::int16_t>(from.along[3] < 0 ? -32767 : 32767),
                               .normal = folded(from.normal, {0, 1, 0}),
                               .along = folded({from.along[0], from.along[1], from.along[2]}, {1, 0, 0}),
                               .texture = from.texture});
    }
    return out;
}

PackedShape packed(const Shape& shape) {
    must_fit(shape);
    const Shape* const one = &shape;
    return packed(shape, box_round(std::span(&one, 1)));
}

Shape unpacked(const PackedShape& shape) {
    Shape out{.corners = {}, .triangles = shape.triangles, .skin = shape.skin, .extra = shape.extra};
    out.corners.reserve(shape.corners.size());
    for (const PackedCorner& from : shape.corners) {
        const Vec3 along = opened(from_number(from.along[0]), from_number(from.along[1]));
        out.corners.push_back({.at = {unpacked_way(from.at[0], shape.box.middle.x, shape.box.half.x), unpacked_way(from.at[1], shape.box.middle.y, shape.box.half.y), unpacked_way(from.at[2], shape.box.middle.z, shape.box.half.z)},
                               .normal = opened(from_number(from.normal[0]), from_number(from.normal[1])),
                               .texture = from.texture,
                               .along = {along.x, along.y, along.z, from.side < 0 ? -1.0F : 1.0F}});
    }
    return out;
}

PackedError packed_error(const PackedBox& box) {
    const auto one = [](float middle, float half) {
        const double farthest = std::min(static_cast<double>(std::abs(middle)) + static_cast<double>(half), static_cast<double>(kLargest));
        const float there = static_cast<float>(farthest);
        const double apart = static_cast<double>(there) - static_cast<double>(std::nextafter(there, 0.0F));  // of two floats beside each other out there
        return std::nextafter(static_cast<float>(std::min(static_cast<double>(half) / (2 * kMost) + apart, static_cast<double>(kLargest))), std::numeric_limits<float>::infinity());
    };
    return {.at = {one(box.middle.x, box.half.x), one(box.middle.y, box.half.y), one(box.middle.z, box.half.z)}, .degrees = kMostDegrees};
}

}  // namespace engine
