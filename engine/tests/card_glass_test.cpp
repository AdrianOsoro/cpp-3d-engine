// Glass and varnish on the graphics card: what lies behind a pane shows through it, what it mirrors stays bright however clear it is, it throws no shadow,
// several panes hide each other the same in whatever order they are given, and varnish mirrors over a paint that does not.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/surface.hpp"
#include "engine/view/tone.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 480, kHeight = 300;
using Picture = std::vector<std::uint8_t>;
struct Spot {
    float red = 0, green = 0, blue = 0;
    float all() const { return red + green + blue; }
};

// The mean of a few pixels round a place, which is given in parts of the picture.
Spot spot(const Picture& picture, float across, float down) {
    Spot out;
    const int x = static_cast<int>(across * kWidth), y = static_cast<int>(down * kHeight);
    for (int dy = -3; dy <= 3; ++dy) {
        for (int dx = -3; dx <= 3; ++dx) {
            const std::size_t i = static_cast<std::size_t>((y + dy) * kWidth + x + dx) * 3;
            out.red += static_cast<float>(picture[i]) / 49, out.green += static_cast<float>(picture[i + 1]) / 49, out.blue += static_cast<float>(picture[i + 2]) / 49;
        }
    }
    return out;
}
float brightest_in_the_middle(const Picture& picture) {  // within 60 pixels, all of them on the ball
    float most = 0;
    for (int y = kHeight / 2 - 60; y < kHeight / 2 + 60; ++y) {
        for (int x = kWidth / 2 - 60; x < kWidth / 2 + 60; ++x) {
            const std::size_t i = static_cast<std::size_t>(y * kWidth + x) * 3;
            const bool on_ball = std::hypot(x - kWidth / 2, y - kHeight / 2) < 60;
            most = on_ball ? std::max(most, static_cast<float>(picture[i] + picture[i + 1] + picture[i + 2])) : most;
        }
    }
    return most;
}

class Stage {
public:
    Stage(Card& card, Camera camera) : painter_(card, kWidth, kHeight, 1), camera_(camera), box_(painter_.keep_shape(rounded_box({1, 1, 1}, 0.01F, 8))), ball_(painter_.keep_shape(ball(64))) { painter_.draw_shadows(ShadowQuality::normal); }
    void box(Place at, Vec3 half, const Surface& surface) { add(box_, {at, {}}, half, surface); }
    void ball_at(Place at, float radius, const Surface& surface) { add(ball_, {at, {}}, {radius, radius, radius}, surface); }
    void as_worked_out() { painter_.draw_clouds(false, Clouds::at_once), painter_.calm_curves(false); }
    Picture take() {
        std::vector<ShapeGroup> groups;
        for (std::size_t i = 0; i < things_.size(); ++i) {
            groups.push_back({handles_[i], {&things_[i], 1}});
        }
        painter_.place_shapes(groups);
        painter_.draw(camera_, {});
        things_.clear(), handles_.clear();
        return painter_.rgb();
    }

private:
    void add(ShapeHandle shape, const Transform& at, Vec3 size, const Surface& surface) {
        things_.push_back({sized(placement(at, camera_.eye), size), surface});
        handles_.push_back(shape);
    }
    CardPainter painter_;
    Camera camera_;
    ShapeHandle box_, ball_;
    std::vector<ShapeThing> things_;
    std::vector<ShapeHandle> handles_;
};

constexpr Surface kRedLamp{.red = 0, .green = 0, .blue = 0, .shines = {0.5F, 0.02F, 0.02F}}, kBlack{.red = 0.001F, .green = 0.001F, .blue = 0.001F};
Surface glass(float clear, float red = 1, float green = 1, float blue = 1) { return {.red = red, .green = green, .blue = blue, .rough = 0.02F, .clear = clear}; }

