// Made coverings: they go on without a seam where they begin again, are the same every time, and as patterns leave a material its colour.
#include "engine/view/coverings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

using Made = std::pair<std::string_view, Covering (*)()>;
constexpr std::array<Made, 11> kAll{{{"tiles", make_tiles}, {"bricks", make_bricks}, {"planks", make_planks}, {"timber", make_timber}, {"stones", make_stones}, {"cut stone", make_cut_stone}, {"roof tiles", make_roof_tiles}, {"concrete", make_concrete}, {"plaster", make_plaster}, {"plain", make_plain}, {"level", make_level}}};

// How much neighbours differ on average, between the columns (or rows) `a` and `b`.
double step(const Image& image, int a, int b, bool columns) {
    double sum = 0;
    const int along = columns ? image.height : image.width;
    for (int i = 0; i < along; ++i) {
        const auto at = [&](int n) { return image.rgba[static_cast<std::size_t>(4 * (columns ? i * image.width + n : n * image.width + i))]; };
        sum += std::abs(at(a) - at(b));
    }
    return sum / along;
}

void test_seams_and_repeats() {
    for (const auto& [name, make] : kAll) {
        const Covering one = make();
        const Image& image = one.image;
        CHECK(image.width == image.height && one.relief.width == image.width && one.relief.points.size() == image.rgba.size());
        const Covering again = make();
        CHECK(again.image.rgba == image.rgba && again.relief.points == one.relief.points);
        // Over the edge nothing jumps more than somewhere inside, where joints are.
        for (const bool columns : {true, false}) {
            double most = 0;
            for (int i = 1; i < image.width; ++i) {
                most = std::max(most, step(image, i - 1, i, columns));
            }
            CHECK(step(image, image.width - 1, 0, columns) <= most + 1e-9);
        }
    }
}

void test_keeps_the_colour() {
    for (const auto& [name, make] : kAll) {
        Patterns made;
        add_as_pattern(made, make());
        const Image& image = made.images.at(0);
        CHECK(made.reliefs.size() == 1 && made.reliefs[0].points.size() == image.rgba.size());
        std::array<double, 3> sum{};
        for (std::size_t i = 0; i < image.rgba.size(); ++i) {
            if (i % 4 != 3) {
                sum[i % 4] += static_cast<double>(light_of(image.rgba[i]));
            }
        }
        const double points = static_cast<double>(image.rgba.size() / 4);
        std::println("{}: {:.3f} {:.3f} {:.3f} of the light", name, sum[0] / points, sum[1] / points, sum[2] / points);
        for (const double one : sum) {
            CHECK(std::abs(one / points - 0.5) < 0.01);
        }
    }
}

void test_refused() {
    Patterns made;
    Covering wrong = make_level();
    wrong.relief = Relief{1, 1, {128, 128, 0, 255}};
    CHECK(throws<std::invalid_argument>([&] { add_as_pattern(made, wrong); }));
    CHECK(throws<std::invalid_argument>([&] { add_level(made, Image{2, 2, {1, 2, 3}}); }));
    CHECK(made.images.empty() && made.reliefs.empty());
    add_level(made, Image{1, 1, {188, 188, 188, 255}});
    CHECK(made.images.size() == 1 && made.reliefs.at(0).points == std::vector<std::uint8_t>({128, 128, 0, 255}));
}

}  // namespace

int main() {
    test_seams_and_repeats();
    test_keeps_the_colour();
    test_refused();
}
