// Smoke on the graphics card, drawn in both ways: as a part of the scene, and after it, when its depths can be read.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/puff.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 320, kHeight = 240;
constexpr Place kEye{2000.4, 30.3, -700.6};
constexpr float kToWall = 8;
using Picture = std::vector<std::uint8_t>;

Daylight dim() {
    Daylight day = afternoon();
    day.haze_metres = 1e9F;
    day.exposure = 1.5F;
    return day;
}

struct Scene {
    Scene(Card& card, bool after) : painter(card, kWidth, kHeight, after ? 1 : 4), solid(painter.keep_shape(ball(32))), camera(Camera::looking(kEye, kEye + Vec3{0, 0, -1}, 70, kWidth, kHeight)) {
        painter.use_daylight(dim());
        painter.smooth_over_time(after);
    }
    // Before a large flat ball, which is as good as a wall.
    Picture look(std::span<const Puff> puffs) {
        thing = {{{.at = sized(placement(Transform{kEye + Vec3{0, 0, -kToWall - 0.5F}, {}}, kEye), {9, 9, 0.5F}), .surface = {.red = 0.3F, .green = 0.3F, .blue = 0.3F, .rough = 1}}}};
        groups = {{{.shape = solid, .things = thing}}};
        painter.place_shapes(groups);
        painter.place_puffs(puffs);
        painter.draw(camera, {});
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle solid;
    Camera camera;
    std::array<ShapeThing, 1> thing;
    std::array<ShapeGroup, 1> groups;
};

struct Change {
    int near = 0, far = 0;  // pixels that differ, inside the circle that a puff covers and outside it
};

Change changed(const Picture& a, const Picture& b, const Camera& camera, Vec3 middle, float size) {
    Change out;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) / kHeight * 2) * camera.half_height;
            const Vec3 way = unit(camera.forward + camera.right * right + camera.up * up), off = middle - way * dot(middle, way);
            const std::size_t i = 3 * static_cast<std::size_t>(y * kWidth + x);
            int most = 0;
            for (std::size_t c = i; c < i + 3; ++c) {
                most = std::max(most, std::abs(a[c] - b[c]));
            }
            // Smoothing over time looks at the neighbours too, and changes these by a little.
            (dot(off, off) < size * size * 1.15F ? out.near : out.far) += most > 2 ? 1 : 0;
        }
    }
    return out;
}

std::array<int, 3> middle_of(const Picture& picture) {
    const std::size_t i = 3 * static_cast<std::size_t>(kHeight / 2 * kWidth + kWidth / 2);
    return {picture[i], picture[i + 1], picture[i + 2]};
}

