// Surfaces in which a picture cuts holes, on the graphics card: what lies behind shows through the holes and nowhere else, both sides are seen and lit, the
// shadow has the holes too, and what is thin does not vanish with distance.
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 480, kHeight = 300;
using Picture = std::vector<std::uint8_t>;

int at(const Picture& picture, int x, int y, int channel) { return picture[static_cast<std::size_t>(3 * (y * kWidth + x) + channel)]; }

// Green bars from top to bottom, `wide` of every `each` points. Between them lies nothing, and that is black.
Image bars(int size, int wide, int each) {
    Image out{size, size, {}};
    for (int i = 0; i < size * size; ++i) {
        const bool bar = i % size % each < wide;
        out.rgba.insert(out.rgba.end(), {0, static_cast<std::uint8_t>(bar ? 230 : 0), 0, static_cast<std::uint8_t>(bar ? 255 : 0)});
    }
    return out;
}

// Upright, two metres each way, looks to the south.
Shape sheet() {
    Shape out;
    for (const auto& [x, y] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
        out.corners.push_back({.at = {x, y, 0}, .normal = {0, 0, 1}, .texture = {(x + 1) / 2, (1 - y) / 2}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

struct Stage {
    explicit Stage(Card& card) : painter(card, kWidth, kHeight, 1), upright(painter.keep_shape(sheet())), box(painter.keep_shape(rounded_box({1, 1, 1}, 0.01F, 8))) { painter.draw_shadows(ShadowQuality::normal); }
    // The sheet stands two metres above the ground, before a red light if `behind`.
    Picture take(const Camera& camera, TextureHandle picture, float holes, float size, bool behind) {
        const std::vector<ShapeThing> sheets{{sized(placement({{0, 2, 0}, {}}, camera.eye), {size, size, size}), {.holes = holes}}};
        std::vector<ShapeThing> boxes{{sized(placement({{0, -0.5, 0}, {}}, camera.eye), {40, 0.5F, 40}), {.red = 0.4F, .green = 0.4F, .blue = 0.4F}}};
        if (behind) {
            const double side = camera.eye.z > 0 ? -3 : 3;
            boxes.push_back({sized(placement({{0, 2, side}, {}}, camera.eye), {30, 30, 0.1F}), {.red = 0, .green = 0, .blue = 0, .shines = {0.6F, 0, 0}}});
        }
        const std::vector<ShapeGroup> groups{{.shape = box, .things = boxes}, {.shape = upright, .things = sheets, .textures = picture}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle upright, box;
};

void test_through_the_holes(Card& card) {
    Stage stage(card);
    const Image two = bars(64, 16, 32);  // two bars and two gaps
    const TextureHandle picture = stage.painter.keep_textures({&two, 1});
    for (const double side : {5.0, -5.0}) {
        const Camera camera = Camera::looking({0, 2, side}, {0, 2, 0}, 40, kWidth, kHeight);
        const Picture seen = stage.take(camera, picture, 0.5F, 1, true);
        int green = 0, red = 0, mixed = 0;
        for (int x = kWidth / 2 - 76; x < kWidth / 2 + 76; ++x) {
            const int r = at(seen, x, kHeight / 2, 0), g = at(seen, x, kHeight / 2, 1);
            ++(g > 2 * r ? green : r > 2 * g ? red : mixed);
        }
        std::println("from {}: {} points of the bars, {} of the light behind, {} of both", side > 0 ? "the front" : "the back", green, red, mixed);
        CHECK(green > 60 && red > 60 && mixed <= 8);
    }
    // As something whole it has no holes, and its back is not there.
    const Picture whole = stage.take(Camera::looking({0, 2, 5}, {0, 2, 0}, 40, kWidth, kHeight), picture, 0, 1, true);
    const Picture back = stage.take(Camera::looking({0, 2, -5}, {0, 2, 0}, 40, kWidth, kHeight), picture, 0, 1, true);
    int through = 0, there = 0;
    for (int x = kWidth / 2 - 70; x < kWidth / 2 + 70; ++x) {
        through += at(whole, x, kHeight / 2, 0) > 100 ? 1 : 0, there += at(back, x, kHeight / 2, 0) > 100 ? 0 : 1;
    }
    CHECK(through == 0 && there == 0);
}

void test_shadow(Card& card) {
    Stage stage(card);
    const Image two = bars(64, 16, 32);
    const TextureHandle picture = stage.painter.keep_textures({&two, 1});
    const Camera above = Camera::looking({0, 16, 9}, {0, 0, 0}, 50, kWidth, kHeight);
    const auto light = [&](float size, float holes) { return stage.take(above, picture, holes, size, false); };
    const Picture bare = light(0.001F, 0), whole = light(1.9F, 0), holed = light(1.9F, 0.5F);
    const auto darker = [&](const Picture& now) {  // on the ground: what is green is the sheet itself
        int out = 0;
        for (std::size_t i = 0; i < now.size(); i += 3) {
            out += now[i + 1] + 30 < bare[i + 1] && std::abs(now[i] - now[i + 1]) < 40 ? 1 : 0;
        }
        return out;
    };
    const int of_whole = darker(whole), of_holed = darker(holed);
    std::println("in the shadow of the whole sheet lie {} points, with holes in half of it {}", of_whole, of_holed);
    CHECK(of_whole > 500 && of_holed > of_whole * 3 / 10 && of_holed < of_whole * 7 / 10);
}

// Bars that are a quarter of the sheet, thinner than a point of the screen: they still hide about a quarter of what lies behind, whatever the distance.
void test_from_afar(Card& card) {
    Stage stage(card);
    const Image fine = bars(256, 2, 8);
    const TextureHandle picture = stage.painter.keep_textures({&fine, 1});
    for (const double away : {12.0, 25.0, 50.0}) {
        const Camera camera = Camera::looking({0, 2, away}, {0, 2, 0}, 30, kWidth, kHeight);
        const Picture seen = stage.take(camera, picture, 0.5F, 1, true);
        const int half = static_cast<int>(0.8 * kHeight / 2 / (away * std::tan(15 * 3.14159265 / 180)));
        double green = 0;
        for (int y = kHeight / 2 - half; y < kHeight / 2 + half; ++y) {
            for (int x = kWidth / 2 - half; x < kWidth / 2 + half; ++x) {
                green += at(seen, x, y, 1) > 25 ? 1.0 / (4.0 * half * half) : 0;
            }
        }
        std::println("{} m away, {} points wide: bars are seen in {:.0f} of 100 points", away, 2 * half, 100 * green);
        CHECK(green > 0.2 && green < 0.3);
    }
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
    test_through_the_holes(*card);
    test_shadow(*card);
    test_from_afar(*card);
}
