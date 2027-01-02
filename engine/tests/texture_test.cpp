// The smaller pictures that are made from a texture: mixed as light, each old point with its fair share, and nothing lost on the way.
#include "engine/view/texture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

Image filled(int width, int height, std::vector<std::uint8_t> rgba) {
    Image out{width, height, {}};
    while (out.rgba.size() < static_cast<std::size_t>(4 * width * height)) {
        out.rgba.insert(out.rgba.end(), rgba.begin(), rgba.end());
    }
    return out;
}

void test_screen_and_light() {
    for (int i = 0; i < 256; ++i) {
        CHECK(screen_of(light_of(static_cast<std::uint8_t>(i))) == i);
    }
    CHECK(light_of(0) == 0 && std::abs(light_of(255) - 1) < 1e-6F && std::abs(light_of(188) - 0.5F) < 0.004F);
    CHECK(screen_of(-1) == 0 && screen_of(7) == 255);
    for (int i = 0; i <= 1000000; ++i) {  // it is looked up in a table; this is what it stands for
        const float light = static_cast<float>(i) / 1e6F;
        const float screen = light <= 0.0031308F ? light * 12.92F : 1.055F * std::pow(light, 1 / 2.4F) - 0.055F;
        CHECK(screen_of(light) == std::lround(screen * 255));
    }
}

void test_sizes() {
    const auto sizes = [](int width, int height) {
        std::vector<std::pair<int, int>> out;
        for (const Image& level : with_smaller_ones(filled(width, height, {9, 90, 200, 255}))) {
            must_fit(level);
            CHECK(level.rgba == filled(level.width, level.height, {9, 90, 200, 255}).rgba);  // one colour stays that colour
            out.emplace_back(level.width, level.height);
        }
        return out;
    };
    using Sizes = std::vector<std::pair<int, int>>;
    CHECK((sizes(8, 8) == Sizes{{8, 8}, {4, 4}, {2, 2}, {1, 1}}));
    CHECK((sizes(12, 3) == Sizes{{12, 3}, {6, 1}, {3, 1}, {1, 1}}));  // as the graphics card counts them
    CHECK((sizes(1, 1) == Sizes{{1, 1}}));
}

void test_mixed_as_light() {
    const std::vector<Image> chess = with_smaller_ones({2, 2, {0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255}});
    CHECK(chess.size() == 2 && chess[1].rgba == (std::vector<std::uint8_t>{188, 188, 188, 255}));
    // Three points become one: each counts a third.
    const std::vector<Image> three = with_smaller_ones({3, 1, {255, 0, 0, 0, 0, 255, 0, 255, 0, 0, 255, 255}});
    const std::uint8_t third = screen_of(1.0F / 3);
    CHECK(three.size() == 2 && three[1].rgba == (std::vector<std::uint8_t>{third, third, third, 170}));
    // Five become two: the one in the middle is shared.
    const std::vector<Image> five = with_smaller_ones({5, 1, {0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255}});
    const std::uint8_t shared = screen_of(0.5F / 2.5F);
    CHECK(five[1].width == 2 && five[1].rgba[0] == shared && five[1].rgba[4] == shared);
}

// Whatever its size, the single point at the end holds the light of the whole picture.
void test_nothing_lost() {
    Dice dice;
    int worst = 0;
    for (int round = 0; round < 60; ++round) {
        const int width = 1 + static_cast<int>(dice.next(70)), height = 1 + static_cast<int>(dice.next(70));
        Image image{width, height, {}};
        double sum = 0;
        for (int i = 0; i < width * height; ++i) {
            const auto c = static_cast<std::uint8_t>(dice.next(256));
            image.rgba.insert(image.rgba.end(), {c, c, c, 255});
            sum += static_cast<double>(light_of(c));
        }
        const std::vector<Image> all = with_smaller_ones(image);
        CHECK(all.back().width == 1 && all.back().height == 1 && all[0].rgba == image.rgba);
        worst = std::max(worst, std::abs(all.back().rgba[0] - screen_of(static_cast<float>(sum / (width * height)))));
    }
    std::println("60 pictures of any size: the last point is off by {} of 255 at most", worst);
    CHECK(worst <= 1);
}

void test_mean() {  // black and white side by side are half the light, not half the number
    const std::array<float, 3> mean = mean_light({2, 1, {255, 0, 128, 255, 0, 0, 128, 255}});
    CHECK(std::abs(mean[0] - 0.5F) < 1e-5F && mean[1] == 0 && std::abs(mean[2] - light_of(128)) < 1e-5F);
}

void test_refused() {
    CHECK(throws<std::invalid_argument>([] { static_cast<void>(with_smaller_ones({})); }));
    CHECK(throws<std::invalid_argument>([] { static_cast<void>(with_smaller_ones({2, 2, std::vector<std::uint8_t>(15)})); }));
    CHECK(throws<std::invalid_argument>([] { must_fit(Image{-4, -4, std::vector<std::uint8_t>(64)}); }));
    CHECK(throws<std::invalid_argument>([] { must_fit(Image{kMostTextureEdge + 1, 1, std::vector<std::uint8_t>(4 * (kMostTextureEdge + 1))}); }));
}

}  // namespace

int main() {
    test_mean();
    test_screen_and_light();
    test_sizes();
    test_mixed_as_light();
    test_nothing_lost();
    test_refused();
    std::println("textures: all good");
}
