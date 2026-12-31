// Shapes that bend with bones on the graphics card, against the same shapes whose corners were moved here first: one picture must be like the other, with
// its shadows, and over time without a trail.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
constexpr Place kFar{204'800, 30, -102'400};  // where floats alone would shake
constexpr std::size_t kBones = 5, kThings = 6;
const Camera kCamera = Camera::looking(kFar + Vec3{4, 5, 9}, kFar, 55, kWidth, kHeight);
using Picture = std::vector<std::uint8_t>;
using Bent = std::vector<Placement>;

// A rod whose corners follow one bone, two, or four of them.
Shape rod() {
    Shape out = capsule(0.35F, 1.2F, 32);
    for (const ShapeCorner& corner : out.corners) {
        const float high = std::clamp((corner.at.y + 1.5F) / 3, 0.0F, 0.999F) * (kBones - 1);
        const auto below = static_cast<std::uint8_t>(high);
        const auto of_above = static_cast<std::uint8_t>(std::lround((high - std::floor(high)) * 255));
        SkinCorner skin{.bones = {below, static_cast<std::uint8_t>(below + 1), 0, 0}, .shares = {static_cast<std::uint8_t>(255 - of_above), of_above, 0, 0}};
        if (corner.at.x > 0.2F) {
            skin = {.bones = {0, 1, 2, 4}, .shares = {60, 70, 80, 45}};
        }
        out.skin.push_back(skin);
    }
    return out;
}

Bent bones_at(float moment) {
    Bent out;
    for (std::size_t i = 0; i < kBones; ++i) {
        const float far = static_cast<float>(i);
        const float grown = 1 + 0.08F * std::sin(moment + far);
        out.push_back(sized(placement(Transform{{0.15 * static_cast<double>(std::sin(moment * 1.3F + far)), 0.05 * static_cast<double>(far), 0}, turn_about({0, 0, 1}, 0.25F * std::sin(moment + far * 0.7F)) * turn_about({1, 0, 0}, 0.2F * std::cos(moment * 0.8F))}, Place{}), {grown, grown, grown}));
    }
    return out;
}

