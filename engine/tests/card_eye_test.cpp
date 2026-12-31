// The eye on the graphics card: it opens as far as view/eye.hpp says, gets there without a jump or a tremble, and nothing can blind it.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/eye.hpp"
#include "engine/view/tone.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 512, kHeight = 320;
using Picture = std::vector<std::uint8_t>;

Daylight brighter(float times) {  // the same day with more light or less
    Daylight day = afternoon();
    day.sun_light = day.sun_light * times;
    for (Vec3& sky : day.sky_light) {
        sky = sky * times;
    }
    for (std::array<float, 4>& sky : day.sky) {
        for (float& part : sky) {
            part *= times;
        }
    }
    return day;
}
double mean(const Picture& picture) {
    double sum = 0;
    for (const std::uint8_t part : picture) {
        sum += part;
    }
    return sum / static_cast<double>(picture.size());
}
double difference(const Picture& a, const Picture& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}

// A few balls before the sky, one of them dark and one that shines.
struct Scene {
    explicit Scene(Card& card) : painter(card, kWidth, kHeight, 1), shape(painter.keep_shape(ball(32))) { shine(1); }
    void shine(float light) {
        things.clear();
        for (int i = 0; i < 5; ++i) {
            const float grey = i % 2 == 0 ? 0.03F : 0.6F;
            things.push_back({.at = sized(placement(Transform{{-6.0 + 3 * i, -1, -9}, {}}, {}), {1.4F, 1.4F, 1.4F}), .surface = {.red = grey, .green = grey, .blue = grey, .shines = {i == 1 ? light : 0, 0, 0}}});
        }
    }
    Picture look(double seconds = 0) {
        groups = {{{.shape = shape, .things = things}}};
        painter.place_shapes(groups);
        painter.let_pass(seconds);
        painter.draw(Camera::looking({}, {0, 1, -10}, 70, kWidth, kHeight), {});
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle shape;
    std::vector<ShapeThing> things;
    std::array<ShapeGroup, 1> groups;
};

// Smaller in the same way as glow_down.frag: each new pixel is the mean of 4 x 4, which lie `step` times as close together.
std::vector<double> smaller(const std::vector<double>& from, int& wide, int& high, int step) {
    const int w = wide / step, h = high / step;
    std::vector<double> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            double sum = 0;
            for (int k = 0; k < 16; ++k) {
                const int column = std::clamp(x * step + step / 2 - 2 + k % 4, 0, wide - 1), row = std::clamp(y * step + step / 2 - 2 + k / 4, 0, high - 1);
                sum += from[static_cast<std::size_t>(row) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(column)];
            }
            out[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] = sum / 16;
        }
    }
    wide = w;
    high = h;
    return out;
}

// The middle brightness times exposure, reckoned here from pictures of the scene without an eye. Two of them: from a dark one what is bright, for
// there nothing is pressed together at the upper end, and from a bright one what is dark, for it has more steps there.
float middle_of(Scene& scene, const Daylight& day) {
    scene.painter.adapt_eye({});
    std::array<Picture, 2> seen;
    const std::array<float, 2> exposures{0.4F / day.sun_light.y, 6 / day.sun_light.y};
    for (std::size_t k = 0; k < 2; ++k) {
        Daylight other = day;
        other.exposure = exposures[k];
        scene.painter.use_daylight(other);
        seen[k] = scene.look();
    }
    std::vector<double> light;
    for (std::size_t i = 0; i < seen[0].size(); i += 3) {
        const std::size_t k = std::max({seen[1][i], seen[1][i + 1], seen[1][i + 2]}) < 200 ? 1 : 0;
        const auto part = [&](std::size_t channel) { return static_cast<float>(seen[k][i + channel]) / 255; };
        light.push_back(static_cast<double>(dot({0.2126F, 0.7152F, 0.0722F}, to_light({part(0), part(1), part(2)}, exposures[k])) * day.exposure));
    }
    int wide = kWidth, high = kHeight;
    for (const int step : {4, 2, 2, 2}) {
        light = smaller(light, wide, high, step);
    }
    double sum = 0;
    for (int y = 0; y < high; y += 2) {
        for (int x = 0; x < wide; x += 2) {
            const auto at = [&](int column, int row) { return light[static_cast<std::size_t>(row) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(column)]; };
            sum += std::log2((at(x, y) + at(x + 1, y) + at(x, y + 1) + at(x + 1, y + 1)) / 4);
        }
    }
    return static_cast<float>(std::exp2(sum / (wide * high / 4)));
}

