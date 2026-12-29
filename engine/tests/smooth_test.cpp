// Edges smoothed over time: each picture is shifted by another part of a pixel and mixed with those before. The measure is a picture with
// 16 pixels for each one, mixed as the eye would. Samples are no measure, since they do nothing for the holes in leaves.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/voxel/mesh.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
using Picture = std::vector<std::uint8_t>;

enum : CellId { nothing, stone, brick, leaves, bar, glass, kinds };

const std::vector<Material> kMaterials{{}, {0.35F, 0.35F, 0.33F}, {0.45F, 0.16F, 0.1F}, {0.06F, 0.25F, 0.04F}, {0.02F, 0.02F, 0.03F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.8F, 0.6F, 0.05F}};

std::vector<Look> looks() {
    std::vector<Look> all(kinds);
    for (std::size_t id = 0; id < all.size(); ++id) {
        all[id].material.fill(static_cast<std::uint16_t>(id));
    }
    all[nothing].empty = true;
    all[leaves].layer = Layer::cut_out;
    all[glass].layer = Layer::see_through;
    all[bar].boxes = {{{7, 0, 7}, {9, 16, 9}}, {{0, 12, 7}, {16, 13, 9}}};  // an upright bar of an eighth of a block and a thinner rail
    return all;
}

constexpr Place kFar{204800, 0, -102400};  // from the middle of the world, where floats would shake
Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

// A floor, a wall with a pane, a tree and a fence, all in one section, and more floor round it.
Mesh street() {
    const auto cells = std::make_unique<Cells>();
    for (int i = 0; i < static_cast<int>(kSectionCells); ++i) {
        const Int3 p{i % 32, i / 1024, i / 32 % 32};
        CellId id = p.y == 1 ? stone : nothing;
        if (p.z == 6 && p.y > 1 && p.y < 12) {
            id = p.x > 20 && p.x < 25 && p.y > 4 && p.y < 9 ? glass : brick;
        } else if (std::hypot(p.x - 7, p.y - 9, p.z - 13) < 3.5) {
            id = leaves;
        } else if (p.x == 7 && p.z == 13 && p.y > 1 && p.y < 7) {
            id = brick;
        } else if (p.z == 12 && p.y == 2 && p.x > 11) {
            id = bar;
        }
        (*cells)[cell_index(p.x, p.y, p.z)] = id;
    }
    return std::make_unique<Mesher>()->build(LookTable(looks()), *cells, {});
}
Mesh floor() {
    const auto cells = std::make_unique<Cells>();
    for (int i = 0; i < 1024; ++i) {
        (*cells)[cell_index(i % 32, 1, i / 32)] = stone;
    }
    return std::make_unique<Mesher>()->build(LookTable(looks()), *cells, {});
}

struct Scene {
    Scene(Card& card, int wide, int high, int samples) : painter(card, wide, high, samples) {
        painter.use_materials(kMaterials);
        items.push_back({painter.keep(street()), at(0, 0, 0)});
        const MeshHandle more = painter.keep(floor());
        for (int i = 0; i < 25; ++i) {
            if (i != 12) {
                items.push_back({more, at((i % 5 - 2) * 32.0, 0, (i / 5 - 2) * 32.0)});
            }
        }
    }
    Picture after(const Camera& camera, int pictures = 1) {
        for (int i = 0; i < pictures; ++i) {
            painter.draw(camera, items);
        }
        return painter.rgb();
    }
    CardPainter painter;
    std::vector<DrawItem> items;
};

Camera looking(Place from, Place to) { return Camera::looking(from, to, 75, kWidth, kHeight); }
const Camera kStreet = looking(at(15, 4, 24), at(13, 5, 6));

double apart(const Picture& a, const Picture& b) {
    CHECK(a.size() == b.size());
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}

constexpr int kTimes = 4;
Picture made_small(const Picture& large) {
    std::vector<int> sums(static_cast<std::size_t>(kWidth) * kHeight * 3);
    for (std::size_t y = 0; y < std::size_t{kHeight} * kTimes; ++y) {
        for (std::size_t x = 0; x < std::size_t{kWidth} * kTimes * 3; ++x) {
            sums[y / kTimes * kWidth * 3 + x / 3 / kTimes * 3 + x % 3] += large[y * kWidth * kTimes * 3 + x];
        }
    }
    Picture out;
    std::ranges::transform(sums, std::back_inserter(out), [](int sum) { return static_cast<std::uint8_t>(sum / (kTimes * kTimes)); });
    return out;
}

