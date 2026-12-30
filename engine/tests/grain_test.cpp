// The worked out grain of asphalt: half the light on average, no seam where it begins again, and the same on every computer.
#include "engine/view/grain.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

int grey(const Image& image, int x, int y) { return image.rgba[4 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x))]; }

void test_half_the_light() {
    for (const Grain& grain : {Grain{.edge = 256, .stones = 64}, Grain{.edge = 200, .stones = 30, .uneven = 0.35F, .gaps = 0.4F, .spots = 0.2F, .seed = 9}}) {
        const Image image = make_grain(grain);
        must_fit(image);
        double sum = 0;
        int darkest = 255, brightest = 0;
        for (std::size_t i = 0; i < image.rgba.size(); i += 4) {
            CHECK(image.rgba[i] == image.rgba[i + 1] && image.rgba[i] == image.rgba[i + 2] && image.rgba[i + 3] == 255);
            sum += static_cast<double>(light_of(image.rgba[i]));
            darkest = std::min<int>(darkest, image.rgba[i]);
            brightest = std::max<int>(brightest, image.rgba[i]);
        }
        CHECK(std::abs(sum / (image.width * image.height) - 0.5) < 0.003);
        CHECK(darkest < 160 && brightest > 200 && brightest < 255);  // stones can be seen, and none is cut off at white
        const Image last = with_smaller_ones(image).back();
        CHECK(std::abs(last.rgba[0] - 188) <= 1);  // from far away it changes nothing
    }
}

// From the last row to the first it changes no more than between two rows inside.
void test_no_seam() {
    const Image image = make_grain({.edge = 256, .stones = 32});
    const auto change = [&](int a, int b, bool rows) {
        double sum = 0;
        for (int i = 0; i < image.width; ++i) {
            sum += std::abs(rows ? grey(image, i, a) - grey(image, i, b) : grey(image, a, i) - grey(image, b, i));
        }
        return sum / image.width;
    };
    for (const bool rows : {true, false}) {
        double inside = 0;
        for (int i = 0; i + 1 < image.width; ++i) {
            inside += change(i, i + 1, rows) / (image.width - 1);
        }
        CHECK(change(image.width - 1, 0, rows) < 1.5 * inside);
        CHECK(change(image.width / 2 + 7, 0, rows) > 1.5 * inside);  // or that would say nothing
    }
}

void test_same_numbers() {
    const Grain grain{.edge = 128, .stones = 32};
    Grain other = grain;
    other.seed = 2;
    CHECK(make_grain(grain).rgba == make_grain(grain).rgba && make_grain(grain).rgba != make_grain(other).rgba);
    for (const Grain& wrong : {Grain{.edge = 128, .stones = 0}, Grain{.edge = 16, .stones = 17}, Grain{.edge = kMostTextureEdge + 1, .stones = 8}, Grain{.edge = -4, .stones = -5}}) {
        CHECK(throws<std::invalid_argument>([&] { make_grain(wrong); }));
    }
}

}  // namespace

int main() {
    test_half_the_light();
    test_no_seam();
    test_same_numbers();
}
