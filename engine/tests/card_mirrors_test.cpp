// What a smooth floor mirrors, against what is known exactly: for each pixel of the floor the way of the look is followed by calculation, and it
// either meets the glowing ball above the floor or it does not.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 640, kHeight = 400;
constexpr float kRadius = 0.5F, kHigh = 1;  // of the ball's middle
using Picture = std::vector<std::uint8_t>;

Shape floor_of(float wide) {
    Shape out;
    for (const Vec3 at : {Vec3{-wide, 0, wide}, Vec3{wide, 0, wide}, Vec3{wide, 0, -wide}, Vec3{-wide, 0, -wide}}) {
        out.corners.push_back({.at = at, .normal = {0, 1, 0}, .along = {1, 0, 0, 1}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

Daylight dim() {  // only an even, weak light from everywhere
    Daylight day = afternoon();
    day.sun_light = {};
    std::ranges::fill(day.sky_light, Vec3{0.1F, 0.1F, 0.1F});
    std::ranges::fill(day.sky, std::array<float, 4>{0.1F, 0.1F, 0.1F, 0});
    day.haze_metres = 1e9F;
    day.exposure = 1;
    return day;
}

struct Scene {
    explicit Scene(Card& card) : painter(card, kWidth, kHeight, 1), flat(painter.keep_shape(floor_of(30))), round(painter.keep_shape(ball(64))) {
        painter.draw_film(false);  // what is measured here is light, and not how film shows it
        painter.smooth_over_time(true);
        painter.draw_occlusion(true);
        painter.draw_shadows(ShadowQuality::off);
        painter.use_daylight(dim());
    }
    void draw(const Camera& camera) {
        floor_thing = {{{.at = placement(Transform{{}, {}}, camera.eye), .surface = {.red = 0.9F, .green = 0.9F, .blue = 0.9F, .rough = rough, .metal = 1}}}};
        ball_thing = {{{.at = sized(placement(Transform{{0, static_cast<double>(kHigh), 0}, {}}, camera.eye), {kRadius, kRadius, kRadius}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {0, 0.8F, 0}}}}};
        groups = {{{.shape = flat, .things = floor_thing}, {.shape = round, .things = ball_thing}}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
    }
    Picture look(const Camera& camera, bool mirrors, int pictures = 60) {
        painter.draw_mirrors(mirrors);
        painter.forget_pictures();
        for (int i = 0; i < pictures; ++i) {
            draw(camera);
        }
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle flat, round;
    float rough = 0;
    std::array<ShapeThing, 1> floor_thing, ball_thing;
    std::array<ShapeGroup, 2> groups;
};

// How far the line from `from` passes by the ball's middle, in radii; far away if that lies behind.
double passes(Place from, Vec3 way) {
    const Vec3 to = Place{0, static_cast<double>(kHigh), 0} - from;
    const float along = dot(to, way);
    return along < 0 ? 100 : static_cast<double>(length(to - way * along) / kRadius);
}

struct Counted {
    int inside = 0, missed = 0, outside = 0, wrong = 0;
};
// The ball glows green, all else is grey. `edge`: what passes the ball's rim so closely, in radii, is left out.
Counted count(const Picture& picture, const Camera& camera, double edge) {
    Counted out;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) / kHeight * 2) * camera.half_height;
            const Vec3 there = camera.forward + camera.right * right + camera.up * up, way = there * (1 / length(there));
            if (way.y > -0.01F || passes(camera.eye, way) < 1 + edge) {
                continue;  // not the floor
            }
            const Place at = camera.eye + way * (static_cast<float>(-camera.eye.y) / way.y);
            const double by = passes(at, {way.x, -way.y, way.z});
            const std::size_t i = 3 * static_cast<std::size_t>(y * kWidth + x);
            const bool green = picture[i + 1] > picture[i] + 40;
            if (by < 1 - edge) {
                ++out.inside;
                out.missed += green ? 0 : 1;
            } else if (by > 1 + edge) {
                ++out.outside;
                out.wrong += green ? 1 : 0;
            }
        }
    }
    return out;
}

void test_place(Card& card) {
    Scene scene(card);
    for (const Place eye : {Place{0, 1.2, 5}, {3, 2, 4}, {-1, 0.6, 6}}) {
        const Camera camera = Camera::looking(eye, {0, 0.4, 0}, 60, kWidth, kHeight);
        const Counted found = count(scene.look(camera, true), camera, 0.08), without = count(scene.look(camera, false), camera, 0.08);
        std::println("from {}, {}, {}: {} pixels mirror the ball, {} of them do not show it; {} do not mirror it, {} of them show it", eye.x, eye.y, eye.z, found.inside, found.missed, found.outside, found.wrong);
        CHECK(found.inside > 1000);
        CHECK(found.missed * 16 < found.inside && found.wrong * 300 < found.outside);
        CHECK(without.missed == without.inside && without.wrong == 0);
    }
}

// An eye that looks straight along an axis, over a level floor: each look and its mirror image then stay in one column of the picture. It has to find as much as
// one that is turned by a hundredth of a degree.
void test_along_an_axis(Card& card) {
    Scene scene(card);
    for (const Place eye : {Place{0, 0.6, 5}, {5, 0.6, 0}, {0, 0.45, -4}}) {
        const Camera level = Camera::looking(eye, {0, eye.y, 0}, 60, kWidth, kHeight), beside = Camera::looking(eye, {0, eye.y - 0.0001745 * std::hypot(eye.x, eye.z), 0}, 60, kWidth, kHeight);
        const Counted straight = count(scene.look(level, true), level, 0.08), turned = count(scene.look(beside, true), beside, 0.08);
        std::println("along an axis from {}, {}, {}: {} of {} do not show the ball, {} of {} show it wrongly; a hundredth of a degree beside {} of {}", eye.x, eye.y, eye.z, straight.missed, straight.inside, straight.wrong, straight.outside, turned.missed, turned.inside);
        CHECK(straight.inside > 1000 && turned.inside > 1000);
        CHECK(std::abs(static_cast<double>(straight.missed) / straight.inside - static_cast<double>(turned.missed) / turned.inside) < 0.005);
        CHECK(straight.wrong * 300 < straight.outside);
    }
}

// The light comes from the picture before, which another camera has seen. If that were forgotten the image would trail behind.
void test_moving_eye(Card& card) {
    Scene scene(card);
    const auto at = [](int step) { return Camera::looking({-1 + 0.05 * step, 1.2 + 0.01 * step, 5}, {0.02 * step, 0.4, 0}, 60, kWidth, kHeight); };
    scene.look(at(0), true);
    for (int step = 1; step <= 30; ++step) {
        scene.draw(at(step));
    }
    const Counted found = count(scene.painter.rgb(), at(30), 0.12);
    std::println("while the eye moves 3 m in a second: {} of {} do not show it, {} of {} show it wrongly", found.missed, found.inside, found.wrong, found.outside);
    CHECK(found.missed * 50 < found.inside && found.wrong * 300 < found.outside);
}

void test_rest(Card& card) {
    Scene scene(card);
    const Camera camera = Camera::looking({0, 1.2, 5}, {0, 0.4, 0}, 60, kWidth, kHeight);
    const Picture still = scene.look(camera, true, 100);
    scene.draw(camera);
    CHECK(scene.painter.rgb() == still);  // no tremble
    const Counted first = count(scene.look(camera, true, 1), camera, 0.08);  // it has none before it
    CHECK(first.missed == first.inside);
    scene.rough = 0.8F;
    const Counted dull = count(scene.look(camera, true), camera, 0.08);  // so rough a floor shows no images
    CHECK(dull.missed == dull.inside);
    scene.rough = 0;
    scene.painter.resize(200, 120);
    scene.look(camera, true, 3);
    scene.painter.resize(kWidth, kHeight);
    CHECK(count(scene.look(camera, true), camera, 0.08).missed * 50 < count(still, camera, 0.08).inside);
    scene.painter.draw_occlusion(false);  // no depths to read: then it does nothing, and does not mind
    CHECK(scene.look(camera, true) == scene.look(camera, false));
}

// An upright mirror beside a bright line on the ground, as the side of a car beside a painted one. The edges of the line have to be straight in it: the
// depths that are asked are half as fine as the picture, and teeth would come of it.
void test_straight_edges(Card& card) {
    Scene scene(card);
    const Camera camera = Camera::looking({4.5, 2.4, 8.5}, {0, 0.6, 0}, 40, kWidth, kHeight);
    const float wide = 0.08F, middle = 1.3F;  // the line, along x; half its width, and how far before the mirror
    for (const float lean : {0.1F, 0.2F}) {  // the mirror looks to the south, and that much down
        const Quat upright = turn_about({1, 0, 0}, 1.5707963F + lean);
        const Vec3 outwards = turned(upright, {0, 1, 0});
        std::array<ShapeThing, 1> line{};
        std::array<ShapeThing, 2> plates{};
        scene.painter.draw_mirrors(true);
        scene.painter.forget_pictures();
        for (int i = 0; i < 60; ++i) {
            plates[0] = {.at = placement(Transform{{0, 0, 0}, {}}, camera.eye), .surface = {.red = 0.1F, .green = 0.1F, .blue = 0.1F}};
            plates[1] = {.at = sized(placement(Transform{{0, 0.7, 0}, upright}, camera.eye), {0.08F, 1, 0.02F}), .surface = {.red = 0.9F, .green = 0.9F, .blue = 0.9F, .rough = 0, .metal = 1}};
            line[0] = {.at = sized(placement(Transform{{0, 0.002, static_cast<double>(middle)}, {}}, camera.eye), {1, 1, wide / 30}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {0, 0.8F, 0}}};
            const std::array<ShapeGroup, 2> groups{{{.shape = scene.flat, .things = plates}, {.shape = scene.flat, .things = line}}};
            scene.painter.place_shapes(groups);
            scene.painter.draw(camera, {});
        }
        const Picture picture = scene.painter.rgb();
        int inside = 0, missed = 0, outside = 0, wrong = 0;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                // How far from the line's middle the look lands, of this pixel and of the ones above and below: only where all agree is there anything to say.
                const auto by = [&](float down) {
                    const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F + down) / kHeight * 2) * camera.half_height;
                    const Vec3 way = camera.forward + camera.right * right + camera.up * up;
                    const float along = dot(Place{0, 0.7, 0} - camera.eye, outwards) / dot(way, outwards);
                    const Place on = camera.eye + way * along;
                    const Vec3 bounced = way - outwards * (2 * dot(way, outwards));
                    if (std::abs(on.x) > 2.2 || on.y < 0.2 || on.y > 1.2 || bounced.y > -0.01F) {
                        return -1.0F;
                    }
                    return std::abs(static_cast<float>(on.z) + bounced.z * static_cast<float>(-on.y) / bounced.y - middle) / wide;
                };
                const float above = by(-1.25F), below = by(1.25F), here = by(0);
                if (above < 0 || below < 0 || here < 0) {
                    continue;
                }
                const std::size_t i = 3 * static_cast<std::size_t>(y * kWidth + x);
                const bool green = picture[i + 1] > picture[i] + 40;
                if (std::max({above, below, here}) < 1) {
                    ++inside, missed += green ? 0 : 1;
                } else if (std::min({above, below, here}) > 1) {
                    ++outside, wrong += green ? 1 : 0;
                }
            }
        }
        std::println("a line in a mirror that leans by {}: {} pixels show it, {} of them do not; {} do not, {} of them show it", lean, inside, missed, outside, wrong);
        CHECK(inside > 500 && outside > 10'000);
        CHECK(missed * 100 < inside && wrong * 100 < inside);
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
    test_place(*card);
    test_along_an_axis(*card);
    test_moving_eye(*card);
    test_rest(*card);
    test_straight_edges(*card);
}