// Everything in the scene is shifted, and by just as much: a picture shifted by whole pixels is the old one, moved.
void test_shifted(Card& card) {
    Scene scene(card, kWidth, kHeight, 1);
    scene.painter.draw_clouds(true);
    DebugLines lines;
    lines.line(at(4, 3, 14), at(26, 9, 9), {255, 0, 0});
    lines.line(at(4, 9, 14), at(26, 3, 2), {0, 255, 0}, true);
    scene.painter.show_lines(lines);
    scene.painter.show_edges(BoxEdges{at(15, 2, 14), at(16, 3, 15)});
    const Vec3 to_sun = kAfternoonSun;
    const Place eye = at(15, 4, 24);
    const Camera sun = looking(eye, {eye.x + static_cast<double>(to_sun.x), eye.y + static_cast<double>(to_sun.y), eye.z + static_cast<double>(to_sun.z)});
    for (const Camera& camera : {kStreet, sun}) {
        scene.painter.shift_scene(0, 0);
        const Picture straight = scene.after(camera);
        for (const auto [right, down] : {std::array{3, 0}, std::array{0, 2}, std::array{-1, -4}}) {
            scene.painter.shift_scene(static_cast<float>(right), static_cast<float>(down));
            const Picture shifted = scene.after(camera);
            int wrong = 0, moved = 0;
            for (int y = 5; y < kHeight - 5; ++y) {
                for (int x = 5; x < kWidth - 5; ++x) {
                    const auto pixel = [&](const Picture& picture, int px, int py) { return &picture[static_cast<std::size_t>(3 * (py * kWidth + px))]; };
                    const auto differ = [](const std::uint8_t* a, const std::uint8_t* b) { return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])}) > 3; };
                    wrong += differ(pixel(shifted, x + right, y + down), pixel(straight, x, y)) ? 1 : 0;
                    moved += differ(pixel(shifted, x, y), pixel(straight, x, y)) ? 1 : 0;
                }
            }
            std::println("shifted by {} and {} pixels: {} pixels are not where they belong, {} have changed", right, down, wrong, moved);
            CHECK(moved > 500);
            CHECK(wrong < 20);  // edges that run just through the middle of a pixel
        }
    }
}

// So sixteen pictures, each shifted by another part of a pixel, make one with 16 pixels for each.
void test_mean_of_shifted(Card& card, const std::filesystem::path& folder) {
    Scene scene(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4), large(card, kWidth * kTimes, kHeight * kTimes, 1);
    const Picture wanted = made_small(large.after(kStreet)), rough = scene.after(kStreet);
    std::vector<int> sums(wanted.size());
    for (int i = 0; i < kTimes * kTimes; ++i) {
        scene.painter.shift_scene((static_cast<float>(i % kTimes) + 0.5F) / kTimes - 0.5F, (static_cast<float>(i / kTimes) + 0.5F) / kTimes - 0.5F);
        std::ranges::transform(sums, scene.after(kStreet), sums.begin(), std::plus());
    }
    Picture mean;
    std::ranges::transform(sums, std::back_inserter(mean), [](int sum) { return static_cast<std::uint8_t>(sum / (kTimes * kTimes)); });
    write_png(folder / "smooth_test_mean.png", kWidth, kHeight, mean);
    write_png(folder / "smooth_test_wanted.png", kWidth, kHeight, wanted);
    const double one = apart(rough, wanted), of_four = apart(four.after(kStreet), wanted), of_mean = apart(mean, wanted);
    std::println("from 16 pixels for each: 1 sample {:.2f} of 255, 4 samples {:.2f}, the mean of 16 shifted pictures {:.2f}", one, of_four, of_mean);
    CHECK(of_mean < 0.6 && of_mean < of_four / 2);  // finish.frag's grain, which is the same in all sixteen, is 0.25 of it
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    const std::filesystem::path folder = std::filesystem::current_path();
    test_shifted(*card);
    test_mean_of_shifted(*card, folder);
}
