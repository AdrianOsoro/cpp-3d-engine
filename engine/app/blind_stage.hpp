// A stage that nobody sees, for playing a game without a card and a window: it keeps no mesh, draws nothing and hears no key.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/app/loop.hpp"

namespace engine {

class BlindPainter : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

class BlindWindow : public Window {
public:
    int width() const override { return 320; }  // of no meaning, but a game may divide by them
    int height() const override { return 200; }
    bool visible() const override { return false; }
    Actions read_actions(double) override { return {}; }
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

class BlindStage final : public Stage {
public:
    Painter& painter() override { return painter_; }
    Window& window() override { return window_; }
    void show(const Picture&, double, Enlarge) override {}
    PictureNumbers numbers() const override { return {}; }
    void read(const Host::Take&) override {}

private:
    BlindPainter painter_;
    BlindWindow window_;
};

}  // namespace engine
