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
#include "engine/view/lamps.hpp"
#include "engine/view/tone.hpp"
#include "engine/view/water.hpp"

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
        const Surface grey{.red = kGrey, .green = kGrey, .blue = kGrey, .shines = {shines.x, shines.y, shines.z}};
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
    Vec3 shines;  // light of their own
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

Vec3 colour_at(const Picture& picture, const Camera& camera, Vec3 at, float exposure) {  // the mean of nine pixels. Without film the exposure is below 0
    const float ahead = dot(at, camera.forward);
    const int x = static_cast<int>((dot(at, camera.right) / (ahead * camera.half_width) + 1) / 2 * kWidth), y = static_cast<int>((1 - dot(at, camera.up) / (ahead * camera.half_height)) / 2 * kHeight);
    Vec3 sum;
    for (int k = 0; k < 9; ++k) {
        const std::size_t pixel = 3 * static_cast<std::size_t>((y + k / 3 - 1) * kWidth + x + k % 3 - 1);
        const auto shown = [&](std::size_t part) { return static_cast<float>(picture.at(pixel + part)) / 255; };
        sum = sum + to_light({shown(0), shown(1), shown(2)}, exposure);
    }
    return sum * (1.0F / 9);
}
double lit(const Picture& picture, const Camera& camera, Vec3 at, float exposure = 1) { return static_cast<double>(colour_at(picture, camera, at, exposure).y); }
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

// The shade takes from the light that comes from around, and from nothing else. Here that light is blue and all other is red: so the red stays as it is.
void test_other_light(Card& card) {
    Scene scene(card);
    scene.painter.draw_film(false);
    const Camera camera = Camera::looking({0, 3, 3}, {0, 0.2, 0}, 50, kWidth, kHeight);
    const Vec3 beside = Vec3{0.3F, 0, 0.5F} - (camera.eye - Place{});
    enum From { sun, lamp, own, air };
    bool fine = true;
    for (const auto& [from, name] : {std::pair{sun, "the sun"}, {lamp, "a lamp"}, {own, "the floor itself"}, {air, "the air before it"}}) {
        Daylight day = light(true, false);
        day.sky_light.fill({0, 0, 0.5F});
        std::ranges::fill(day.sky, std::array<float, 4>{from == air ? 1.0F : 0.0F, 0, 0, 0});
        day.sun_light = {from == sun ? 0.8F : 0.0F, 0, 0};
        day.haze_metres = from == air ? 10 : 1e9F;
        day.glowing = 1;
        scene.painter.use_daylight(day);
        scene.shines = {from == own ? 0.3F : 0.0F, 0, 0};
        const std::array<Lamp, 1> lamps{{{.at = {0, 2, 1}, .light = {2, 0, 0}, .reach = 8}}};
        scene.painter.place_lamps(from == lamp ? std::span<const Lamp>(lamps) : std::span<const Lamp>());
        const Vec3 without = colour_at(scene.look(camera, true, false), camera, beside, -1), with = colour_at(scene.look(camera, true, true), camera, beside, -1);
        std::println("red light from {}: of {:.3f} the shade leaves {:.3f}, and of the blue light from around {:.3f}", name, without.x, with.x / without.x, with.z / without.z);
        fine = fine && without.x > 0.1F && std::abs(with.x / without.x - 1) < 0.01F && with.z / without.z < 0.85F;
    }
    CHECK(fine);
}

