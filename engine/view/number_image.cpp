#include "engine/view/number_image.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "engine/base/maths.hpp"
#include "engine/view/halved.hpp"
#include "engine/view/texture.hpp"
#include "engine/view/to_byte.hpp"

namespace engine {

namespace {

constexpr float kLargest = 255;
std::uint8_t byte_of(float share) { return nearest_byte(std::clamp(share, 0.0F, 1.0F) * kLargest); }
std::uint8_t byte_of_part(float part) { return byte_of(part * 0.5F + 0.5F); }  // from -1 to 1
float part_of(std::uint8_t byte) { return static_cast<float>(byte) / kLargest * 2 - 1; }

// `all`: of each point the mean of normals as long as 1. The shorter it is, the more they look different ways.
NumberImage normals_from(const Numbers& means) {
    NumberImage out{.width = means.width, .height = means.height, .rgba = {}, .kind = NumberImage::Kind::normals};
    out.rgba.reserve(means.all.size());
    for (std::size_t i = 0; i < means.all.size(); i += kNumbersEach) {
        const Vec3 mean{means.all[i], means.all[i + 1], means.all[i + 2]};
        const float squared = dot(mean, mean);
        const bool any = squared > 1e-6F;  // else they look all ways at once
        const Vec3 way = any ? mean * (1 / std::sqrt(squared)) : Vec3{0, 0, 1};
        // Two slopes of the same steepness that face each other have a mean as long as the cosine of their angle, and this is then just that steepness.
        const float lost = any ? std::sqrt(std::max(1 - squared, 0.0F) / squared) : 1;
        out.rgba.insert(out.rgba.end(), {byte_of_part(way.x), byte_of_part(way.y), byte_of(lost), 255});
    }
    return out;
}

Numbers numbers_of(const NumberImage& image) {
    Numbers out{image.width, image.height, {}};
    out.all.reserve(image.rgba.size());
    for (std::size_t i = 0; i < image.rgba.size(); i += kNumbersEach) {
        if (image.kind == NumberImage::Kind::normals) {
            const Vec3 told{part_of(image.rgba[i]), part_of(image.rgba[i + 1]), part_of(image.rgba[i + 2])};
            const float length = std::sqrt(dot(told, told));
            const Vec3 way = length > 0.1F ? told * (1 / length) : Vec3{0, 0, 1};  // what is as good as nothing looks nowhere
            out.all.insert(out.all.end(), {way.x, way.y, way.z, 1});
        } else {
            for (std::size_t part = 0; part < kNumbersEach; ++part) {
                out.all.push_back(static_cast<float>(image.rgba[i + part]) / kLargest);
            }
        }
    }
    return out;
}

}  // namespace

void must_fit(const NumberImage& image) { must_fit(image.width, image.height, image.rgba.size()); }

std::vector<NumberImage> with_smaller_ones(const NumberImage& image) {
    must_fit(image);
    const bool normals = image.kind == NumberImage::Kind::normals;
    Numbers now = numbers_of(image);
    std::vector<NumberImage> out;
    out.push_back(normals ? normals_from(now) : image);
    if (normals) {  // rounding made none of them uneven
        for (std::size_t i = 2; i < out[0].rgba.size(); i += kNumbersEach) {
            out[0].rgba[i] = 0;
        }
    }
    while (now.width > 1 || now.height > 1) {
        now = halved(now);  // from the exact sums, so that rounding does not add up
        if (normals) {
            out.push_back(normals_from(now));
            continue;
        }
        NumberImage& small = out.emplace_back(NumberImage{.width = now.width, .height = now.height, .rgba = {}});
        small.rgba.reserve(now.all.size());
        std::ranges::transform(now.all, std::back_inserter(small.rgba), byte_of);
    }
    return out;
}

}  // namespace engine
