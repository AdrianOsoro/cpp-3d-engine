// The edge of a shadow is as wide as the sun's disc makes it: the further away what throws it is, the wider. The slow renderer knows how much of the disc each
// point of the ground sees, for it sends many rays to all of it. The card is held against that, under poles, fences and roofs at several heights.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/sun_view.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 240, kHeight = 160;
constexpr int kPaths = kWatched ? 16 : 256;
constexpr float kWhite = 0.8F;  // of the floor

Daylight only_sun(Vec3 to_sun) {
    Daylight day = afternoon();
    day.to_sun = to_sun;
    day.sun_light = {1, 1, 1};
    std::ranges::fill(day.sky_light, Vec3{});
    std::ranges::fill(day.sky, std::array<float, 4>{});
    day.haze_metres = 1e9F;
    day.exposure = 1;
    soften(day);
    return day;
}

struct Box {
    Place at;
    Vec3 half;
    float turn = 0;  // about a line that stands upright
};
struct Case {
    std::string name;
    std::vector<Box> boxes;
    Place looks_at;  // on the floor, which lies at 0
    double above = 3;  // of the eye
};
using Lit = std::vector<float>;  // how much of the sun each pixel of the floor sees; below 0: it shows something else

bool sees_box(const Box& box, Place from, Vec3 way) {
    const Quat back_turn = back(turn_about({0, 1, 0}, box.turn));
    const Vec3 start = turned(back_turn, from - box.at), along = turned(back_turn, way);
    float first = 0, last = 1e9F;
    for (const auto& [at, by, half] : {std::array{start.x, along.x, box.half.x}, std::array{start.y, along.y, box.half.y}, std::array{start.z, along.z, box.half.z}}) {
        const float a = (-half - 0.02F - at) / by, b = (half + 0.02F - at) / by;
        first = std::max(first, std::min(a, b)), last = std::min(last, std::max(a, b));
    }
    return first < last;
}

struct Stage {
    Stage(Card& card, const Daylight& light) : painter(card, kWidth, kHeight, 1), box(painter.keep_shape(rounded_box({1, 1, 1}, 0.0001F, 4))), slow(jobs, {.paths = kPaths, .longest = 1}), day(std::make_shared<Daylight>(light)), slow_box(slow.keep(rounded_box({1, 1, 1}, 0.0001F, 4))) {
        painter.draw_film(false);
        painter.draw_clouds(false, Clouds::at_once);
        painter.use_daylight(light);
        painter.draw_shadows(ShadowQuality::normal);
        white = slow.keep(SurfaceMaterial{.surface = {.red = kWhite, .green = kWhite, .blue = kWhite, .rough = 1}});
        black = slow.keep(SurfaceMaterial{.surface = {.red = 0, .green = 0, .blue = 0, .rough = 1, .metal = 1}});
    }
    static Camera camera_of(const Case& now) { return Camera::looking({now.looks_at.x + 0.01, now.above, now.looks_at.z + 0.6}, now.looks_at, 55, kWidth, kHeight); }

    // Of a picture as the card shows it, or of the light itself.
    template <typename LightAt>
    Lit share_of(const Case& now, const LightAt& light_at, const LightAt& open) const {
        const Camera camera = camera_of(now);
        Lit lit;
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const float right = ((static_cast<float>(x) + 0.5F) * 2 / kWidth - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) * 2 / kHeight) * camera.half_height;
                const Vec3 way = camera.forward + camera.right * right + camera.up * up;
                const bool covered = std::ranges::any_of(now.boxes, [&](const Box& one) { return sees_box(one, camera.eye, way); });
                const auto i = static_cast<std::size_t>(y * kWidth + x);
                lit.push_back(covered ? -1 : light_at[i] / open[i]);
            }
        }
        return lit;
    }

    std::vector<float> card_light(const Case& now, bool soft, bool stays, bool with_boxes, bool over_time = false) {
        painter.smooth_over_time(over_time);
        const Camera camera = camera_of(now);
        const std::array<ShapeThing, 1> floor{{{.at = sized(placement({{0, -0.5, 0}, {}}, camera.eye), {300, 0.5F, 300}), .surface = {.red = kWhite, .green = kWhite, .blue = kWhite, .rough = 1}}}};
        std::vector<ShapeThing> things;
        if (with_boxes) {
            for (const Box& one : now.boxes) {
                things.push_back({.at = sized(placement({one.at, turn_about({0, 1, 0}, one.turn)}, camera.eye), one.half), .surface = {.red = 0, .green = 0, .blue = 0, .rough = 1}});
            }
        }
        painter.soften_shadows(soft);
        ++numbers;
        for (int i = 0; i < (over_time ? 60 : 12); ++i) {  // until the maps of what stays are all there
            painter.place_shapes(std::array{ShapeGroup{.shape = box, .things = floor, .stays = numbers}, ShapeGroup{.shape = box, .things = things, .stays = stays ? numbers : 0}});
            painter.draw(camera, {});
        }
        const std::vector<std::uint8_t> picture = painter.rgb();
        std::vector<float> light;
        for (std::size_t i = 1; i < picture.size(); i += 3) {
            const float s = static_cast<float>(picture[i]) / 255;
            light.push_back(s <= 0.04045F ? s / 12.92F : std::pow((s + 0.055F) / 1.055F, 2.4F));
        }
        return light;
    }
    Lit on_card(const Case& now, bool soft, bool stays, bool over_time = false) { return share_of(now, card_light(now, soft, stays, true, over_time), card_light(now, soft, stays, false, over_time)); }

    std::vector<float> slow_light(const Case& now, bool with_boxes) {
        Snapshot snapshot;
        snapshot.day = day;
        snapshot.add({.at = {0, -0.5, 0}, .size = {300, 0.5F, 300}, .mesh = slow_box, .material = white});
        for (const Box& one : now.boxes) {
            if (with_boxes) {
                snapshot.add({.at = one.at, .turn = turn_about({0, 1, 0}, one.turn), .size = one.half, .mesh = slow_box, .material = black});
            }
        }
        const View view{.camera = camera_of(now), .width = kWidth, .height = kHeight};
        slow.draw(snapshot, {&view, 1});
        std::vector<float> light;
        for (const Vec3 one : slow.picture(view.id).light.pixels) {
            light.push_back(one.y);
        }
        return light;
    }
    Lit truth(const Case& now) { return share_of(now, slow_light(now, true), slow_light(now, false)); }

    Jobs jobs;
    CardPainter painter;
    ShapeHandle box;
    still::StillRenderer slow;
    std::shared_ptr<const Daylight> day;
    MeshId slow_box;
    std::uint64_t numbers = 1;
    MaterialId white, black;
};