// On a real afternoon: what the shade takes away has the colour of the light from around, and not that of the sun.
void test_colour_of_shade(Card& card) {
    Scene scene(card);
    scene.painter.draw_film(false);
    const Camera camera = Camera::looking({0, 3, 3}, {0, 0.2, 0}, 50, kWidth, kHeight);
    Daylight day = afternoon();
    day.exposure = 1;
    const auto sum = [&](const Picture& picture) {
        Vec3 out;
        for (int k = 0; k < 15; ++k) {
            const float turn = (static_cast<float>(k) - 7) * 0.2F;
            out = out + colour_at(picture, camera, Place{static_cast<double>(0.5F * std::sin(turn)), 0, static_cast<double>(0.5F * std::cos(turn))} - camera.eye, -1);
        }
        return out;
    };
    scene.painter.use_daylight(day);
    const Vec3 all = sum(scene.look(camera, true, false)), taken = all - sum(scene.look(camera, true, true));
    day.sun_light = {};
    scene.painter.use_daylight(day);
    const Vec3 around = sum(scene.look(camera, true, false));
    const float wanted = around.x / around.z, got = taken.x / taken.z;
    std::println("red for each blue: {:.3f} in all light, {:.3f} in that from around, and {:.3f} in what the shade takes", all.x / all.z, wanted, got);
    CHECK(taken.z > 0.02F * all.z && std::abs(got / wanted - 1) < 0.06F);
}

// What lies before the shade is none of its business: a pane, or water, in front of a dark corner mirrors as brightly as without the shade.
void test_clear_things(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.smooth_over_time(true);
    painter.draw_film(false);  // light is measured, not what film makes of it
    Daylight day = light(true, false);
    day.exposure = 8;  // a pane mirrors only a 25th of the light
    painter.use_daylight(day);
    const ShapeHandle box = painter.keep_shape(rounded_box({1, 1, 1}, 0.001F, 8));
    const std::array<Water, 1> ink{{{.red = 0, .green = 0, .blue = 0, .sees = 0.01F, .rough = 0}}};
    const Camera camera = Camera::looking({2, 2.2, 2}, {0, 0.6, 0}, 50, kWidth, kHeight);
    const auto at = [&](Place middle, Vec3 half) { return sized(placement({middle, {}}, camera.eye), half); };
    const Surface grey{.red = kGrey, .green = kGrey, .blue = kGrey};
    const std::array<ShapeThing, 3> corner{{{at({2, -0.1, 2}, {2.2F, 0.1F, 2.2F}), grey}, {at({-0.1, 2, 2}, {0.1F, 2, 2.2F}), grey}, {at({2, 2, -0.1}, {2.2F, 2, 0.1F}), grey}}};
    const std::array<ShapeThing, 1> pane{{{at({0.5, 0.7, 0.5}, {0.5F, 0.7F, 0.01F}), {.red = 0, .green = 0, .blue = 0, .rough = 0.05F, .clear = 0.001F}}}};  // so dark that only what it mirrors is seen
    const std::array<WaterSurface, 1> pool{{{.corner = {0, 0.3, 0}, .along = {0, 0, 2}, .across = {2, 0, 0}}}};
    enum What { nothing, glass, water };
    const auto take = [&](What what, bool occluded) {
        painter.draw_occlusion(occluded);
        const std::array<ShapeGroup, 2> groups{{{.shape = box, .things = corner}, {.shape = box, .things = pane}}};
        painter.place_shapes(std::span(groups).first(what == glass ? 2 : 1));
        painter.use_waters(what == water ? std::span<const Water>(ink) : std::span<const Water>());
        painter.lay_waters(what == water ? std::span<const WaterSurface>(pool) : std::span<const WaterSurface>(), 0);
        painter.forget_pictures();
        for (int i = 0; i < 100; ++i) {
            painter.draw(camera, {});
        }
        return painter.rgb();
    };
    const auto left = [&](What what, Place where) {
        return lit(take(what, true), camera, where - camera.eye, -1) / lit(take(what, false), camera, where - camera.eye, -1);
    };
    day.exposure = 1;
    painter.use_daylight(day);
    const double bare = left(nothing, {0.03, 0.7, 0.03});
    day.exposure = 8;
    painter.use_daylight(day);
    const double of_pane = left(glass, {0.51, 0.7, 0.51}), of_water = left(water, {0.1, 0.3, 0.1});
    std::println("of its light the shade leaves a corner {:.3f}, a pane before it {:.3f}, and water in it {:.3f}", bare, of_pane, of_water);
    CHECK(bare < 0.8 && std::abs(of_pane - 1) < 0.01 && std::abs(of_water - 1) < 0.01);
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
    test_clear_things(*card);
    test_other_light(*card);
    test_colour_of_shade(*card);
}
