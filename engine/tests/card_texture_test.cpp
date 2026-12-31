// Pictures on shapes, on the graphics card: they lie where they should, get calmer with distance without getting darker, stay sharp along
// a floor that is seen at a flat angle, and never mix with their neighbours in the same array.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
constexpr float kGrey = 0.5F;  // half of the light, which is what black and white points give together
using Picture = std::vector<std::uint8_t>;

template <typename ColourAt>
Image image(int width, int height, ColourAt colour_at) {
    Image out{width, height, {}};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::array<std::uint8_t, 3> c = colour_at(x, y);
            out.rgba.insert(out.rgba.end(), {c[0], c[1], c[2], 255});
        }
    }
    return out;
}
constexpr std::array<std::uint8_t, 3> kBlack{0, 0, 0}, kWhite{255, 255, 255};

// Two metres each way round the middle, and looks up. The picture lies on it `times` times each way, its top in the north.
Shape floor(float times) {
    Shape out;
    for (const auto& [x, z] : {std::pair{-1.0F, -1.0F}, {-1.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, -1.0F}}) {
        out.corners.push_back({.at = {x, 0, z}, .normal = {0, 1, 0}, .texture = {(x + 1) / 2 * times, (z + 1) / 2 * times}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

struct Scene {
    explicit Scene(Card& card) : painter(card, kWidth, kHeight, 1) { painter.draw_film(false); }  // what is measured here is light, and not how film shows it
    Picture picture(ShapeHandle shape, const Camera& camera, TextureHandle textures, std::uint32_t layer, float size, float colour = 1) {
        const std::vector<ShapeThing> things{{sized(placement({}, camera.eye), {size, size, size}), {.red = colour, .green = colour, .blue = colour}}};
        const std::vector<ShapeGroup> groups{{.shape = shape, .things = things, .textures = textures, .layer = layer}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
        return painter.rgb();
    }
    CardPainter painter;
};
int at(const Picture& picture, int x, int y, int channel = 1) { return picture[static_cast<std::size_t>(3 * (y * kWidth + x) + channel)]; }

const Camera kFromAbove = Camera::looking({0, 3, 0.001}, {0, 0, 0}, 40, kWidth, kHeight);

void test_where_it_lies(Card& card) {
    Scene scene(card);
    // Red, green, blue and white: the upper left corner lies in the north-west.
    const Image four = image(64, 64, [](int x, int y) { return y < 32 ? (x < 32 ? std::array<std::uint8_t, 3>{255, 0, 0} : std::array<std::uint8_t, 3>{0, 255, 0}) : (x < 32 ? std::array<std::uint8_t, 3>{0, 0, 255} : kWhite); });
    const TextureHandle textures = scene.painter.keep_textures({&four, 1});
    const Picture seen = scene.picture(scene.painter.keep_shape(floor(1)), kFromAbove, textures, 0, 0.8F);
    const auto strongest = [&](int x, int y) {
        const std::array<int, 3> c{at(seen, x, y, 0), at(seen, x, y, 1), at(seen, x, y, 2)};
        return *std::ranges::min_element(c) > 150 ? 3 : static_cast<int>(std::ranges::max_element(c) - c.begin());
    };
    const int left = kWidth / 2 - 60, right = kWidth / 2 + 60, up = kHeight / 2 - 60, down = kHeight / 2 + 60;
    CHECK(strongest(left, up) == 0 && strongest(right, up) == 1 && strongest(left, down) == 2 && strongest(right, down) == 3);
}

// Black and white points, so far away that hundreds fall on one point of the screen: a calm grey, as bright as a plain floor that throws
// back half of the light. Mixed as screen colours it would be much darker.
void test_far_away(Card& card) {
    Scene scene(card);
    const Image chess = image(256, 256, [](int x, int y) { return (x + y) % 2 == 0 ? kWhite : kBlack; });
    const TextureHandle textures = scene.painter.keep_textures({&chess, 1});
    const ShapeHandle shape = scene.painter.keep_shape(floor(40));
    const Picture worn = scene.picture(shape, kFromAbove, textures, 0, 2), plain = scene.picture(shape, kFromAbove, {}, 0, 2, kGrey);
    int most = 0;
    for (std::size_t i = 0; i < worn.size(); ++i) {
        most = std::max(most, std::abs(worn[i] - plain[i]));
    }
    std::println("black and white points from far away: {} of 255 beside plain grey at most, which is {} here", most, at(plain, kWidth / 2, kHeight / 2));
    CHECK(most <= 2);
}

// Stripes that run away from the eye over a long floor. A point of the screen covers little across them but much along them, so they can stay
// sharp far out; a smaller picture that is blurred the same both ways would mix them to grey.
void test_flat_angle(Card& card) {
    Scene scene(card);
    const Image stripes = image(64, 64, [](int x, int) { return x / 8 % 2 == 0 ? kWhite : kBlack; });
    const TextureHandle textures = scene.painter.keep_textures({&stripes, 1});
    const Camera camera = Camera::looking({0, 1, 0}, {0, 0.6, -10}, 60, kWidth, kHeight);
    const Picture seen = scene.picture(scene.painter.keep_shape(floor(100)), camera, textures, 0, 100);
    const auto contrast = [&](double metres) {
        const double down = (1.0 / metres - 0.04) / (1 + 0.04 / metres) / static_cast<double>(camera.half_height);  // where the floor is so far away
        const int y = static_cast<int>((1 + down) * kHeight / 2);
        int low = 255, high = 0;
        for (int x = kWidth / 2 - 60; x < kWidth / 2 + 60; ++x) {
            low = std::min(low, at(seen, x, y));
            high = std::max(high, at(seen, x, y));
        }
        return high - low;
    };
    std::println("stripes on a floor, dark to light: {} at 5 m, {} at 15 m, {} at 25 m", contrast(5), contrast(15), contrast(25));
    CHECK(contrast(5) > 150 && contrast(15) > 150 && contrast(25) > 100);
}

void test_layers(Card& card) {
    Scene scene(card);
    const auto one = [](std::array<std::uint8_t, 3> colour) { return image(32, 32, [=](int, int) { return colour; }); };
    const std::vector<Image> three{one({255, 0, 0}), one({0, 255, 0}), one({0, 0, 255})};
    const TextureHandle textures = scene.painter.keep_textures(three);
    const ShapeHandle shape = scene.painter.keep_shape(floor(30));
    for (std::uint32_t layer = 0; layer < 3; ++layer) {
        const Image alone = three[layer];
        const TextureHandle own = scene.painter.keep_textures({&alone, 1});
        CHECK(scene.picture(shape, kFromAbove, textures, layer, 2) == scene.picture(shape, kFromAbove, own, 0, 2));  // nothing of the others, however small
        scene.painter.forget_textures(own);
    }
    const Picture white = scene.picture(shape, kFromAbove, {}, 0, 2), first = scene.picture(shape, kFromAbove, textures, 0, 2);
    CHECK(white != first);
    // A mistake brings nothing down: a layer that is not there is the first, and textures that were given back are white.
    CHECK(scene.picture(shape, kFromAbove, textures, 7, 2) == first);
    scene.painter.forget_textures(textures);
    CHECK(scene.picture(shape, kFromAbove, textures, 0, 2) == white);
    const std::vector<Image> unlike{one(kWhite), image(16, 32, [](int, int) { return kWhite; })};
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(scene.painter.keep_textures(unlike)); }));
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(scene.painter.keep_textures({})); }));
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_where_it_lies(*card);
    test_far_away(*card);
    test_flat_angle(*card);
    test_layers(*card);
}
