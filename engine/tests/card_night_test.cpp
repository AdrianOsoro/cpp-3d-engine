// Lamps at night, when there is no sun to measure them by: in what is varnished, in what mirrors, and in the picture of the surroundings they are as bright as
// what is known exactly.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/surface.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 320;
constexpr float kExposure = 20;

Daylight night() {
    Daylight day = afternoon();
    day.sun_light = {1e-5F, 1e-5F, 1e-5F};
    day.glowing = 1;
    std::ranges::fill(day.sky_light, Vec3{});
    std::ranges::fill(day.sky, std::array<float, 4>{});
    day.haze_metres = 1e9F;
    day.exposure = kExposure;
    return day;
}

float to_light(std::uint8_t shown) {
    const float s = static_cast<float>(shown) / 255;
    return (s <= 0.04045F ? s / 12.92F : std::pow((s + 0.055F) / 1.055F, 2.4F)) / kExposure;
}
float shown(float light) {
    const float l = std::min(light * kExposure, 1.0F);
    return 255 * (l <= 0.0031308F ? l * 12.92F : 1.055F * std::pow(l, 1 / 2.4F) - 0.055F);
}

struct Stage {
    explicit Stage(Card& card) : painter(card, kWidth, kHeight, 1), box(painter.keep_shape(rounded_box({1, 1, 1}, 0.0001F, 8))), round(painter.keep_shape(ball(64))) {
        painter.draw_film(false);
        painter.draw_clouds(false, Clouds::at_once);
        painter.use_daylight(night());
    }
    // Light in the middle of a square of pixels.
    float light_at(int x, int y, int half = 2) {
        const std::vector<std::uint8_t> picture = painter.rgb();
        float sum = 0;
        for (int i = y - half; i <= y + half; ++i) {
            for (int k = x - half; k <= x + half; ++k) {
                sum += to_light(picture[static_cast<std::size_t>(i * kWidth + k) * 3 + 1]);
            }
        }
        return sum / static_cast<float>((2 * half + 1) * (2 * half + 1));
    }
    CardPainter painter;
    ShapeHandle box, round;
};

struct Pixel {
    int x = 0, y = 0;
};
Pixel seen_at(const Camera& camera, Place at) {
    const Vec3 way = at - camera.eye;
    const float deep = dot(way, camera.forward);
    return {static_cast<int>((0.5F + 0.5F * dot(way, camera.right) / deep / camera.half_width) * kWidth), static_cast<int>((0.5F - 0.5F * dot(way, camera.up) / deep / camera.half_height) * kHeight)};
}

// A ball that glows hangs over a floor. In the floor it is as bright as it is itself, times what the floor mirrors at that angle.
void test_in_a_mirror(Card& card) {
    Stage stage(card);
    stage.painter.smooth_over_time(true), stage.painter.draw_occlusion(true), stage.painter.draw_mirrors(true);
    stage.painter.draw_shadows(ShadowQuality::off);
    constexpr float kGlows = 0.9F / kExposure;
    for (const bool varnish : {true, false}) {
        for (const double high : {0.7, 1.6, 3.0}) {  // of the eye
            const Camera camera = Camera::looking({0, high, 5}, {0, 0.3, 0}, 60, kWidth, kHeight);
            const std::array<ShapeThing, 1> floor{{{.at = sized(placement({{0, -0.05, 0}, {}}, camera.eye), {30, 0.05F, 30}),
                                                    .surface = varnish ? Surface{.red = 0, .green = 0, .blue = 0, .rough = 1, .varnish = 1, .varnish_rough = 0.02F} : Surface{.red = 0.9F, .green = 0.9F, .blue = 0.9F, .rough = 0.25F, .metal = 1}}}};
            const std::array<ShapeThing, 1> lamp{{{.at = sized(placement({{0, 1, 0}, {}}, camera.eye), {0.6F, 0.6F, 0.6F}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {kGlows, kGlows, kGlows}}}}};
            const std::array<ShapeGroup, 2> groups{{{.shape = stage.box, .things = floor}, {.shape = stage.round, .things = lamp}}};
            stage.painter.forget_pictures();
            for (int i = 0; i < 60; ++i) {
                stage.painter.place_shapes(groups);
                stage.painter.draw(camera, {});
            }
            const Pixel itself = seen_at(camera, {0, 1, 0}), image = seen_at(camera, {0, -1, 0});
            const Vec3 look = unit(Place{0, -1, 0} - camera.eye);
            const float once = varnish ? back_from_around({.red = 0, .green = 0, .blue = 0, .rough = 0.02F}, -look.y).mirrored.x : back_from_around({.red = 0.9F, .green = 0.9F, .blue = 0.9F, .rough = 0.25F, .metal = 1}, -look.y).mirrored.x;
            const float direct = stage.light_at(itself.x, itself.y), mirrored = stage.light_at(image.x, image.y);
            std::println("a lamp at night in {}, seen from {:.1f} m high: {:.4f} of it is mirrored; it should be {:.4f}", varnish ? "varnish" : "rough metal", high, mirrored / direct, once);
            CHECK(std::abs(direct / kGlows - 1) < 0.02F);
            // What is rough mixes in some of the dark round the ball.
            CHECK(mirrored / direct > (varnish ? 0.97F : 0.93F) * once && mirrored / direct < 1.03F * once);
        }
    }
}

