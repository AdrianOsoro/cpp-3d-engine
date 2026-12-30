// The shadow of a ball in the light of a lamp, against what is known exactly: for each pixel of a wall it is calculated whether the ball stands
// between it and the lamp. The wall stands to every side of the lamp, and where the six fields of its sheet meet.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <ranges>
#include <span>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/lamps.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 320;
constexpr float kRadius = 0.4F, kToBall = 1.5F, kToWall = 3;
constexpr Place kLamp{1000.3, 20.2, -500.7};
using Picture = std::vector<std::uint8_t>;

float size_of(Vec3 v) { return std::sqrt(dot(v, v)); }

struct Axes {
    explicit Axes(Vec3 to) : out(unit(to)), across(unit(cross(out, std::abs(out.y) > 0.9F ? Vec3{1, 0, 0} : Vec3{0, 1, 0}))), up(cross(across, out)) {}
    Vec3 out, across, up;
};

Shape wall(const Axes& axes) {  // looks back at the lamp
    Shape shape;
    for (const std::array<float, 2> at : {std::array{-6.0F, -6.0F}, {6.0F, -6.0F}, {6.0F, 6.0F}, {-6.0F, 6.0F}}) {
        shape.corners.push_back({.at = axes.across * at[0] + axes.up * at[1], .normal = axes.out * -1.0F, .along = {axes.across.x, axes.across.y, axes.across.z, 1}});
    }
    shape.triangles = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};  // from both sides, so that it does not matter which way round
    return shape;
}

Daylight night() {
    Daylight day = afternoon();
    day.sun_light = {};
    std::ranges::fill(day.sky_light, Vec3{0.01F, 0.01F, 0.01F});
    std::ranges::fill(day.sky, std::array<float, 4>{0.01F, 0.01F, 0.01F, 0});
    day.haze_metres = 1e9F;
    day.exposure = 1;
    return day;
}

struct Scene {
    Scene(Card& card, Vec3 to) : axes(to), painter(card, kWidth, kHeight, 1), flat(painter.keep_shape(wall(axes))), round(painter.keep_shape(ball(64))), eye(kLamp + axes.across * 2.6F + axes.up * 0.7F + axes.out * 0.2F),
        camera(Camera::looking(eye, kLamp + axes.out * kToWall, 80, kWidth, kHeight)) {
        painter.draw_shadows(ShadowQuality::normal);
        painter.use_daylight(night());
    }
    Picture look(std::span<const Lamp> lamps) {
        const decltype(ShapeThing::surface) white{.red = 0.8F, .green = 0.8F, .blue = 0.8F, .rough = 1};
        wall_thing = {{{.at = placement(Transform{kLamp + axes.out * kToWall, {}}, eye), .surface = white}}};
        ball_thing = {{{.at = sized(placement(Transform{kLamp + axes.out * kToBall, {}}, eye), {kRadius, kRadius, kRadius}), .surface = white}}};
        groups = {{{.shape = flat, .things = wall_thing}, {.shape = round, .things = ball_thing}}};
        painter.place_shapes(groups);
        painter.place_lamps(lamps);
        painter.draw(camera, {});
        return painter.rgb();
    }
    Axes axes;
    CardPainter painter;
    ShapeHandle flat, round;
    Place eye;
    Camera camera;
    std::array<ShapeThing, 1> wall_thing, ball_thing;
    std::array<ShapeGroup, 2> groups;
};

// How far the line passes by the ball's middle, in radii.
float passes(Vec3 from, Vec3 way, Vec3 ball) {
    const Vec3 to = ball - from;
    return size_of(to - way * dot(to, way)) / kRadius;
}

// But for one step out of 255: the parts of a soft edge add up to one only as well as such numbers can.
bool alike(const Picture& a, const Picture& b) {
    return std::ranges::equal(a, b, [](int x, int y) { return std::abs(x - y) <= 1; });
}

void test_every_way(Card& card) {
    for (const Vec3 to : {Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 1, 0}, {0, -1, 1}, {-1, 0, -1}, {1, 1, 1}, {-1, -1, 1}}) {
        Scene scene(card, to);
        Lamp lamp{.at = kLamp, .light = {4, 4, 4}, .reach = 15};
        const Picture open = scene.look({&lamp, 1});
        CHECK(scene.painter.numbers().lamp_shadow_maps == 0);
        lamp.shadows = true;
        const Picture shaded = scene.look({&lamp, 1});
        CHECK(scene.painter.numbers().lamp_shadow_maps == 1);
        int dark = 0, still_lit = 0, lit = 0, darkened = 0;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const Camera& camera = scene.camera;
                const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) / kHeight * 2) * camera.half_height;
                const Vec3 way = unit(camera.forward + camera.right * right + camera.up * up), from = scene.eye - kLamp, ball = scene.axes.out * kToBall;
                const float towards = dot(way, scene.axes.out);
                if (towards < 0.05F || passes(from, way, ball) < 1.05F) {
                    continue;  // not the wall
                }
                const Vec3 at = from + way * ((kToWall - dot(from, scene.axes.out)) / towards);
                if (std::max(std::abs(dot(at, scene.axes.across)), std::abs(dot(at, scene.axes.up))) > 5.9F) {
                    continue;
                }
                const float by = passes({}, unit(at), ball);
                const std::size_t i = 3 * static_cast<std::size_t>(y * kWidth + x);
                const int before = open[i + 1], now = shaded[i + 1];
                if (by < 0.92F) {
                    ++dark;
                    still_lit += now * 2 > before ? 1 : 0;
                } else if (by > 1.08F) {
                    ++lit;
                    darkened += std::abs(now - before) > 1 ? 1 : 0;
                }
            }
        }
        std::println("towards {}, {}, {}: {} pixels lie in the shadow, {} of them are lit; {} lie in the light, {} of them are not", to.x, to.y, to.z, dark, still_lit, lit, darkened);
        CHECK(dark > 1000 && lit > 10000 && still_lit == 0 && darkened == 0);
        // What is nearer than the lamp is large belongs to the lamp.
        lamp.body = 2;
        CHECK(alike(scene.look({&lamp, 1}), open));
        lamp.body = 0.1F;
        scene.painter.draw_shadows(ShadowQuality::off);
        CHECK(scene.look({&lamp, 1}) == open);
        scene.painter.draw_shadows(ShadowQuality::fine);
        CHECK(scene.look({&lamp, 1}) != open);
    }
}

// More ask than there are sheets: the nearest get them, whatever order they come in.
void test_many(Card& card) {
    Scene scene(card, {0, 0, -1});
    std::vector<Lamp> lamps;
    for (int i = 0; i < 20; ++i) {
        lamps.push_back({.at = kLamp + Vec3{0, 0, 40.0F * static_cast<float>(i)}, .light = {4, 4, 4}, .reach = 15, .shadows = true});
    }
    const Picture first = scene.look(lamps);
    CHECK(scene.painter.numbers().lamp_shadow_maps <= kShadowedLamps && scene.painter.numbers().lamp_shadow_maps > 0);
    std::reverse(lamps.begin(), lamps.end());
    CHECK(scene.look(lamps) == first);
    CHECK(scene.look({&lamps.back(), 1}) == first);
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
    test_every_way(*card);
    test_many(*card);
}
