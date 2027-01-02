// Shapes of triangles on the graphics card, against what is proved already: a cube of triangles must look like the same box as a model
// (card_test compares those with the software painter), with its shadows. And a stretched ball like one that was made long from the start.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

Surface surface_of(const Material& m) {
    if (m.glows) {
        return {.red = 0, .green = 0, .blue = 0, .shines = {m.red, m.green, m.blue}};
    }
    return {.red = m.red, .green = m.green, .blue = m.blue, .rough = m.rough, .metal = m.metal};
}

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
constexpr Place kFar{204'800, 30, -102'400};  // where floats alone would shake
using Picture = std::vector<std::uint8_t>;

Shape cube() {
    Shape out;
    for (int axis = 0; axis < 3; ++axis) {
        for (const float side : {-1.0F, 1.0F}) {
            const auto way = [](int k, float length) { return Vec3{k == 0 ? length : 0, k == 1 ? length : 0, k == 2 ? length : 0}; };
            const Vec3 normal = way(axis, side), u = way((axis + 1) % 3, 1), v = way((axis + 2) % 3, side);
            const auto first = static_cast<std::uint32_t>(out.corners.size());
            for (const Vec3 at : {normal - u - v, normal + u - v, normal + u + v, normal - u + v}) {
                out.corners.push_back({.at = at, .normal = normal, .along = {u.x, u.y, u.z, 1}});
            }
            for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
                out.triangles.push_back(first + corner);
            }
        }
    }
    return out;
}

struct Difference {
    int pixels = 0, most = 0;
};
Difference difference(const Picture& a, const Picture& b) {
    Difference out;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        const int gap = std::max({std::abs(a[i] - b[i]), std::abs(a[i + 1] - b[i + 1]), std::abs(a[i + 2] - b[i + 2])});
        out.pixels += gap > 2 ? 1 : 0;
        out.most = std::max(out.most, gap);
    }
    return out;
}

const Camera kCamera = Camera::looking(kFar + Vec3{7, 6, 9}, kFar, 55, kWidth, kHeight);

void test_like_boxes(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_shadows(ShadowQuality::normal);
    Dice dice;
    std::vector<ShapeThing> things;
    std::vector<Placement> placements;
    std::vector<ModelHandle> models;
    const std::vector<std::uint16_t> variants{0};
    for (int i = 0; i < 40; ++i) {
        const auto some = [&](int most) { return static_cast<float>(dice.next(static_cast<std::uint32_t>(most))) * 0.01F; };
        const Vec3 half{0.2F + some(90), 0.2F + some(90), 0.2F + some(90)};
        const Transform where{kFar + Vec3{some(900) - 4.5F, some(600) - 3, some(900) - 4.5F}, turn_about({0, 1, 0}, some(628)) * turn_about({1, 0, 0}, some(628))};
        const Material colour{0.1F + some(80), 0.1F + some(80), 0.1F + some(80), 1, i % 9 == 0, some(100), i % 3 == 0 ? 1.0F : 0.0F};
        placements.push_back(placement(where, kCamera.eye));
        things.push_back({sized(placements.back(), half), surface_of(colour)});
        models.push_back(painter.keep_model({.name = "box", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = half * -1, .high = half}}, .palette = {colour}, .colours = 1}));
    }
    std::vector<ModelGroup> as_models;
    for (std::size_t i = 0; i < models.size(); ++i) {
        as_models.push_back({models[i], {&placements[i], 1}, variants});
    }
    const ShapeHandle gone = painter.keep_shape(cube()), shape = painter.keep_shape(cube());
    painter.forget_shape(gone);
    const std::vector<ShapeGroup> as_shapes{{shape, std::span(things).first(17)}, {shape, std::span(things).subspan(17)}};
    const auto picture = [&](std::span<const ModelGroup> m, std::span<const ShapeGroup> s, ShadowQuality quality) {
        painter.draw_shadows(quality);
        painter.place_models(m);
        painter.place_shapes(s);
        painter.draw(kCamera, {});
        return painter.rgb();
    };
    const Picture nothing = picture({}, {}, ShadowQuality::normal), expected = picture(as_models, {}, ShadowQuality::normal);
    const std::size_t shadow_triangles = painter.numbers().shadow_triangles;
    const Picture got = picture({}, as_shapes, ShadowQuality::normal);
    const CardNumbers& numbers = painter.numbers();
    std::println("into the maps of shadows go {} triangles of shapes, and {} of models, which are drawn into every map", numbers.shadow_triangles, shadow_triangles);
    CHECK(numbers.triangles == 40 * 12 && numbers.calls == 2);
    CHECK(numbers.depth_triangles == 40 * 12);
    CHECK(numbers.shadow_triangles >= 40 * 12 && numbers.shadow_triangles <= shadow_triangles);  // each into one map at least, and into none that its shadow misses
    const Difference d = difference(got, expected), covered = difference(expected, nothing), shaded = difference(expected, picture(as_models, {}, ShadowQuality::off));
    std::println("a cube of triangles and a box differ in {} pixels, by {} at most; they cover {}, and {} of these lie in shadows", d.pixels, d.most, covered.pixels, shaded.pixels);
    CHECK(covered.pixels > 30'000 && shaded.pixels > 3'000 && d.pixels <= covered.pixels / 1000);  // rounding along edges
    // Half as shapes and half as models: they hide and shade each other as before.
    const Difference mixed = difference(picture(std::span(as_models).subspan(17), std::span(as_shapes).first(1), ShadowQuality::normal), expected);
    std::println("half of each: {} pixels", mixed.pixels);
    CHECK(mixed.pixels <= covered.pixels / 1000);
    // One that was given back shows nothing, and brings nothing down.
    const std::vector<ShapeGroup> stale{{gone, things}};
    CHECK(picture({}, stale, ShadowQuality::normal) == nothing);
}

