// A painter, a window and a clock that a test plays itself, for the main loop without a graphics card.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/app/loop.hpp"
#include "engine/tests/check.hpp"

namespace engine {

struct FakePainter final : Painter {
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

struct FakeWindow final : Window {
    bool shows = true;
    Actions next;
    int width() const override { return 320; }
    int height() const override { return 200; }
    bool visible() const override { return shows; }
    Actions read_actions(double) override { return std::exchange(next, {}); }
    std::vector<std::string> use_bindings(const Bindings&) override { return {}; }
    std::string label_of(std::string_view input) const override { return std::string(input); }
    void look_by(const LookRules&) override {}
    void hold_mouse(bool) override {}
    bool holds_mouse() const override { return false; }
    void take_text(bool) override {}
    void fill_screen(bool) override {}
    bool fills_screen() const override { return false; }
    bool follow_beat(bool) override { return true; }
    double beat() const override { return 1.0 / 60; }
    void show() override {}
};

// A window of 320 x 200 on no screen: it only counts.
struct FakeStage final : Stage {
    FakePainter paints;
    FakeWindow opened;
    int pictures = 0;
    std::size_t boxes = 0;
    double shared = 0;
    ShadowQuality shadows = ShadowQuality::off;  // as last asked for
    std::size_t casters = 0;
    std::vector<DrawItem> moving;  // what throws moving shadows in the last picture
    std::function<void()> on_show = [] {};
    Painter& painter() override { return paints; }
    Window& window() override { return opened; }
    void prepare(ShadowQuality wanted, Casters& to_fill) override {
        shadows = wanted;
        to_fill.wanted = wanted != ShadowQuality::off;
    }
    void show(const Picture& picture, double share, Enlarge) override {
        ++pictures;
        casters = picture.casters.items.size();
        moving = picture.casters.moving;
        boxes = picture.flat.boxes().size();
        shared = share;
        CHECK(picture.width == 320 && picture.height == 200);
        on_show();
    }
    PictureNumbers numbers() const override { return {.width = 320, .height = 200}; }
    void read(const Host::Take& take) override { take(1, 1, std::vector<std::uint8_t>{1, 2, 3}); }
};

struct FakeClock final : Clock {
    double time = 0, frame = 1.0 / 60, waited = 0;
    bool nap = false;
    double now() override { return time; }
    void wait(double seconds) override {
        waited += seconds;
        time += seconds;
    }
    bool slept() override {
        time += frame;  // asked once in each frame
        return std::exchange(nap, false);
    }
};

}  // namespace engine
