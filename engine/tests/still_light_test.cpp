// The slow renderer's pictures against what can be reckoned with pen and paper.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <print>
#include <variant>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/still/colours.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/packed_texture.hpp"

using namespace engine;
using namespace engine::still;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr int kLess = kWatched ? 16 : 1;  // so many times fewer paths

Surface white() { return {.red = 1, .green = 1, .blue = 1, .rough = 1}; }
Surface grey(float part) { return {.red = part, .green = part, .blue = part, .rough = 1}; }

// A surface that sends back exactly what arrives in every direction alike, for sums with pen and paper: nothing mirrors on it.
SurfaceMaterial chalk(float part) {
    SurfaceMaterial out{.surface = grey(part)};
    out.maps.emplace();
    out.maps->metal = 0, out.maps->specular = 0;
    return out;
}

Shape plate(float half) {  // looks up, and is seen only from there
    Shape out;
    for (const auto& [x, z] : {std::pair{-half, -half}, {-half, half}, {half, half}, {half, -half}}) {
        out.corners.push_back({.at = {x, 0, z}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}
Shape box(float half) {  // closed, looks out
    Shape out;
    for (int axis = 0; axis < 3; ++axis) {
        for (const float side : {-1.0F, 1.0F}) {
            const Vec3 n{axis == 0 ? side : 0, axis == 1 ? side : 0, axis == 2 ? side : 0}, a{n.y, n.z, n.x}, b = cross(n, a);
            const auto first = static_cast<std::uint32_t>(out.corners.size());
            for (const auto& [u, v] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
                out.corners.push_back({.at = (n + a * u + b * v) * half, .normal = n});
            }
            for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) {
                out.triangles.push_back(first + i);
            }
        }
    }
    return out;
}

Daylight night() {
    Daylight day = afternoon();
    day.sun_light = {}, day.sky_light = {}, day.sky.assign(day.sky.size(), {}), day.soft.assign(day.soft.size(), {});
    day.haze_metres = INFINITY, day.glowing = 1;
    return day;
}

View looking(Place from, Place to, float degrees, int edge = 16) { return {.id = ViewId{1}, .camera = Camera::looking(from, to, degrees, edge, edge), .width = edge, .height = edge, .exposure = {}}; }

Vec3 mean_of(const Light& light) {
    Vec3 sum{};
    for (const Vec3 one : light.pixels) {
        sum = sum + one;
    }
    return sum * (1.0F / static_cast<float>(light.pixels.size()));
}

struct Scene {
    explicit Scene(Jobs& jobs, const Rules& rules, const Daylight& day = night()) : renderer(jobs, rules) { snapshot.day = std::make_shared<Daylight>(day); }
    void add(const Shape& shape, const SurfaceMaterial& material, Place at = {}, Quat turn = {}) { snapshot.add({.at = at, .turn = turn, .mesh = renderer.keep(shape), .material = renderer.keep(material)}); }
    const Still& draw(const View& view) {
        renderer.draw(snapshot, std::array{view});
        return renderer.picture(view.id);
    }
    StillRenderer renderer;
    Snapshot snapshot;
};

// A ball in light from everywhere: if it is white, nobody sees it.
void white_furnace(Jobs& jobs) {
    float worst = 0;
    const auto try_it = [&](const char* name, const Shape& shape, const SurfaceMaterial& material, float limit) {
        Scene scene(jobs, {.paths = 512 / kLess, .even_light = kWhole});
        scene.add(shape, material);
        const Still& still = scene.draw(looking({0, 0, 4}, {}, 40));
        const float off = mean_of(still.light).x - 1;
        std::println("white furnace, {}: {:+.4f}", name, off);
        CHECK(std::abs(off) < limit);
        worst = std::max(worst, std::abs(off));
    };
    try_it("dull", ball(32), {.surface = white()}, 0.005F);
    try_it("half rough", ball(32), {.surface = {.red = 1, .green = 1, .blue = 1, .rough = 0.5F}}, 0.005F);
    try_it("metal", ball(32), {.surface = {.red = 1, .green = 1, .blue = 1, .rough = 0.3F, .metal = 1}}, 0.005F);
    try_it("glass", ball(32), {.surface = {.red = 1, .green = 1, .blue = 1, .rough = 0, .clear = 1}}, 0.01F);
    try_it("box of glass", box(1), {.surface = {.red = 1, .green = 1, .blue = 1, .rough = 0, .clear = 1}}, 0.01F);
}

// A closed room in the full sun. Every ray that slips through between two triangles would be seen.
void closed_room_is_dark(Jobs& jobs) {
    Daylight day = afternoon();
    for (const auto& [name, shape] : {std::pair{"box", box(2)}, {"ball", ball(48)}}) {
        Scene scene(jobs, {.paths = 256 / kLess}, day);
        scene.add(shape, {.surface = grey(0.8F)});
        const Still& still = scene.draw(looking({0.1, 0.2, 0}, {1, 0.3, 0.2}, 120, 64));
        float brightest = 0;
        int lit = 0;
        for (const Vec3 one : still.light.pixels) {
            brightest = std::max(brightest, most(one)), lit += is_dark(one) ? 0 : 1;
        }
        std::println("closed {} in the sun: {} of {} pixels lit, {} paths each, the brightest {}, the mean {:.2e}", name, lit, still.light.pixels.size(), 256 / kLess, brightest, mean(mean_of(still.light)));
        CHECK(mean(mean_of(still.light)) < 1e-5F);
    }
}

void lamp_gives_250_lux(Jobs& jobs) {
    // 1,000 candela: what the measure of Daylight says is that divided by pi. At 2 m it makes 1,000 / 4 lux, and white chalk sends 250 / pi.
    Scene scene(jobs, {.paths = 256 / kLess});
    scene.add(plate(5), chalk(1));
    scene.snapshot.add(Lamp{.at = {0, 2, 0}, .light = kWhole * (1000 / kPi), .reach = 50, .body = 0.01F});
    const float lux = mean_of(scene.draw(looking({0.5, 1, 0}, {}, 0.5F)).light).x * kPi;
    std::println("a lamp of 1,000 cd, 2 m away: {:.2f} lux (250)", lux);
    CHECK(std::abs(lux - 250) < 0.5F);
}

// A large ball that glows, above a plate, asked as a lamp and met as triangles. Both make pi L (r / d)^2 straight below.
void ball_of_light(Jobs& jobs) {
    for (const float radius : {0.2F, 0.5F, 1.0F}) {
        const float far = 2, should = (radius / far) * (radius / far);
        for (const bool as_lamp : {true, false}) {
            Scene scene(jobs, {.paths = (as_lamp ? 1024 : 4096) / kLess});
            scene.add(plate(5), chalk(1));
            if (as_lamp) {
                scene.snapshot.add(Lamp{.at = {0, far, 0}, .light = kWhole * (radius * radius), .reach = 50, .body = radius});
            } else {
                scene.snapshot.add({.at = {0, far, 0}, .size = kWhole * radius, .mesh = scene.renderer.keep(ball(64)), .material = scene.renderer.keep({.surface = {.red = 0, .green = 0, .blue = 0, .shines = {1, 1, 1}}})});
            }
            const float got = mean_of(scene.draw(looking({0.5, 0.5, 0}, {}, 0.2F)).light).x;
            std::println("ball of radius {} at 2 m, {}: {:.5f} of pi L, should be {:.5f} ({:+.2f} %)", radius, as_lamp ? "a lamp" : "triangles", got, should, 100 * (got / should - 1));
            CHECK(std::abs(got / should - 1) < (as_lamp ? 0.005F : 0.015F));  // 64 parts round are a ball 0.3 % too small
        }
    }
}

// A lamp in the middle of a hollow ball: what arrives at each point is I / r^2 directly and as much again for each time that the walls send it on.
void room_of_light(Jobs& jobs) {
    for (const float part : {0.3F, 0.8F}) {
        Scene scene(jobs, {.paths = 1024 / kLess});
        scene.add(ball(64), chalk(part));
        scene.snapshot.add(Lamp{.at = {}, .light = kWhole, .reach = 50, .body = 0.02F});
        const float got = mean_of(scene.draw(looking({0.1, 0.1, 0}, {1, 0.5, 0.3}, 60)).light).x, should = part / (1 - part);
        std::println("hollow ball that sends back {}: {:.4f}, should be {:.4f} ({:+.2f} %)", part, got, should, 100 * (got / should - 1));
        CHECK(std::abs(got / should - 1) < 0.01F);
    }
}

void day_is_as_daylight_says(Jobs& jobs) {
    Daylight day = afternoon();
    day.haze_metres = INFINITY;
    Scene scene(jobs, {.paths = 1024 / kLess}, day);
    scene.add(plate(5), chalk(1));
    const Vec3 got = mean_of(scene.draw(looking({0.5, 1, 0}, {}, 0.5F)).light), should = day.sun_light * day.to_sun.y + day.sky_light[2];
    std::println("open ground by day: {:.4f} {:.4f} {:.4f}, should be {:.4f} {:.4f} {:.4f}", got.x, got.y, got.z, should.x, should.y, should.z);
    CHECK(length(got - should) / length(should) < 0.02F);
}

void window_mirrors_both_surfaces(Jobs& jobs) {
    // Light from everywhere, and a pane that is black behind: what one sees is what it mirrors.
    Scene scene(jobs, {.paths = 1024 / kLess, .even_light = kWhole});
    scene.add(plate(5), {.surface = {.red = 0, .green = 0, .blue = 0, .rough = 0, .clear = 1}});
    scene.add(box(5), {.surface = {.red = 0, .green = 0, .blue = 0, .rough = 1, .shines = {1e-6F, 1e-6F, 1e-6F}}}, {0, -5.01, 0});
    const float got = mean_of(scene.draw(looking({0.01, 1, 0}, {}, 0.5F)).light).x;
    std::println("a window mirrors {:.4f} straight on (0.0769)", got);
    CHECK(std::abs(got - 0.0769F) < 0.003F);
}

Still small_scene(Jobs& jobs, int paths, std::uint32_t seed) {
    Scene scene(jobs, {.paths = paths, .seed = seed}, afternoon());
    scene.add(plate(20), {.surface = grey(0.5F)});
    scene.add(ball(24), {.surface = {.red = 0.9F, .green = 0.6F, .blue = 0.2F, .rough = 0.3F, .metal = 1}}, {-1.1, 1, 0});
    scene.add(box(0.8F), {.surface = {.red = 0.7F, .green = 0.2F, .blue = 0.1F, .rough = 0.6F}}, {1, 0.8, 0});
    scene.snapshot.add(Lamp{.at = {0, 1.5, 1.5}, .light = {2, 1.5F, 1}});
    return scene.draw(looking({0, 2, 5}, {0, 0.8, 0}, 50, 48));
}

// Real chance: twice as many paths, 1.41 times less grain. These numbers, that lie evenly, do no worse.
void error_falls(Jobs& jobs) {
    const Light truth = small_scene(jobs, 4096 / kLess, 99).light;
    const auto error = [&](int paths) {
        double sum = 0;
        for (std::uint32_t seed = 1; seed <= 4; ++seed) {
            const Light one = small_scene(jobs, paths, seed).light;
            for (std::size_t i = 0; i < one.pixels.size(); ++i) {
                const Vec3 off = one.pixels[i] - truth.pixels[i];
                sum += static_cast<double>(dot(off, off)) / static_cast<double>(4 * one.pixels.size());
            }
        }
        return std::sqrt(sum);
    };
    const double few = error(16), more = error(64), many = error(256);
    std::println("error with 16, 64, 256 paths: {:.5f} {:.5f} {:.5f}: falls with paths to the power {:.2f} (real chance: 0.50)", few, more, many, std::log(few / many) / std::log(16.0));
    CHECK(few / many > (kWatched ? 2 : 3.6));  // 4 for real chance
}

void threads_change_nothing() {
    Jobs one(1), eight(8);
    const Light a = small_scene(one, 16, 7).light, b = small_scene(eight, 16, 7).light, c = small_scene(eight, 16, 8).light;
    CHECK(a.pixels == b.pixels && shown(a, 1) == shown(b, 1));
    CHECK(a.pixels != c.pixels);
    std::println("the same {} floats with 1 and 8 threads", 3 * a.pixels.size());
}

void names_what_is_missing(Jobs& jobs) {
    Scene scene(jobs, {.paths = 1});
    scene.add(ball(8), {.surface = white()});
    const View view = looking({0, 0, 4}, {}, 40);
    const std::size_t always = scene.draw(view).left_out.size();
    scene.snapshot.add(Puff{.at = {0, 0, 1}});
    CHECK(always == always_left_out().size() && scene.draw(view).left_out.size() == always + 1);
    CHECK(throws<std::invalid_argument>([&] { trace(World{}, Beyond(night()), view.camera, 0, 5, {}, jobs); }));
}

// It draws every thing whole and reads no packed picture: given either, it shows what it shows of the thing without levels and of the same picture unpacked.
void levels_and_packed_pictures(Jobs& jobs) {
    Image colours{16, 16, std::vector<std::uint8_t>(1024)}, other = colours;
    for (std::size_t i = 0; i < colours.rgba.size(); ++i) {
        colours.rgba[i] = static_cast<std::uint8_t>(i % 4 == 3 ? 255 : 40 + i / 8), other.rgba[i] = static_cast<std::uint8_t>(i % 4 == 3 ? 255 : 220 - i / 8);
    }
    const PackedTexture packed = packed_texture(colours, jobs), to = packed_texture(other, jobs);
    Shape shape = plate(1);
    for (ShapeCorner& corner : shape.corners) {
        corner.texture = {corner.at.x / 2 + 0.5F, corner.at.z / 2 + 0.5F};
    }
    const ShapeLevels levels{.triangles = {0, 1, 2}, .levels = {{.first = 0, .count = 3, .error = 0.001F, .seen = 0.001F}}, .middle = {}, .half = {1, 0, 1}};
    const auto seen = [&](bool as_it_came, bool changed) {
        Scene scene(jobs, {.paths = 4, .even_light = kWhole});
        StillRenderer& by = scene.renderer;
        const TextureId colour = as_it_came ? by.keep(packed) : by.keep(std::get<Image>(plain(packed)));
        if (changed) {
            as_it_came ? by.change(colour, to) : by.change(colour, std::get<Image>(plain(to)));
        }
        SurfaceMaterial material{.surface = white()};
        material.colour = colour;
        scene.snapshot.add({.at = {}, .mesh = as_it_came ? by.keep(shape, levels) : by.keep(shape), .material = by.keep(material)});
        return scene.draw(looking({0, 3, 0.01}, {}, 30)).light.pixels;
    };
    const auto before = seen(true, false), after = seen(true, true);
    CHECK(before == seen(false, false) && after == seen(false, true) && before != after);
}

// What one view does not see throws its shadow all the same, and what throws none is not there for it at all. As on the card: see Instance::shown_to.
void each_view_sees_its_own(Jobs& jobs) {
    constexpr ViewMask kMine = 1, kYours = 2;
    enum class Ball : std::uint8_t { none, plain, without_shadow, and_stand_in };
    const auto seen = [&](Ball what, ViewMask shown_to, Place from, Place to) {
        Scene scene(jobs, {.paths = 32 / kLess}, afternoon());
        scene.add(plate(20), {.surface = grey(0.5F)}, {0, -1, 0});
        if (what != Ball::none) {
            const MeshId round = scene.renderer.keep(ball(16));
            scene.snapshot.add({.at = {}, .mesh = round, .no_shadow = what != Ball::plain, .shown_to = shown_to});
            if (what == Ball::and_stand_in) {
                scene.snapshot.add({.at = {}, .mesh = round, .only_shadow = true});
            }
        }
        View view = looking(from, to, 60);
        view.sees = kMine;
        return scene.draw(view).light.pixels;
    };
    const Place above{0, 6, 0.1}, far{0, 0, 6}, up{0, 3.5, 0};  // up: the ball is in it and the ground is not
    CHECK(seen(Ball::plain, kYours, far, up) == seen(Ball::none, kYours, far, up) && seen(Ball::plain, kMine, far, {}) != seen(Ball::plain, kYours, far, {}));
    const auto hidden = seen(Ball::plain, kYours, above, {});
    CHECK(hidden != seen(Ball::none, kYours, above, {}) && hidden != seen(Ball::plain, kMine, above, {}));  // there is its shadow, and not itself
    CHECK(seen(Ball::and_stand_in, kYours, above, {}) == hidden);
    CHECK(seen(Ball::without_shadow, kYours, above, {}) == seen(Ball::none, kYours, above, {}));
}

}  // namespace

int main() {
    Jobs jobs;
    lamp_gives_250_lux(jobs);
    ball_of_light(jobs);
    room_of_light(jobs);
    window_mirrors_both_surfaces(jobs);
    day_is_as_daylight_says(jobs);
    closed_room_is_dark(jobs);
    white_furnace(jobs);
    levels_and_packed_pictures(jobs);
    each_view_sees_its_own(jobs);
    threads_change_nothing();
    names_what_is_missing(jobs);
    error_falls(jobs);
}