void test_as_far_as_it_should(Card& card) {
    const EyeRules eye;
    Scene scene(card);
    for (const float times : {1.0F, 0.3F, 0.1F, 4.0F}) {
        const Daylight day = brighter(times);
        const float middle = middle_of(scene, day), wanted = eye_wants(eye, middle);
        scene.painter.use_daylight(day);
        const Picture bare = scene.look();
        scene.painter.adapt_eye(eye);
        const Picture seen = scene.look();
        Daylight by_hand = day;
        by_hand.exposure *= wanted;
        scene.painter.adapt_eye({});
        scene.painter.use_daylight(by_hand);
        const Picture expected = scene.look();
        std::println("light x {}: middle {:.3f}, the eye should make it x {:.3f}. Mean {:.1f} without it, {:.1f} with it, {:.1f} expected; {:.2f} of 255 between the two", times, middle, wanted, mean(bare), mean(seen), mean(expected), difference(seen, expected));
        CHECK(difference(seen, expected) < 2);
        CHECK(std::abs(times - 1) < 0.01F || difference(bare, expected) > 8);
    }
}

void test_way_there(Card& card) {
    Scene scene(card);
    scene.painter.adapt_eye(EyeRules{});
    scene.painter.use_daylight(brighter(1));
    const Picture day = scene.look();
    CHECK(scene.look(0.5) == day);  // nothing changes, nothing moves
    scene.painter.use_daylight(brighter(0.1F));
    double last = mean(scene.look(1e-3));
    const double dark = last;
    double most = 0;
    for (int i = 0; i < 600; ++i) {
        const double now = mean(scene.look(1.0 / 60));
        CHECK(now >= last - 1e-9);  // only ever brighter
        most = std::max(most, now - last);
        last = now;
    }
    const Picture settled = scene.look(1.0 / 60);
    for (int i = 0; i < 30; ++i) {
        CHECK(scene.look(1.0 / 60) == settled);
    }
    std::println("into the dark: from {:.1f} to {:.1f}, at most {:.2f} in one picture, and then not a hair any more", dark, last, most);
    CHECK(last > dark + 20 && most < 3);
    // Another place in the world, as in a film: the eye is used to it at once.
    scene.painter.use_daylight(brighter(1));
    scene.painter.forget_pictures();
    CHECK(scene.look(1.0 / 60) == day);
    // As fast with few pictures a second as with many.
    std::array<Picture, 2> after;
    for (std::size_t k = 0; k < 2; ++k) {
        scene.painter.use_daylight(brighter(1));
        scene.painter.forget_pictures();
        scene.look();
        scene.painter.use_daylight(brighter(0.1F));
        const int many = k == 0 ? 8 : 100;
        for (int i = 0; i < many; ++i) {
            after[k] = scene.look(1.0 / many);
        }
    }
    std::println("a second later, in 8 pictures or in 100: {:.3f} of 255 apart", difference(after[0], after[1]));
    CHECK(difference(after[0], after[1]) < 0.5 && difference(after[0], settled) > 3);
}

void test_nothing_blinds_it(Card& card) {
    Scene scene(card);
    scene.painter.use_daylight(brighter(1));
    const Picture bare = scene.look();
    scene.painter.adapt_eye(EyeRules{});
    const Picture good = scene.look();
    scene.painter.draw_glow(true);
    const Picture glowing = scene.look();
    scene.painter.draw_glow(false);
    CHECK(scene.look() == good && glowing != good);
    for (const float bad : {1e30F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        scene.shine(bad);
        scene.look(0.1);
        scene.shine(1);
        for (int i = 0; i < 100; ++i) {
            scene.look(0.1);
        }
        CHECK(difference(scene.look(0.1), good) < 0.1);
    }
    scene.painter.resize(64, 40);  // so small that 1/32 of it is a pixel or two
    scene.look(0.1);
    scene.painter.resize(kWidth, kHeight);
    scene.painter.forget_pictures();
    CHECK(scene.look() == good);
    scene.painter.adapt_eye({});
    CHECK(scene.look() == bare);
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
    test_as_far_as_it_should(*card);
    test_way_there(*card);
    test_nothing_blinds_it(*card);
}