void test_seen_through(Card& card) {
    Stage stage(card, Camera::looking({0, 2, 8}, {0, 2, 0}, 55, kWidth, kHeight));
    const auto look = [&](std::optional<Surface> pane) {
        stage.box({0, 2, -2}, {12, 8, 0.5F}, kRedLamp);
        if (pane) {
            stage.box({0, 2, 3}, {1.2F, 1.2F, 0.01F}, *pane);
        }
        return stage.take();
    };
    const Spot bare = spot(look({}), 0.5F, 0.5F), clear = spot(look(glass(0.9F)), 0.5F, 0.5F), dark = spot(look(glass(0.3F, 0.02F, 0.02F, 0.02F)), 0.5F, 0.5F), solid = spot(look(glass(0, 0.02F, 0.02F, 0.02F)), 0.5F, 0.5F);
    std::println("a red light: {:.0f} by itself, {:.0f} through clear glass, {:.0f} through dark glass, {:.0f} behind something solid", bare.red, clear.red, dark.red, solid.red);
    CHECK(clear.red > 0.9F * bare.red && dark.red < 0.8F * bare.red && dark.red > solid.red + 20);
    // Beside the pane nothing has changed.
    const Spot beside = spot(look(glass(0.9F)), 0.1F, 0.5F), before = spot(look({}), 0.1F, 0.5F);
    CHECK(std::abs(beside.all() - before.all()) < 3);
}

// Seen at a flat angle even the clearest glass mirrors the sky, before something black.
void test_mirrors(Card& card) {
    Stage stage(card, Camera::looking({0, 0.5, 6}, {0, 0, 0}, 40, kWidth, kHeight));
    const auto look = [&](std::optional<Surface> pane) {
        stage.box({0, -1, 0}, {8, 0.5F, 8}, kBlack);
        if (pane) {
            stage.box({0, -0.02, 0}, {4, 0.01F, 4}, *pane);
        }
        return spot(stage.take(), 0.5F, 0.5F).all();
    };
    const float bare = look({}), clear = look(glass(0.99F)), solid = look(glass(0, 0.001F, 0.001F, 0.001F));
    std::println("over something black, at a flat angle: {:.0f} without glass, {:.0f} in the clearest, {:.0f} in black glass", bare, clear, solid);
    CHECK(clear > bare + 60 && std::abs(clear - solid) < 0.1F * solid + 6);
}

