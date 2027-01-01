// Pictures packed as a model wears them: which layers each kind has, and that what comes out again is what a card without these formats would have been given, or nearly.
#include <algorithm>
#include <cmath>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/packed_pictures.hpp"
#include "engine/view/packed_texture.hpp"

using namespace engine;
using namespace packed_pictures;

namespace {

template <typename Kind>
std::vector<Image> as_images(const std::vector<Kind>& sizes) {
    std::vector<Image> out;
    for (const PictureView& one : views_of(sizes)) {
        out.push_back({one.width, one.height, {one.points.begin(), one.points.end()}});
    }
    return out;
}
// The least of all sizes that have enough points to speak of a mean.
double least_likeness(const std::vector<Image>& was, const std::vector<Image>& is, const std::vector<std::size_t>& which) {
    CHECK(was.size() == is.size());
    double least = 99;
    for (std::size_t i = 0; i < was.size(); ++i) {
        CHECK(was[i].width == is[i].width && was[i].height == is[i].height);
        least = was[i].width >= 8 ? std::min(least, likeness(was[i], is[i], which)) : least;
    }
    return least;
}

// Bumps of every size, so that the smaller ones lose some of them.
NumberImage bumpy(int edge) {
    const Image drawn = picture(edge, edge, [=](int x, int y) {
        const float u = static_cast<float>(x), v = static_cast<float>(y);
        const Vec3 way = unit(Vec3{0.5F * std::sin(u * 0.9F) + 0.3F * std::sin(v * 0.05F), 0.4F * std::cos(v * 0.7F + u * 0.1F), 1});
        return Point{byte(127.5F + 127.5F * way.x), byte(127.5F + 127.5F * way.y), byte(127.5F + 127.5F * way.z), 255};
    });
    return {drawn.width, drawn.height, drawn.rgba, NumberImage::Kind::normals};
}

void test_normals(Jobs& jobs) {
    const NumberImage normals = bumpy(128);
    const PackedTexture packed = packed_texture(normals, jobs);
    must_fit(packed);
    CHECK(packed.kind == PictureKind::normals && packed.layers.size() == 2 && packed.width() == 128 && packed.height() == 128);
    const std::vector<Image> was = as_images(with_smaller_ones(normals)), is = unpacked_sizes(packed, jobs);
    const double ways = least_likeness(was, is, {0, 1}), uneven = least_likeness(was, is, {2});
    std::println("normals: x and y {:.1f} dB, how uneven {:.1f} dB, {} bytes instead of {}", ways, uneven, packed.bytes(), 4 * 128 * 128 * 4 / 3);
    CHECK(ways > 38 && uneven > 42);
    CHECK(std::ranges::max(is[2].rgba) > 0 && is[0].rgba[2] == 0 && is[2].rgba[2] > 40);  // the third number: nothing at first, and then what was lost
}

void test_others(Jobs& jobs) {
    const Image paint = ramp(64), shade = picture(32, 64, [](int x, int y) { return Point{byte(static_cast<float>(4 * x + 2 * y)), 255, 255, 255}; });
    const PackedTexture colours = packed_texture(paint, jobs);
    CHECK(colours.kind == PictureKind::colours && colours.layers.size() == 1 && least_likeness(with_smaller_ones(paint), unpacked_sizes(colours, jobs), {0, 1, 2, 3}) > 45);
    const NumberImage shares{shade.width, shade.height, shade.rgba};
    const PackedTexture all = packed_texture(shares, jobs), red = packed_texture(shares, jobs, NumbersRead::red);
    CHECK(all.kind == PictureKind::shares && red.kind == PictureKind::shares && red.bytes() * 2 == all.bytes());
    const double of_all = least_likeness(as_images(with_smaller_ones(shares)), unpacked_sizes(all, jobs), {0, 1, 2, 3}), of_red = least_likeness(as_images(with_smaller_ones(shares)), unpacked_sizes(red, jobs), {0});
    std::println("shares: {:.1f} dB, red alone {:.1f} dB", of_all, of_red);
    CHECK(of_all > 45 && of_red > 36);
    std::vector<float> heights, rough;
    for (int i = 0; i < 64 * 64; ++i) {
        heights.push_back(0.004F * std::sin(static_cast<float>(i % 64) * 0.39F) * std::cos(static_cast<float>(i / 64) * 0.2F)), rough.push_back(0.5F + 0.4F * std::sin(static_cast<float>(i / 64) * 0.1F));
    }
    const Relief relief = make_relief(64, 64, heights, rough, 1);
    const PackedTexture of_relief = packed_texture(relief, jobs);
    CHECK(of_relief.kind == PictureKind::relief && of_relief.layers.size() == 2 && least_likeness(as_images(with_smaller_ones(relief)), unpacked_sizes(of_relief, jobs), {0, 1, 2, 3}) > 42);
}

void test_refusals(Jobs& jobs) {
    const PackedTexture good = packed_texture(bumpy(16), jobs);
    const auto refused = [&](const auto& spoil) {
        PackedTexture wrong = good;
        spoil(wrong);
        return throws<std::invalid_argument>([&] { must_fit(wrong); });
    };
    CHECK(!refused([](PackedTexture&) {}));
    CHECK(refused([](PackedTexture& one) { one.layers.pop_back(); }) && refused([](PackedTexture& one) { one.layers.clear(); }));
    CHECK(refused([](PackedTexture& one) { one.kind = PictureKind::colours; }) && refused([](PackedTexture& one) { one.kind = static_cast<PictureKind>(4); }));
    CHECK(refused([](PackedTexture& one) { one.layers[1].packing = Packing::colours; }) && refused([](PackedTexture& one) { one.layers[1].sizes.pop_back(); }));
    CHECK(refused([](PackedTexture& one) { one.layers[0].sizes.pop_back(), one.layers[1].sizes.pop_back(); }));  // not down to a single point
    CHECK(refused([](PackedTexture& one) { one.layers[0].sizes[1].blocks.pop_back(); }) && refused([](PackedTexture& one) { one.layers[1].sizes[2].width = 3; }));
    CHECK(refused([](PackedTexture& one) { one.layers[0].sizes[0].width = -16; }) && refused([](PackedTexture& one) { one.layers[0].sizes.clear(), one.layers[1].sizes.clear(); }));
}

}  // namespace

int main() {
    Jobs jobs;
    test_normals(jobs);
    test_others(jobs);
    test_refusals(jobs);
    std::println("packed textures: all good");
}
