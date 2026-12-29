// A box that a key moves: a whole game on the engine, without a city and without blocks.
//   tiny_game                 plays in a window
//   tiny_game PICTURE.ppm     opens nothing: goes right for 60 steps and saves the last picture
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <span>
#include <string>

#include "engine/app/run.hpp"

namespace {

enum class Act : std::uint8_t { hurry, count };
constexpr std::array kRows{engine::row(Act::hurry, "hurry", "Hurry", {"key Left Shift", "pad a"})};
constexpr engine::ActionTable kKeys(kRows, Act::count);

class TinyGame final : public engine::Game {
public:
    TinyGame(engine::Host& host, std::string picture) : host_(host), picture_(std::move(picture)) {}

    void frame(engine::Actions& actions, const engine::Frame&) override {
        if (actions.was_pressed(engine::Control::menu)) {
            host_.leave();
        }
        if (!picture_.empty()) {
            actions.right = 1;
            if (steps_ == 60) {
                host_.take_picture([this](int width, int height, std::span<const std::uint8_t> rgb) {
                    std::ofstream(picture_, std::ios::binary) << "P6\n" << width << ' ' << height << "\n255\n" << std::string(rgb.begin(), rgb.end());
                });
                host_.leave(0, engine::Leave::now);
            }
        }
    }
    void step(const engine::Actions& actions) override {
        ++steps_;
        before_ = at_;
        at_ += static_cast<double>(actions.right) * (actions.is_held(Act::hurry) ? 4 : 1);
    }
    void draw(engine::Picture& picture, double share) override {
        picture.flat.box(static_cast<int>(before_ + (at_ - before_) * share), picture.height / 2, 20, 20, {255, 200, 0});
    }

private:
    engine::Host& host_;
    std::string picture_;
    int steps_ = 0;
    double before_ = 0, at_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
    const std::string picture = argc > 1 ? argv[1] : "";
    engine::AppRules rules{.title = "Tiny game", .actions = kKeys, .width = 320, .height = 200};
    if (!picture.empty()) {
        rules.desktop = engine::Desktop::none;
        rules.step_each_picture = true;
    }
    return engine::run(rules, [&](engine::Host& host) { return std::make_unique<TinyGame>(host, picture); });
}
