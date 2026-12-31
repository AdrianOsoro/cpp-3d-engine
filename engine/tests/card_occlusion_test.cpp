// Occlusion, worked out from the depths of a picture, against what is known exactly: a ball that lies on a floor hides r^2 h / (d^2 + h^2)^1.5 of
// what lights the floor at the distance d from the point where it lies (r: its radius, h: how high its middle is).
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/tone.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 640, kHeight = 400;
constexpr float kRadius = 0.5F, kGrey = 0.4F;
using Picture = std::vector<std::uint8_t>;

Shape floor_of(float wide) {
    Shape out;
    for (const Vec3 at : {Vec3{-wide, 0, wide}, Vec3{wide, 0, wide}, Vec3{wide, 0, -wide}, Vec3{-wide, 0, -wide}}) {
        out.corners.push_back({.at = at, .normal = {0, 1, 0}, .along = {1, 0, 0, 1}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

// Light that comes evenly from everywhere, or from the sun alone.
Daylight light(bool around, bool sun) {
    Daylight day = afternoon();
    if (!sun) {
        day.sun_light = {};
    }
    for (Vec3& sky : day.sky_light) {
        sky = around ? Vec3{0.5F, 0.5F, 0.5F} : Vec3{};
    }
    for (std::array<float, 4>& sky : day.sky) {
        sky = around ? std::array<float, 4>{0.5F, 0.5F, 0.5F, 0} : std::array<float, 4>{};
    }
    day.haze_metres = 1e9F;
    day.exposure = 1;
    return day;
}

struct Scene {
    explicit Scene(Card& card) : painter(card, kWidth, kHeight, 1), flat(painter.keep_shape(floor_of(30))), round(painter.keep_shape(ball(64))) {
        painter.smooth_over_time(true);
        painter.draw_shadows(ShadowQuality::off);
    }
    Picture look(const Camera& camera, bool with_ball, bool occluded, int pictures = 100) {
        painter.draw_occlusion(occluded);
        const Surface grey{.red = kGrey, .green = kGrey, .blue = kGrey};
        floor_thing = {{{.at = placement(Transform{{}, {}}, camera.eye), .surface = grey}}};
        ball_thing = {{{.at = sized(placement(Transform{{0, static_cast<double>(kRadius), 0}, {}}, camera.eye), {kRadius, kRadius, kRadius}), .surface = grey}}};
        groups = {{{.shape = flat, .things = floor_thing}, {.shape = round, .things = ball_thing}}};
        painter.place_shapes(std::span(groups).first(with_ball ? 2 : 1));
        if (pictures > 10) {
            painter.forget_pictures();  // so that every series begins with the same shift of its pixels
        }
        for (int i = 0; i < pictures; ++i) {
            painter.draw(camera, {});
        }
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle flat, round;
    std::array<ShapeThing, 1> floor_thing, ball_thing;
    std::array<ShapeGroup, 2> groups;
};

int most_apart(const Picture& a, const Picture& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}

double lit(const Picture& picture, const Camera& camera, Vec3 at) {  // the mean of nine pixels
    const float ahead = dot(at, camera.forward);
    const int x = static_cast<int>((dot(at, camera.right) / (ahead * camera.half_width) + 1) / 2 * kWidth), y = static_cast<int>((1 - dot(at, camera.up) / (ahead * camera.half_height)) / 2 * kHeight);
    double sum = 0;
    for (int k = 0; k < 9; ++k) {
        const std::size_t pixel = 3 * static_cast<std::size_t>((y + k / 3 - 1) * kWidth + x + k % 3 - 1);
        const auto shown = [&](std::size_t part) { return static_cast<float>(picture.at(pixel + part)) / 255; };
        sum += static_cast<double>(to_light({shown(0), shown(1), shown(2)}, 1).y);
    }
    return sum / 9;
}
// As with_light_thrown_back() in thrown_back.glsl, for grey.
double thrown_back(double open) {
    const double a = 2.0404 * 0.4 - 0.3324, b = -4.7951 * 0.4 + 0.6417, c = 2.7552 * 0.4 + 0.6903;
    return std::clamp(((open * a + b) * open + c) * open, open, 1.0);
}

void test_ball(Card& card) {
    Scene scene(card);
    scene.painter.use_daylight(light(true, false));
    double worst = 0;
    for (const Place eye : {Place{0, 3.5, 3.5}, {1.5, 4.5, 2.5}}) {
        const Camera camera = Camera::looking(eye, {0, 0.2, 0}, 50, kWidth, kHeight);
        const Picture without = scene.look(camera, true, false), with = scene.look(camera, true, true);
        for (const float far : {0.45F, 0.6F, 0.8F, 1.0F, 1.3F}) {
            double least = 9, most = 0, sum = 0;
            const float h = kRadius;
            const double exact = thrown_back(1 - static_cast<double>(kRadius * kRadius * h / std::pow(far * far + h * h, 1.5F)));
            for (int k = 0; k < 7; ++k) {  // round the ball, where the eye sees the floor
                const float turn = std::atan2(static_cast<float>(eye.x), static_cast<float>(eye.z)) + (static_cast<float>(k) - 3) * 0.4F;
                const Vec3 at = Place{static_cast<double>(far * std::sin(turn)), 0, static_cast<double>(far * std::cos(turn))} - eye;
                const double left = lit(with, camera, at) / lit(without, camera, at);
                least = std::min(least, left);
                most = std::max(most, left);
                sum += left / 7;
            }
            std::println("{:.2f} m from the ball: {:.3f} of the light is left ({:.3f} to {:.3f}), exactly it would be {:.3f}", far, sum, least, most, exact);
            worst = std::max({worst, std::abs(least - exact), std::abs(most - exact)});
        }
    }
    CHECK(worst < 0.06);
}

void test_floor_alone(Card& card) {
    Scene scene(card);
    scene.painter.use_daylight(light(true, false));
    for (const double high : {0.3, 1.7, 12.0}) {  // from a flat look to a steep one
        const Camera camera = Camera::looking({0, high, 4}, {0, 0, 0}, 60, kWidth, kHeight);
        const Picture without = scene.look(camera, false, false), with = scene.look(camera, false, true);
        const int most = most_apart(with, without);
        std::println("a floor alone from {} m: at most {} of 255 darker", high, most);
        CHECK(most <= 2);
    }
}

void test_sun_and_rest(Card& card) {
    Scene scene(card);
    const Camera camera = Camera::looking({0, 3, 3}, {0, 0.2, 0}, 50, kWidth, kHeight);
    scene.painter.use_daylight(light(false, true));
    // The sun does not care.
    const int by_sun = most_apart(scene.look(camera, true, true), scene.look(camera, true, false));
    std::println("in the light of the sun alone: at most {} of 255 apart", by_sun);
    CHECK(by_sun == 0);
    scene.painter.use_daylight(light(true, true));
    const Picture still = scene.look(camera, true, true);
    CHECK(scene.look(camera, true, true, 1) == still && scene.look(camera, true, true, 7) == still);  // no tremble
    scene.painter.resize(200, 120);
    scene.look(camera, true, true, 2);
    scene.painter.resize(kWidth, kHeight);
    const int resized = most_apart(scene.look(camera, true, true), still);
    std::println("after another size and back: at most {} of 255 apart", resized);
    CHECK(resized <= 2);
    // Without smoothing over time there are no depths to read: then it does nothing, and does not mind.
    scene.painter.smooth_over_time(false);
    CHECK(scene.look(camera, true, true, 1) == scene.look(camera, true, false, 1));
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
    test_floor_alone(*card);
    test_ball(*card);
    test_sun_and_rest(*card);
}
