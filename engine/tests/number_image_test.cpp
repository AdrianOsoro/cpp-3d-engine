// Pictures of numbers and the smaller ones made from them: shares are mixed as they are, normals stay directions, and what is lost of them is known.
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/view/number_image.hpp"

using namespace engine;

namespace {

using Point = std::array<std::uint8_t, 4>;
NumberImage image(int width, int height, NumberImage::Kind kind, auto at) {
    NumberImage out{.width = width, .height = height, .rgba = {}, .kind = kind};
    for (int i = 0; i < width * height; ++i) {
        const Point point = at(i % width, i / width);
        out.rgba.insert(out.rgba.end(), point.begin(), point.end());
    }
    return out;
}
Point point(const NumberImage& of, std::size_t i) { return {of.rgba[4 * i], of.rgba[4 * i + 1], of.rgba[4 * i + 2], of.rgba[4 * i + 3]}; }
std::uint8_t byte(float part) { return static_cast<std::uint8_t>(std::lround((part * 0.5F + 0.5F) * 255)); }

void test_shares() {
    const std::vector<NumberImage> all = with_smaller_ones(image(4, 2, NumberImage::Kind::shares, [](int x, int) { return x % 2 == 0 ? Point{0, 100, 255, 7} : Point{255, 200, 0, 7}; }));
    CHECK(all.size() == 3 && all[1].width == 2 && all[1].height == 1 && all[2].width == 1);
    for (std::size_t i = 1; i < all.size(); ++i) {
        CHECK((point(all[i], 0) == Point{128, 150, 128, 7}) && all[i].kind == NumberImage::Kind::shares);  // as numbers, and not as light: that would be 188
    }
}

void test_normals() {
    // Two slopes of 30 degrees that face each other.
    const float across = std::sin(0.5236F), out = std::cos(0.5236F);
    const auto facing = image(8, 8, NumberImage::Kind::normals, [&](int x, int) { return Point{byte(x % 2 == 0 ? across : -across), byte(0), byte(out), 255}; });
    const std::vector<NumberImage> all = with_smaller_ones(facing);
    CHECK(all.size() == 4);
    CHECK(all[0].rgba[0] == byte(across) && all[0].rgba[2] == 0);
    for (std::size_t i = 1; i < all.size(); ++i) {
        const Point middle = point(all[i], 0);
        CHECK(std::abs(middle[0] - 127.5F) < 1 && std::abs(middle[1] - 127.5F) < 1.1F);
        CHECK(std::abs(static_cast<float>(middle[2]) / 255 - std::tan(0.5236F)) < 0.01F);  // as steep as they were
    }
    // All the same: nothing is lost, however small.
    const std::vector<NumberImage> even = with_smaller_ones(image(8, 4, NumberImage::Kind::normals, [&](int, int) { return Point{byte(0.6F), byte(0), byte(0.8F), 0}; }));
    CHECK(std::abs(even.back().rgba[0] - byte(0.6F)) <= 1 && even.back().rgba[2] <= 6);
    // One that is too short, and one that is nothing at all.
    const std::vector<NumberImage> odd = with_smaller_ones(image(2, 1, NumberImage::Kind::normals, [&](int x, int) { return x == 0 ? Point{byte(0.3F), byte(0), byte(0.4F), 0} : Point{128, 127, 128, 0}; }));
    CHECK(std::abs(odd[0].rgba[0] - byte(0.6F)) <= 1 && std::abs(odd[0].rgba[4] - 127.5F) < 1);
}

}  // namespace

int main() {
    test_shares();
    test_normals();
    CHECK(throws<std::invalid_argument>([] { must_fit(NumberImage{}); }));
    CHECK(throws<std::invalid_argument>([] { static_cast<void>(with_smaller_ones(NumberImage{.width = 2, .height = 2, .rgba = {1, 2, 3}})); }));
}