void test_no_shadow(Card& card) {
    Stage stage(card, Camera::looking({0, 9, 9}, {0, 0, 0}, 50, kWidth, kHeight));
    const auto look = [&](std::optional<Surface> pane) {
        stage.box({0, -0.5, 0}, {30, 0.5F, 30}, {.red = 0.4F, .green = 0.4F, .blue = 0.4F});
        if (pane) {
            stage.box({0, 3, 0}, {2, 0.01F, 2}, *pane);
        }
        return stage.take();
    };
    const auto darker = [&](const Picture& now, const Picture& before) {
        int out = 0;
        for (std::size_t i = 0; i < now.size(); i += 3) {
            out += now[i] + 40 < before[i] ? 1 : 0;
        }
        return out;
    };
    const Picture bare = look({});
    const int of_glass = darker(look(glass(0.95F)), bare), of_solid = darker(look(glass(0)), bare);
    std::println("in the shadow of a plate lie {} pixels, in that of a pane {}", of_solid, of_glass);
    CHECK(of_solid > 1'000 && of_glass == 0);
}

void test_order(Card& card) {
    Stage stage(card, Camera::looking({0, 2, 8}, {0, 2, 0}, 55, kWidth, kHeight));
    const auto look = [&](bool turned) {
        stage.box({0, 2, -2}, {12, 8, 0.5F}, {.red = 0, .green = 0, .blue = 0, .shines = {0.4F, 0.4F, 0.4F}});
        const std::array panes{std::pair{Place{0, 2, 1}, glass(0.4F, 0.9F, 0.02F, 0.02F)}, std::pair{Place{0, 2, 3}, glass(0.4F, 0.02F, 0.9F, 0.02F)}};
        for (const std::size_t i : {turned ? 1U : 0U, turned ? 0U : 1U}) {
            stage.box(panes[i].first, {1.2F, 1.2F, 0.01F}, panes[i].second);
        }
        return stage.take();
    };
    const Picture one = look(false);
    const Spot middle = spot(one, 0.5F, 0.5F);
    std::println("a green pane before a red one: {:.0f} {:.0f} {:.0f}", middle.red, middle.green, middle.blue);
    CHECK(one == look(true) && middle.green > middle.red);
}

// What the ball has to look like, each pixel for itself, and around it `taken`. The sums of view/surface.cpp, which surface_test holds against exact ones: of the light
// that comes from everywhere and of that of the sun the varnish mirrors its part, and the paint gets the rest.
Picture worked_out(const Picture& taken, const Camera& camera, float varnish) {
    const Daylight day = afternoon();
    const Material paint{.red = 0.02F, .green = 0.03F, .blue = 0.2F, .rough = 0.9F}, clear{.red = 0, .green = 0, .blue = 0, .rough = Surface{}.varnish_rough};
    const Vec3 to_ball = Place{0, 1, 0} - camera.eye;
    Picture out = taken;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const float right = ((static_cast<float>(x) + 0.5F) / kWidth * 2 - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) / kHeight * 2) * camera.half_height;
            const Vec3 way = unit(camera.forward + camera.right * right + camera.up * up);
            const float along = dot(way, to_ball), rest = along * along - dot(to_ball, to_ball) + 1;
            if (rest <= 0) {
                continue;
            }
            const Vec3 from_eye = way * (along - std::sqrt(rest)), normal = unit(from_eye - to_ball);
            const Vec3 below = thrown_back(day, paint, normal, from_eye, 1), over = thrown_back(day, clear, normal, from_eye, 1);
            const float once = back_from_around(clear, std::max(-dot(normal, way), 1e-4F)).mirrored.x;
            const Vec3 shown = to_screen(through_haze(day, below * (1 - varnish * once) + over * varnish, from_eye), day.exposure);
            const auto at = static_cast<std::size_t>(y * kWidth + x) * 3;
            out[at] = static_cast<std::uint8_t>(std::lround(shown.x * 255)), out[at + 1] = static_cast<std::uint8_t>(std::lround(shown.y * 255)), out[at + 2] = static_cast<std::uint8_t>(std::lround(shown.z * 255));
        }
    }
    return out;
}

void test_varnish(Card& card) {
    const Camera camera = Camera::looking({0, 1.5, 5}, {0, 1, 0}, 40, kWidth, kHeight);
    Stage stage(card, camera);
    stage.as_worked_out();
    std::array<Spot, 2> top;
    std::array<float, 2> brightest{};
    for (const int varnish : {0, 1}) {
        stage.box({0, -0.5, 0}, {30, 0.5F, 30}, kBlack);
        stage.ball_at({0, 1, 0}, 1, {.red = 0.02F, .green = 0.03F, .blue = 0.2F, .rough = 0.9F, .varnish = static_cast<float>(varnish)});
        const Picture taken = stage.take(), right = worked_out(taken, camera, static_cast<float>(varnish));
        const auto i = static_cast<std::size_t>(varnish);
        top[i] = spot(taken, 0.5F, 0.26F), brightest[i] = brightest_in_the_middle(taken);
        const float top_right = spot(right, 0.5F, 0.26F).all(), brightest_right = brightest_in_the_middle(right);
        std::println("a blue ball, {}: its brightest spot {:.0f}, worked out {:.0f}; its upper edge, which mirrors the sky, {:.1f}, worked out {:.1f}", varnish == 1 ? "varnished" : "dull", brightest[i], brightest_right, top[i].all(), top_right);
        CHECK(std::abs(brightest[i] - brightest_right) <= 4 && std::abs(top[i].all() - top_right) <= 3);  // of 765: one step of each colour, for the picture is dithered
    }
    CHECK(brightest[1] > brightest[0] + 30 && top[1].all() > top[0].all() + 5);  // the two are not the same by mistake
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
    test_seen_through(*card);
    test_mirrors(*card);
    test_no_shadow(*card);
    test_order(*card);
    test_varnish(*card);
}