void test_balls(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    const Vec3 size{2.4F, 0.9F, 1.5F};
    Shape round = ball(64), stretched = round;
    for (ShapeCorner& c : stretched.corners) {
        c.at = {c.at.x * size.x, c.at.y * size.y, c.at.z * size.z};
        c.normal = unit({c.normal.x / size.x, c.normal.y / size.y, c.normal.z / size.z});
    }
    const ShapeHandle one = painter.keep_shape(round), other = painter.keep_shape(stretched);
    const Placement at = placement(Transform{kFar, turn_about({1, 0, 0}, 0.7F) * turn_about({0, 1, 0}, 0.4F)}, kCamera.eye);
    const std::vector<ShapeThing> by_placement{{sized(at, size), {0.6F, 0.6F, 0.6F}}}, as_made{{at, {0.6F, 0.6F, 0.6F}}};
    const auto picture = [&](ShapeHandle shape, std::span<const ShapeThing> things, ShadowQuality quality) {
        const std::vector<ShapeGroup> groups{{shape, things}};
        painter.draw_shadows(quality);
        painter.place_shapes(groups);
        painter.draw(kCamera, {});
        return painter.rgb();
    };
    const Picture plain = picture(one, by_placement, ShadowQuality::off);
    const Difference d = difference(plain, picture(other, as_made, ShadowQuality::off));
    const Picture nothing = picture(one, {}, ShadowQuality::off);
    const int covered = difference(plain, nothing).pixels;
    // Alone in the open: whatever its shadow takes away, it takes from itself. Only where the sun's light just ends may the flat triangles show.
    const Picture shaded = picture(one, by_placement, ShadowQuality::normal);
    int darker = 0, most = 0;
    for (std::size_t i = 1; i < plain.size(); i += 3) {
        darker += plain[i] - shaded[i] > 2 ? 1 : 0;
        most = std::max(most, plain[i] - shaded[i]);
    }
    std::println("a stretched ball differs in {} of {} pixels, by {} at most; it darkens itself in {}, by {} at most", d.pixels, covered, d.most, darker, most);
    CHECK(covered > 5'000 && d.pixels <= covered / 1000 && darker <= covered / 50 && most <= 12);
}

// Rolling land, so flat that none of it stands in the light of another part. In its hollows each triangle rises above the plane of the next: that may
// not be taken for something that throws a shadow. Near, where triangles are larger than the shadow maps' texels, and far, where they are smaller. And
// once as finely made, as closely bent and as steep to the sun as the side of a car: there the triangle after the next lies within an edge's softness too.
void test_land(Card& card) {
    const Vec3 to_sun = unit({0.2F, 1, 0.8F});
    CardPainter painter(card, kWidth, kHeight, 1, to_sun);
    constexpr int kCells = 160;
    for (const auto& [cell, lean] : {std::pair{0.016F, 0.5F}, {0.25F, 0.0F}, {0.5F, 0.0F}, {2.0F, 0.0F}}) {
        Shape land;
        const float half = cell * kCells / 2, wave = cell < 0.1F ? 15.0F : 0.9F / std::max(1.0F, cell), step = std::min(0.01F, cell / 4);
        const auto high = [&](float x, float z) { return 0.3F / wave * std::sin(x * wave) * std::cos(z * wave * 0.8F); };
        for (int z = 0; z <= kCells; ++z) {
            for (int x = 0; x <= kCells; ++x) {
                const float at_x = static_cast<float>(x) * cell - half, at_z = static_cast<float>(z) * cell - half;
                const Vec3 up = unit({high(at_x - step, at_z) - high(at_x + step, at_z), 2 * step, high(at_x, at_z - step) - high(at_x, at_z + step)});
                land.corners.push_back({.at = {at_x, high(at_x, at_z), at_z}, .normal = up});
                if (x < kCells && z < kCells) {
                    const auto a = static_cast<std::uint32_t>(z * (kCells + 1) + x), b = a + kCells + 1;
                    land.triangles.insert(land.triangles.end(), {a, b, b + 1, a, b + 1, a + 1});
                }
            }
        }
        const Quat leaning = turn_about(unit(cross(to_sun, {0, 1, 0})), lean);
        const Camera camera = Camera::looking(kFar + turned(leaning, {0, std::min(5.0F, half), half * 0.6F}), kFar + turned(leaning, {0, 0, half * 0.1F}), 55, kWidth, kHeight);
        const ShapeHandle shape = painter.keep_shape(land);
        const std::vector<ShapeThing> things{{placement(Transform{kFar, leaning}, camera.eye), {0.6F, 0.6F, 0.6F}}};
        const std::vector<ShapeGroup> groups{{.shape = shape, .things = things}};
        const auto picture = [&](std::span<const ShapeGroup> shown, ShadowQuality quality) {
            painter.draw_shadows(quality);
            painter.place_shapes(shown);
            painter.draw(camera, {});
            return painter.rgb();
        };
        const Picture plain = picture(groups, ShadowQuality::off), shaded = picture(groups, ShadowQuality::normal);
        const int covered = difference(plain, picture({}, ShadowQuality::off)).pixels;
        const Difference d = difference(plain, shaded);
        std::println("land of triangles {} m wide, leaning {}, darkens itself in {} of {} pixels, by {} at most", cell, lean, d.pixels, covered, d.most);
        CHECK(covered > 60'000 && d.pixels <= covered / 1000);
        painter.place_shapes({});
        painter.forget_shape(shape);
    }
}

// A shape whose corners change looks like one that was made so from the start, shadow and all, picture after picture, and also while edges are smoothed over
// time: there it has to know where each corner was.
void test_changes(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_shadows(ShadowQuality::normal);
    const auto pressed = [](float high, float aside) {
        Shape out = ball(48);
        for (ShapeCorner& c : out.corners) {
            c.normal = unit({c.normal.x, c.normal.y / high, c.normal.z});
            c.at = {c.at.x + aside, c.at.y * high, c.at.z};
        }
        return out;
    };
    const Placement at = placement(Transform{kFar, {}}, kCamera.eye);
    const std::vector<ShapeThing> things{{at, {0.6F, 0.6F, 0.6F}}};
    const Shape flat = cube();
    const ShapeHandle floor = painter.keep_shape(flat), changes = painter.keep_shape(pressed(1, 0));
    const std::vector<ShapeThing> below{{sized(placement(Transform{kFar + Vec3{0, -2, 0}, {}}, kCamera.eye), {4, 0.5F, 4}), {0.6F, 0.6F, 0.6F}}};
    const std::vector<std::uint64_t> who{7};
    const auto picture = [&](ShapeHandle shape) {
        const std::vector<ShapeGroup> groups{{.shape = floor, .things = below}, {.shape = shape, .things = things, .who = who}};
        painter.place_shapes(groups);
        painter.draw(kCamera, {});
        return painter.rgb();
    };
    Picture last = picture(changes);
    for (const auto& [high, aside] : {std::pair{0.5F, 0.3F}, {1.4F, -0.4F}, {1.4F, -0.4F}, {0.8F, 0.0F}}) {
        const Shape now = pressed(high, aside);
        painter.change_shape(changes, now.corners);
        const Picture got = picture(changes), fresh = picture(painter.keep_shape(now));
        CHECK(got == fresh);
        CHECK(got == picture(changes));  // and it stays so without being told again
        CHECK(got != last || high == 1.4F);
        last = got;
    }
    // Over time: a shape that goes aside by its corners leaves the same picture as one that is put aside, and no trail.
    std::array<Picture, 2> both;
    for (const bool by_corners : {false, true}) {
        CardPainter over_time(card, kWidth, kHeight, 1);
        over_time.smooth_over_time(true);
        const ShapeHandle shape = over_time.keep_shape(pressed(1, 0));
        for (int i = 0; i < 24; ++i) {
            const float aside = 0.03F * static_cast<float>(i);
            if (by_corners) {
                over_time.change_shape(shape, pressed(1, aside).corners);
            }
            const std::vector<ShapeThing> one{{placement(Transform{kFar + Vec3{by_corners ? 0 : aside, 0, 0}, {}}, kCamera.eye), {0.6F, 0.6F, 0.6F}}};
            const std::vector<ShapeGroup> groups{{.shape = shape, .things = one, .who = who}};
            over_time.place_shapes(groups);
            over_time.draw(kCamera, {});
        }
        both[by_corners ? 1 : 0] = over_time.rgb();
    }
    const Difference d = difference(both[0], both[1]);
    std::println("a shape that goes aside by its corners or as a whole: {} pixels differ, by {} at most", d.pixels, d.most);
    CHECK(d.pixels < 60);
}

}  // namespace

int main() {
    // More than the card's own numbers can count is refused before anything is asked of the card, which here is none. Nobody touches these bytes, so they cost no memory.
    constexpr std::size_t kTooMany = (std::size_t{1} << 32U) + 48;
    const auto room = std::make_unique_for_overwrite<std::byte[]>(kTooMany);
    CHECK(throws<std::invalid_argument>([&] { static_cast<void>(filled(nullptr, "corners of a shape", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, {room.get(), kTooMany})); }));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_like_boxes(*card);
    test_balls(*card);
    test_changes(*card);
    test_land(*card);
}
