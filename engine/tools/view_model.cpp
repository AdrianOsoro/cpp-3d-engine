// Shows a model or a scene in a window, or makes a picture of it: engine_view_model car.glb, and see view_model/options.cpp for the rest. Nothing of engine/voxel is in it.
#include <algorithm>
#include <cmath>
#include <exception>
#include <format>
#include <print>
#include <stdexcept>
#include <string>

#include "engine/base/files.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/card/view_window.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/view_model/drawing.hpp"
#include "engine/tools/view_model/options.hpp"
#include "engine/tools/view_model/png.hpp"
#include "engine/tools/view_model/viewed.hpp"

using namespace engine;
using namespace viewer;

namespace {

constexpr const char* kName = "engine_view_model";

void make_picture(CardRenderer& renderer, Viewed& viewed, const Options& options) {
    const View view{.camera = viewed.camera(options.from, options.width, options.height), .width = options.width, .height = options.height};
    if (!can_draw(view)) {
        throw std::runtime_error(options.file.string() + ": it is too large, or too far from the middle of its world, for a picture");
    }
    Snapshot snapshot;
    viewed.play(options.movement, options.second);
    viewed.fill(snapshot);
    write_file(options.picture, png_of(options.width, options.height, settled_picture(renderer, snapshot, view, options.smooth, options.whole)));
}

void open_window(Card& card, CardRenderer& renderer, Viewed& viewed, const Options& options) {
    constexpr double kTurns = 0.4, kNearer = 0.9, kQuarter = 0.25;  // degrees for each step of the mouse, by how much one notch comes nearer, hours for each press
    constexpr float kWheel = 20;
    const std::string name = options.file.filename().string();
    ViewWindow window(card, renderer, name, options.width, options.height);
    std::println("{}", kUsage.substr(kUsage.find("In the window")));
    From from = options.from;
    double hour = options.hour, moved = options.second;
    bool smooth = options.smooth, moves = true, changed = true;
    std::size_t movement = options.movement;
    renderer.look(ViewId{}, look_of(options.whole));
    Snapshot snapshot;
    const Stopwatch since;
    double before = 0;
    while (true) {
        const ViewWindow::Input input = window.read();
        const double now = since.milliseconds() / 1000;
        if (input.wants_to_close || std::ranges::contains(input.keys, "Escape") || (options.close_after && now >= *options.close_after)) {
            return;
        }
        for (const std::string& key : input.keys) {
            if (key == "Left" || key == "Right") {
                hour = std::fmod(hour + (key == "Left" ? 24 - kQuarter : kQuarter), 24);
                viewed.set_hour(hour);
            } else if (key == "S") {
                smooth = !smooth;
            } else if (key == "N" && viewed.models().movements() > 0) {
                movement = (movement + 1) % viewed.models().movements(), moved = 0;
            } else if (key == "Space") {
                moves = !moves;
            }
            changed = true;
        }
        if (changed) {
            const auto minutes = static_cast<int>(std::lround(hour * 60));
            const std::string what = viewed.models().name_of(movement);
            window.call(std::format("{} - {}:{:02}{}{}", name, minutes / 60 % 24, minutes % 60, smooth ? "" : ", not smoothed", what.empty() ? "" : ", " + what));
            renderer.smooth_over_time(smooth);
            changed = false;
        }
        from.yaw -= static_cast<double>(input.right) * kTurns;
        from.pitch = std::clamp(from.pitch + static_cast<double>(input.down) * kTurns, -kSteepest, kSteepest);
        if (input.nearer != 0) {
            const double fits = viewed.fitting();
            from.distance = std::clamp((from.distance > 0 ? from.distance : fits) * std::pow(kNearer, static_cast<double>(std::clamp(input.nearer, -kWheel, kWheel))), fits / 200, fits * 50);
        }
        moved += moves ? now - before : 0;
        before = now;
        if (!window.visible()) {
            continue;
        }
        viewed.play(movement, moved);
        snapshot.clear();
        snapshot.seconds = now;
        viewed.fill(snapshot);
        const int width = std::min(window.width(), kMostTextureEdge), height = std::min(window.height(), kMostTextureEdge);
        const View view{.camera = viewed.camera(from, width, height), .width = width, .height = height};
        if (!can_draw(view)) {
            throw std::runtime_error(options.file.string() + ": it is too large, or too far from the middle of its world, for a picture");
        }
        renderer.draw(snapshot, {&view, 1});
        window.show(view.id);
    }
}

int run(const Options& options) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(options.picture.empty() ? Desktop::yes : Desktop::none, why, options.careful);
    if (!card) {
        std::println(stderr, "{}: {}", kName, why);
        return 77;  // as the tests say that there is nothing to draw with
    }
    keep_driver_loaded();
    CardRenderer renderer(*card);
    Viewed viewed(renderer, options.file, options.bare, [](const std::string& what) { std::println(stderr, "{}: {}", kName, what); }, options.materials);
    viewed.set_hour(options.hour);
    if (options.picture.empty()) {
        open_window(*card, renderer, viewed, options);
    } else {
        make_picture(renderer, viewed, options);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::optional<Options> options;
    try {
        options = options_of({argv + 1, static_cast<std::size_t>(argc - 1)});
    } catch (const std::invalid_argument& error) {
        std::println(stderr, "{}: {}", kName, error.what());
        return 2;
    }
    if (!options) {
        std::println(stderr, "{}", kUsage);
        return 2;
    }
    try {
        return run(*options);
    } catch (const std::exception& error) {
        std::println(stderr, "{}: {}", kName, error.what());
        return 1;
    }
}