// What skin.comp does.
Shape moved(const Shape& shape, std::span<const Placement> bones) {
    Shape out{.corners = shape.corners, .triangles = shape.triangles};
    for (std::size_t i = 0; i < out.corners.size(); ++i) {
        Placement all{{}};
        for (std::size_t k = 0; k < 4; ++k) {
            for (std::size_t n = 0; n < all.m.size(); ++n) {
                all.m[n] += bones[shape.skin[i].bones[k]].m[n] * static_cast<float>(shape.skin[i].shares[k]) / 255;
            }
        }
        ShapeCorner& corner = out.corners[i];
        const Vec3 nothing = all.put({});
        const Vec3 along = all.put({corner.along[0], corner.along[1], corner.along[2]}) - nothing;
        corner.normal = unit(all.put(corner.normal) - nothing), corner.at = all.put(corner.at);
        corner.along = {along.x, along.y, along.z, corner.along[3]};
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

Placement place_of(std::size_t i) { return placement(Transform{kFar + Vec3{static_cast<float>(i % 3) * 2.2F - 2.2F, 0.4F, static_cast<float>(i / 3) * 2.4F - 1.2F}, turn_about({0, 1, 0}, static_cast<float>(i))}, kCamera.eye); }
Surface surface_of(std::size_t i) { return {.red = 0.2F + 0.1F * static_cast<float>(i), .green = 0.6F, .blue = 0.7F - 0.1F * static_cast<float>(i)}; }

Shape plate() {
    Shape out = rounded_box({6, 0.2F, 6}, 0.05F, 8);
    for (ShapeCorner& corner : out.corners) {
        corner.at.y -= 1.6F;
    }
    return out;
}

// Six rods, each with bones of its own, in one group; or as six shapes that were bent before.
void test_like_moved(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_shadows(ShadowQuality::normal);
    const Shape shape = rod();
    const ShapeHandle floor = painter.keep_shape(plate()), bends = painter.keep_shape(shape);
    const std::vector<ShapeThing> under{{placement(Transform{kFar, {}}, kCamera.eye), {0.6F, 0.6F, 0.6F}}};
    std::vector<ShapeThing> things;
    for (std::size_t i = 0; i < kThings; ++i) {
        things.push_back({place_of(i), surface_of(i)});
    }
    const auto picture = [&](std::vector<ShapeGroup> groups) {
        groups.push_back({.shape = floor, .things = under});
        painter.place_shapes(groups);
        painter.draw(kCamera, {});
        return painter.rgb();
    };
    const Picture nothing = picture({}), stiff = picture({{.shape = bends, .things = things}});
    for (const float moment : {0.0F, 1.7F, 40.0F}) {
        Bent bones;
        std::vector<ShapeGroup> each;
        std::vector<ShapeHandle> made;
        for (std::size_t i = 0; i < kThings; ++i) {
            const Bent now = bones_at(moment + static_cast<float>(i));
            bones.insert(bones.end(), now.begin(), now.end());
            made.push_back(painter.keep_shape(moved(shape, now)));
            each.push_back({.shape = made.back(), .things = {&things[i], 1}});
        }
        const Picture expected = picture(each);
        const std::size_t triangles = painter.numbers().triangles, shadows = painter.numbers().shadow_triangles;
        const Picture got = picture({{.shape = bends, .things = things, .bones = bones}});
        const Difference d = difference(got, expected), covered = difference(expected, nothing), bent = difference(expected, stiff);
        std::println("bent on the card or before: {} of {} pixels differ, by {} at most; bent and stiff differ in {}", d.pixels, covered.pixels, d.most, bent.pixels);
        CHECK(covered.pixels > 15'000 && bent.pixels > 5'000 && d.pixels <= covered.pixels / 1000);
        const std::size_t now = painter.numbers().shadow_triangles;
        std::println("into the maps of shadows go {} triangles, and {} of those bent before", now, shadows);
        // The ball round something with bones is a little larger than it has to be, so it may be drawn into one map more; never into one less.
        CHECK(painter.numbers().triangles == triangles && now >= shadows && now <= shadows + shadows / 4 && shadows > 0);
        CHECK(got == picture({{.shape = bends, .things = things, .bones = bones}}));  // the other of the two buffers
        for (const ShapeHandle one : made) {
            painter.forget_shape(one);
        }
    }
    CHECK(picture({{.shape = bends, .things = things}}) == stiff);  // without bones it stands as it was modelled
    const Bent few(kBones * kThings - 1);                            // and so it does if some are missing
    CHECK(picture({{.shape = bends, .things = things, .bones = few}}) == stiff);
}

// Over time: what bends leaves no trail, also when somebody comes, goes, or changes his place in the list.
void test_over_time(Card& card) {
    const Shape shape = rod();
    std::array<Picture, 2> both;
    for (const bool on_card : {false, true}) {
        CardPainter painter(card, kWidth, kHeight, 1);
        painter.smooth_over_time(true);
        const ShapeHandle floor = painter.keep_shape(plate()), bends = painter.keep_shape(shape);
        Shape stiff = shape;
        stiff.skin.clear();
        std::array<ShapeHandle, kThings> own{};
        for (ShapeHandle& one : own) {
            one = painter.keep_shape(stiff);
        }
        const std::vector<ShapeThing> under{{placement(Transform{kFar, {}}, kCamera.eye), {0.6F, 0.6F, 0.6F}}};
        for (int step = 0; step < 24; ++step) {
            std::vector<ShapeThing> things;
            std::vector<std::uint64_t> who;
            Bent bones;
            std::vector<ShapeGroup> groups{{.shape = floor, .things = under}};
            things.reserve(kThings), who.reserve(kThings);
            for (std::size_t k = 0; k < kThings; ++k) {
                const std::size_t i = step % 2 == 0 ? k : kThings - 1 - k;
                if (i == 2 && step > 10 && step < 15) {
                    continue;
                }
                const Bent now = bones_at(0.06F * static_cast<float>(step) + static_cast<float>(i));
                bones.insert(bones.end(), now.begin(), now.end());
                things.push_back({place_of(i), surface_of(i)}), who.push_back(i + 1);
                if (!on_card) {
                    painter.change_shape(own[i], moved(shape, now).corners);
                    groups.push_back({.shape = own[i], .things = {&things.back(), 1}, .who = {&who.back(), 1}});
                }
            }
            if (on_card) {
                groups.push_back({.shape = bends, .things = things, .who = who, .bones = bones});
            }
            painter.place_shapes(groups);
            painter.draw(kCamera, {});
        }
        both[on_card ? 1 : 0] = painter.rgb();
    }
    const Difference d = difference(both[0], both[1]);
    std::println("over time: {} pixels differ, by {} at most", d.pixels, d.most);
    CHECK(d.pixels < 60);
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
    test_like_moved(*card);
    test_over_time(*card);
}