void test(Card& card, bool after) {
    const auto look = [&](std::span<const Puff> puffs) { return Scene(card, after).look(puffs); };
    const Camera camera = Scene(card, after).camera;
    const Picture empty = look({});
    const Vec3 before{0, 0, -4};
    const Puff smoke{.at = kEye + before, .size = 1, .colour = {0.8F, 0.8F, 0.8F}, .thick = 4, .ragged = 0.5F, .seed = 3};
    const Picture smoky = look({&smoke, 1});
    const Change seen = changed(empty, smoky, camera, before, 1);
    std::println("{}: smoke changes {} pixels where it is and {} elsewhere", after ? "after the scene" : "in the scene", seen.near, seen.far);
    CHECK(seen.near > 1500 && seen.far == 0);
    CHECK(look({&smoke, 1}) == smoky);

    // Behind the wall, behind the eye, or so thin that there is nothing of it: as if it were not there.
    Puff behind_wall = smoke, behind_eye = smoke, nothing = smoke;
    behind_wall.at = kEye + Vec3{0, 0, -kToWall - 3};
    behind_eye.at = kEye + Vec3{0, 0, 5};
    nothing.thick = 0;
    for (const Puff& hidden : {behind_wall, behind_eye, nothing}) {
        CHECK(look({&hidden, 1}) == empty);
    }

    // Soot hides what is behind it; what glows is seen even so, and red before it is white.
    Puff soot = smoke;
    soot.colour = {};
    soot.thick = 8;
    soot.ragged = 0;
    Puff ember = soot, flame = soot;
    ember.kelvin = 1300;
    flame.kelvin = 2700;
    const std::array<int, 3> black = middle_of(look({&soot, 1})), red = middle_of(look({&ember, 1})), white = middle_of(look({&flame, 1})), wall = middle_of(empty);
    std::println("the wall is {} {} {}, with soot before it {} {} {}, an ember {} {} {}, a flame {} {} {}", wall[0], wall[1], wall[2], black[0], black[1], black[2], red[0], red[1], red[2], white[0], white[1], white[2]);
    CHECK(black[0] < 12 && black[1] < 12 && black[2] < 12 && wall[1] > 60);
    CHECK(red[0] > 60 && red[0] > red[1] * 3 / 2 && red[1] > red[2] * 3 / 2 && white[0] > 200 && white[1] > 180);

    // The nearer one lies over the farther one, whatever order they are given in.
    ember.at = kEye + Vec3{0, 0, -6};
    const std::array<Puff, 2> one_way{soot, ember}, other_way{ember, soot};
    CHECK(look(one_way) == look(other_way));
    CHECK(middle_of(look(one_way))[0] < 12);

    // One that stands halfway in the wall: drawn after the scene it fades towards it, and is thinner than when it is free.
    if (after) {
        Puff half = soot;
        half.thick = 1.5F;
        const int free = middle_of(look({&half, 1}))[1];
        half.at = kEye + Vec3{0, 0, -kToWall};
        half.size *= kToWall / 4;  // as large to the eye
        const int in_wall = middle_of(look({&half, 1}))[1];
        std::println("thin soot leaves {} of the wall's {}, and {} if half of it is in the wall", free, wall[1], in_wall);
        CHECK(free + 10 < in_wall && in_wall + 10 < wall[1]);
    }

    // A spark is a streak, and one far away is faint but not gone.
    const Puff spark{.at = kEye + before, .size = 0.02F, .along = {0.6F, 0, 0}, .colour = {}, .thick = 5, .kelvin = 2600, .ragged = 0};
    const Picture sparkling = look({&spark, 1});
    const Change line = changed(empty, sparkling, camera, before, 0.62F);
    CHECK(line.near > 20 && line.near < 400 && line.far == 0);
    // It only ever adds light, also at its rim, where a pixel's middle lies outside it.
    std::vector<Puff> sparks(60, spark);
    for (std::size_t i = 0; i < sparks.size(); ++i) {
        const float turn = static_cast<float>(i) * 0.7F;
        sparks[i].at = kEye + Vec3{static_cast<float>(i % 10) * 0.4F - 1.8F, static_cast<float>(i / 10) * 0.4F - 1, -4};
        sparks[i].along = Vec3{std::cos(turn), std::sin(turn), 0.2F} * 0.15F;
    }
    const Picture shower = look(sparks);
    int darker = 0;
    for (std::size_t i = 0; i < shower.size(); ++i) {
        darker += shower[i] + 3 < empty[i] ? 1 : 0;
    }
    std::println("a shower of sparks makes {} colours of pixels darker", darker);
    CHECK(darker == 0);

    // More than there was room for at first.
    std::vector<Puff> many(1500, smoke);
    for (std::size_t i = 0; i < many.size(); ++i) {
        many[i].at = kEye + Vec3{static_cast<float>(i % 50) * 0.1F - 2.5F, static_cast<float>(i / 50) * 0.1F - 1.5F, -5};
        many[i].size = 0.2F;
    }
    Scene scene(card, after);
    CHECK(scene.look({&smoke, 1}) == smoky);
    CHECK(scene.look(many) != smoky);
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
    test(*card, false);
    test(*card, true);
    std::println("card_puffs_test: all good");
}
