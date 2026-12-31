#include "engine/tools/convert/bumps.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace convert {

using namespace engine;

namespace {

// Number `which` of the point at `x`, `y` of a picture of `width` by `height`, as if this one were as large. 0 to 1. It goes on over its edges.
float read(const Image& image, int x, int y, int width, int height, int which) {
    const float u = (static_cast<float>(x) + 0.5F) * static_cast<float>(image.width) / static_cast<float>(width) - 0.5F, v = (static_cast<float>(y) + 0.5F) * static_cast<float>(image.height) / static_cast<float>(height) - 0.5F;
    const int i = static_cast<int>(std::floor(u)), j = static_cast<int>(std::floor(v));
    const auto at = [&](int a, int b) {
        const auto row = static_cast<std::size_t>((b + image.height) % image.height), column = static_cast<std::size_t>((a + image.width) % image.width);
        return static_cast<float>(image.rgba[4 * (row * static_cast<std::size_t>(image.width) + column) + static_cast<std::size_t>(which)]);
    };
    const float right = u - static_cast<float>(i), down = v - static_cast<float>(j);
    return std::lerp(std::lerp(at(i, j), at(i + 1, j), right), std::lerp(at(i, j + 1), at(i + 1, j + 1), right), down) / 255;
}

}  // namespace

Relief relief_of(const Image* bumps, float strength, const Image* rough) {
    int width = 1, height = 1;
    for (const Image* const one : {bumps, rough}) {
        if (one != nullptr) {
            must_fit(*one);
            width = std::max(width, one->width), height = std::max(height, one->height);
        }
    }
    Relief out{width, height, {}};
    out.points.reserve(std::size_t{4} * static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float right = 0, down = 0, part = 1;
            if (bumps != nullptr) {
                const auto number = [&](int which) { return 2 * read(*bumps, x, y, width, height, which) - 1; };
                const float out_of_it = std::max(number(2), 0.01F);  // what looks into the surface is damaged, and becomes as steep as can be
                right = -number(0) * strength / out_of_it;
                down = number(1) * strength / out_of_it;  // green is up, and ours is down
            }
            if (rough != nullptr) {
                part = read(*rough, x, y, width, height, 1);
            }
            out.points.insert(out.points.end(), {byte_of_slope(right), byte_of_slope(down), 0, static_cast<std::uint8_t>(std::lround(255 * part))});
        }
    }
    return out;
}

Metal metal_of(const Image& picture) {
    must_fit(picture);
    double sum = 0;
    std::uint8_t least = 255, most = 0;
    for (std::size_t i = 2; i < picture.rgba.size(); i += 4) {
        sum += picture.rgba[i];
        least = std::min(least, picture.rgba[i]), most = std::max(most, picture.rgba[i]);
    }
    constexpr int kAlike = 32;  // of 255
    const std::size_t dots = picture.rgba.size() / 4;
    return {static_cast<float>(sum / (255.0 * static_cast<double>(dots))), most - least > kAlike};
}

void lay_pictures(std::span<ShapeCorner> corners, std::span<const std::uint32_t> triangles) {
    // On each triangle the picture's numbers grow in two directions. A corner takes the mean of its triangles, larger ones counting more.
    std::vector<Vec3> rights(corners.size()), downs(corners.size());
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        const ShapeCorner &a = corners[triangles[i]], &b = corners[triangles[i + 1]], &c = corners[triangles[i + 2]];
        const Vec3 one = b.at - a.at, two = c.at - a.at;
        const float u1 = b.texture[0] - a.texture[0], v1 = b.texture[1] - a.texture[1], u2 = c.texture[0] - a.texture[0], v2 = c.texture[1] - a.texture[1];
        const float turned = u1 * v2 - u2 * v1 < 0 ? -1.0F : 1.0F;  // the picture may lie there with its back to us
        for (const std::size_t corner : {triangles[i], triangles[i + 1], triangles[i + 2]}) {
            rights[corner] = rights[corner] + (one * v2 - two * v1) * turned;
            downs[corner] = downs[corner] + (two * u1 - one * u2) * turned;
        }
    }
    for (std::size_t i = 0; i < corners.size(); ++i) {
        ShapeCorner& to = corners[i];
        const Vec3 along = rights[i] - to.normal * dot(rights[i], to.normal);
        const float size = std::sqrt(dot(along, along));
        if (size > 0 && std::isfinite(size)) {
            const Vec3 right = along * (1 / size);
            to.along = {right.x, right.y, right.z, dot(cross(to.normal, right), downs[i]) < 0 ? -1.0F : 1.0F};
        }
    }
}

}  // namespace convert