// How far off they are, over all pixels where either is neither wholly lit nor wholly dark.
struct Off {
    double mean = 0, worst = 0;
    int pixels = 0;
};
Off off(const Lit& is, const Lit& should, const Lit& hard) {
    Off out;
    for (std::size_t i = 0; i < is.size(); ++i) {
        if (should[i] < 0 || (should[i] > 0.99F && hard[i] > 0.99F) || (should[i] < 0.01F && hard[i] < 0.01F)) {
            continue;
        }
        const double by = std::abs(static_cast<double>(is[i]) - static_cast<double>(should[i]));
        out.mean += by, out.worst = std::max(out.worst, by), ++out.pixels;
    }
    out.mean /= std::max(out.pixels, 1);
    return out;
}

std::vector<Case> cases(Vec3 to_sun) {
    std::vector<Case> all;
    const auto shadow = [&](double high) { return Place{-static_cast<double>(to_sun.x / to_sun.y) * high, 0, -static_cast<double>(to_sun.z / to_sun.y) * high}; };
    for (const double high : {0.5, 2.0, 5.0, 10.0, 20.0, 50.0}) {  // a pole, looked at where the shadow of this height lies
        all.push_back({std::format("a pole, {} m up", high), {{{0, 30, 0}, {0.08F, 30, 0.08F}, 0.4F}}, shadow(high)});
    }
    for (const double high : {1.5, 6.0, 20.0}) {
        Case fence{std::format("a fence {} m up", high), {}, shadow(high), std::min(3.0, high * 0.8)};
        for (int i = -20; i <= 20; ++i) {
            fence.boxes.push_back({{i * 0.12 * std::cos(0.3), high, -i * 0.12 * std::sin(0.3)}, {0.02F, 0.5F, 0.02F}, 0.3F});
        }
        fence.boxes.push_back({{0, high + 0.5, 0}, {2.5F, 0.03F, 0.03F}, 0.3F});
        all.push_back(std::move(fence));
    }
    for (const double high : {4.0, 15.0, 50.0, 120.0}) {  // the edge of a roof
        const Place edge = shadow(high);
        // Its edge goes through the middle of the picture.
        all.push_back({std::format("a roof {} m up", high), {{{-5.0 * std::cos(0.2), high, 5.0 * std::sin(0.2)}, {5, 0.1F, 8}, 0.2F}}, edge});
    }
    return all;
}

void test_against_the_truth(Card& card) {
    for (const Vec3 to_sun : {unit({-0.55F, 0.85F, -0.62F}), unit({0.7F, 0.75F, 0.15F})}) {
        Stage stage(card, only_sun(to_sun));
        for (const Case& now : cases(to_sun)) {
            const Lit truth = stage.truth(now);
            for (const bool stays : {false, true}) {
                const Lit hard = stage.on_card(now, false, stays), soft = stage.on_card(now, true, stays), mixed = stage.on_card(now, true, stays, true);
                if (const char* const to = std::getenv("SOFT_PICTURES")) {  // TEMPORARY
                    static int number = 0;
                    std::FILE* const file = std::fopen(std::format("{}/{:03}.pgm", to, number++).c_str(), "wb");
                    std::println(file, "P5 {} {} 255", 4 * kWidth, kHeight);
                    for (int y = 0; y < kHeight; ++y) {
                        for (const Lit* const one : {&truth, &hard, &soft, &mixed}) {
                            for (int x = 0; x < kWidth; ++x) {
                                std::fputc(static_cast<int>(std::clamp((*one)[static_cast<std::size_t>(y * kWidth + x)], 0.0F, 1.0F) * 255), file);
                            }
                        }
                    }
                    std::fclose(file);
                }
                const Off before = off(hard, truth, hard), after = off(soft, truth, hard), smooth = off(mixed, truth, hard);
                std::println("{:22} {}: {:5} pixels, off by {:.3f} before, {:.3f} now, {:.3f} over time; at most {:.2f} before, {:.2f} now, {:.2f} over time", now.name, stays ? "stays" : "moves", before.pixels, before.mean, after.mean, smooth.mean, before.worst, after.worst, smooth.worst);
            }
        }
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
    test_against_the_truth(*card);
}