// The bright spot of a lamp on varnish over black, along a line through it. The same with a shadow thrown by nothing.
void test_on_varnish(Card& card) {
    Stage stage(card);
    stage.painter.smooth_over_time(false);
    const Camera camera = Camera::looking({0, 2, 3}, {0, 0, 0}, 50, kWidth, kHeight);
    for (const bool shadows : {false, true}) {
        stage.painter.draw_shadows(shadows ? ShadowQuality::normal : ShadowQuality::off);
        for (const float rough : {0.1F, 0.25F, 0.5F}) {
            const Surface car{.red = 0.1F, .green = 0.1F, .blue = 0.1F, .rough = 1, .varnish = 1, .varnish_rough = rough};
            const std::array<ShapeThing, 1> floor{{{.at = sized(placement({{0, -0.05, 0}, {}}, camera.eye), {5, 0.05F, 5}), .surface = car}}};
            const std::array<ShapeGroup, 1> groups{{{.shape = stage.box, .things = floor}}};
            const Lamp lamp{.at = {0, 2, -3}, .light = {0.3F, 0.3F, 0.3F}, .reach = 20, .shadows = shadows};
            stage.painter.place_shapes(groups);
            stage.painter.place_lamps({&lamp, 1});
            stage.painter.draw(camera, {});
            float off = 0, most = 0, paint = 0;
            for (int x = 20; x < kWidth - 20; x += 10) {
                for (const int y : {kHeight / 2 - 40, kHeight / 2, kHeight / 2 + 30}) {
                    const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) / kHeight * 2) * camera.half_height;
                    const Vec3 way = camera.forward + camera.right * right + camera.up * up, from_eye = way * (static_cast<float>(-camera.eye.y) / way.y);
                    if (const Vec3 at = from_eye + Vec3{0, 2, 3}; std::abs(at.x) > 4.9F || std::abs(at.z) > 4.9F) {
                        continue;
                    }
                    const Vec3 kUp{0, 1, 0};
                    const float across = -unit(from_eye).y;
                    const Material below{.red = 0.1F, .green = 0.1F, .blue = 0.1F, .rough = 1}, clear{.red = 0, .green = 0, .blue = 0, .rough = rough};
                    const float under = lit_by(lamp, lamp.at - camera.eye, below, kUp, from_eye).x * (1 - back_from_around(clear, across).mirrored.x), over = lit_by(lamp, lamp.at - camera.eye, clear, kUp, from_eye).x;
                    off = std::max(off, std::abs(shown(stage.light_at(x, y, 0)) - shown(under + over)));
                    most = std::max(most, shown(under + over)), paint = std::max(paint, shown(under));
                }
            }
            std::println("a lamp {} shadows on varnish of roughness {}: off by {:.1f} of 255 from the processor's sums; the spot is {:.0f} bright, and the paint alone {:.0f}", shadows ? "with" : "without", rough, off, most, paint);
            CHECK(off < 2 && most > paint + 10);
        }
    }
    stage.painter.place_lamps({});
}

// A wall behind the eye with a lamp before it: in a mirror it is as bright as when one turns round, with more lamps in the room than the surroundings can take.
void test_around(Card& card) {
    Stage stage(card);
    stage.painter.smooth_over_time(false);
    stage.painter.draw_shadows(ShadowQuality::off);
    constexpr Place kLow{-6, -4, -5}, kHigh{6, 4, 7};
    std::vector<Lamp> lamps{{.at = {0.5, 0.3, 5.5}, .light = {0.05F, 0.05F, 0.05F}, .reach = 8}};
    for (int i = 0; i < 40; ++i) {  // far outside
        lamps.push_back({.at = {200.0 + i, 0, 0}, .light = {1, 1, 1}, .reach = 5});
    }
    std::ranges::rotate(lamps, lamps.begin() + 20);
    const auto look = [&](const Camera& camera, Place wall) {
        const auto at = [&](Place middle, Vec3 half) { return sized(placement({middle, {}}, camera.eye), half); };
        const std::array<ShapeThing, 1> mirror{{{at({0, 0, -4.05}, {5, 3.5F, 0.05F}), {.red = 1, .green = 1, .blue = 1, .rough = 0.02F, .metal = 1}}}};
        const std::array<ShapeThing, 1> back{{{at({0, 0, 7.05}, {6, 4, 0.05F}), {.red = 0.8F, .green = 0.8F, .blue = 0.8F}}}};
        const std::array<ShapeGroup, 2> groups{{{.shape = stage.box, .things = mirror}, {.shape = stage.box, .things = back, .surrounds = true}}};
        stage.painter.mirror_around({}), stage.painter.mirror_around(MirrorBox{.from = {0.3, 0.2, 1}, .low = kLow, .high = kHigh});
        stage.painter.place_shapes(groups);
        stage.painter.place_lamps(lamps);
        stage.painter.draw(camera, {});
        const Pixel pixel = seen_at(camera, wall);
        return stage.light_at(pixel.x, pixel.y);
    };
    for (const Place on_wall : {Place{0.5, 0.3, 7}, {-1, 1, 7}, {2, -0.5, 7}}) {
        const float direct = look(Camera::looking({0, 0, 3}, {0, 0, 7}, 80, kWidth, kHeight), on_wall), mirrored = look(Camera::looking({0, 0, 3}, {0, 0, -4}, 80, kWidth, kHeight), {on_wall.x, on_wall.y, -8 - on_wall.z});
        std::println("a wall in the light of a lamp: {:.4f} by itself, {:.4f} in a mirror", direct, mirrored);
        CHECK(direct > 0.001F && std::abs(mirrored / direct - 1) < 0.05F);
    }
    stage.painter.place_lamps({});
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
    test_on_varnish(*card);
    test_around(*card);
    test_in_a_mirror(*card);
}
