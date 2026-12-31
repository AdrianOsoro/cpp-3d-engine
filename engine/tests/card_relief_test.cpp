// Reliefs on the graphics card: a flat floor whose relief leans looks as one that leans itself, whichever way the picture lies on it; a level relief changes
// nothing; and what is too fine to be seen makes the floor as much rougher as it should.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;
constexpr int kWidth = 320, kHeight = 200;
using Picture = std::vector<std::uint8_t>;

// Four metres each way, and looks up; the light sees it as if its normal were `normal`. The picture's right is `right`, and its down along
// cross(up, right) * `turns`.
Shape floor(Vec3 normal, Vec3 right, float turns) {
    Shape out;
    const Vec3 down = cross({0, 1, 0}, right) * turns;
    for (const auto& [x, z] : {std::pair{-2.0F, -2.0F}, {-2.0F, 2.0F}, {2.0F, 2.0F}, {2.0F, -2.0F}}) {
        const Vec3 at{x, 0, z};
        out.corners.push_back({.at = at, .normal = normal, .texture = {dot(at, right) * 8, dot(at, down) * 8}, .along = {right.x, right.y, right.z, turns}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}
Relief everywhere(std::array<std::uint8_t, 4> point) {
    Relief out{4, 4, {}};
    for (int i = 0; i < 16; ++i) {
        out.points.insert(out.points.end(), point.begin(), point.end());
    }
    return out;
}

struct Scene {
    explicit Scene(Card& card) : painter(card, kWidth, kHeight, 1) { painter.draw_film(false); }  // what is measured here is light, and not how film shows it
    Picture picture(const Shape& shape, const Relief* relief, float rough, Vec3 from = {1.5F, 2.5F, 2.5F}) {
        const Camera camera = Camera::looking(Place{} + from, {0, 0, 0}, 30, kWidth, kHeight);
        const ShapeHandle kept = painter.keep_shape(shape);
        const TextureHandle reliefs = relief != nullptr ? painter.keep_reliefs({relief, 1}) : TextureHandle{};
        const std::vector<ShapeThing> things{{placement({}, camera.eye), {.red = 0.5F, .green = 0.4F, .blue = 0.3F, .rough = rough}}};
        const std::vector<ShapeGroup> groups{{.shape = kept, .things = things, .only_shadow = false, .textures = {}, .layer = 0, .who = {}, .reliefs = reliefs}};
        painter.place_shapes(groups);
        painter.draw(camera, {});
        Picture out = painter.rgb();
        painter.place_shapes({});
        painter.forget_shape(kept);
        if (relief != nullptr) {
            painter.forget_textures(reliefs);
        }
        return out;
    }
    CardPainter painter;
};
int furthest(const Picture& a, const Picture& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}

void test_leans(Card& card) {
    Scene scene(card);
    const Vec3 up{0, 1, 0};
    const Picture flat = scene.picture(floor(up, {1, 0, 0}, 1), nullptr, 0.5F);
    const Relief level = everywhere({128, 128, 0, 255});
    CHECK(furthest(flat, scene.picture(floor(up, {1, 0, 0}, 1), &level, 0.5F)) == 0);
    int most = 0, least = 255;
    for (const Vec3 right : {Vec3{1, 0, 0}, Vec3{0, 0, 1}, Vec3{-0.6F, 0, 0.8F}}) {
        for (const float turns : {1.0F, -1.0F}) {
            for (const auto& [across, down] : {std::pair{64, 0}, {-64, 0}, {0, 64}, {0, -64}, {40, -50}}) {
                const Relief relief = everywhere({static_cast<std::uint8_t>(128 + across), static_cast<std::uint8_t>(128 + down), 0, 255});
                const Vec3 normal = unit(up - right * (static_cast<float>(across) / 127) - cross(up, right) * (turns * static_cast<float>(down) / 127));
                const Picture leaning = scene.picture(floor(normal, right, turns), nullptr, 0.5F);
                most = std::max(most, furthest(leaning, scene.picture(floor(up, right, turns), &relief, 0.5F)));
                least = std::min(least, furthest(leaning, flat));
            }
        }
    }
    std::println("a relief that leans is off by {} of 255 at most from a floor that leans; from a level one these differ by {} at least", most, least);
    CHECK(most <= 1 && least > 10);
    const Relief smooth = everywhere({128, 128, 0, 102});  // 0.4 of the roughness
    CHECK(furthest(scene.picture(floor(up, {1, 0, 0}, 1), &smooth, 0.75F), scene.picture(floor(up, {1, 0, 0}, 1), nullptr, 0.3F)) <= 1);
}

// Points that lean to the right and to the left by turns, so many that the card has to read the smallest one.
void test_from_afar(Card& card) {
    Scene scene(card);
    constexpr int kEdge = 256, kSteep = 38;
    constexpr float kRough = 0.3F;
    Relief ridges{kEdge, kEdge, {}};
    for (int i = 0; i < kEdge * kEdge; ++i) {
        ridges.points.insert(ridges.points.end(), {static_cast<std::uint8_t>(i % 2 == 0 ? 128 + kSteep : 128 - kSteep), 128, 0, 255});
    }
    const float slope = static_cast<float>(kSteep) / 127, rough = std::pow(std::pow(kRough, 4.0F) + slope * slope, 0.25F);
    const Shape shape = floor({0, 1, 0}, {1, 0, 0}, 1);
    const Vec3 far{3, 30, 5};
    const Picture fine = scene.picture(shape, &ridges, kRough, far), even = scene.picture(shape, nullptr, rough, far), smooth = scene.picture(shape, nullptr, kRough, far);
    std::println("fine ridges on a floor of roughness {} look like {:.2f}: off by {} at most, and from the smooth one by {}", kRough, rough, furthest(fine, even), furthest(even, smooth));
    CHECK(furthest(fine, even) <= 1 && furthest(even, smooth) > 3);
}

// A corner may say nothing of where the right of its picture points to, or something that makes no sense. Then the light is that of a level surface; one
// point that is not a number would grow to a black square in the glow.
void test_no_direction(Card& card) {
    Scene scene(card);
    const Vec3 up{0, 1, 0};
    const Picture level = scene.picture(floor(up, {1, 0, 0}, 1), nullptr, 0.5F);
    for (const Vec3 along : {Vec3{0, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
        Shape shape = floor(up, {1, 0, 0}, 1);
        for (auto& corner : shape.corners) {
            corner.along = {along.x, along.y, along.z, 1};
        }
        const int off = furthest(level, scene.picture(shape, nullptr, 0.5F));
        std::println("a picture whose right points to {} {} {}: off by {} at most", along.x, along.y, along.z, off);
        CHECK(off <= 1);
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
    test_leans(*card);
    test_from_afar(*card);
    test_no_direction(*card);
}
