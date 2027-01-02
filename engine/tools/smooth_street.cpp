// A test street without cells: the crossing of Flinders Street and Swanston Street in Melbourne. In a window one flies through it; with --picture it makes a picture and ends.
// What the words on its command line mean stands in smooth_street/views.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <format>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string>

#include "engine/base/files.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/card/view_window.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/smooth_street/cut/cut.hpp"
#include "engine/tools/smooth_street/shown.hpp"
#include "engine/tools/smooth_street/views.hpp"
#include "engine/tools/view_model/drawing.hpp"
#include "engine/tools/view_model/png.hpp"

using namespace engine;
using namespace street;

namespace {

constexpr const char* kName = "engine_smooth_street";

MapCut cut_for(const Options& options) {
    if (options.cut_anew || !std::filesystem::exists(options.cut)) {
        std::println("cutting the street out of {}", options.data.string());
        save_cut(options.cut, cut_out(options.data));
    }
    return load_cut(options.cut);
}

View view_of(const Look& look, int width, int height) {
    View out{.camera = Camera::looking(look.from, look.to, look.degrees, width, height), .width = width, .height = height};
    if (!can_draw(out)) {
        throw std::runtime_error("no picture can be made from there");
    }
    return out;
}

void tell_numbers(const CardRenderer& renderer, const StreetShow& shown) {
    const Counts& all = shown.counts();
    const CardNumbers& last = renderer.numbers(ViewId{});
    std::println("kept: {} meshes, {} triangles; shown: {} instances, {} triangles, {} lamps, {} people", all.meshes, all.triangles_kept, all.instances, all.triangles_shown, all.lamps, all.people);
    std::println("the last picture: {} triangles in {} calls ({} commands), {} triangles for depth, {} in shadows; {} MB of meshes", last.triangles, last.calls, last.commands, last.depth_triangles, last.shadow_triangles, last.mesh_bytes / 1'000'000);
}

// The eye walks a little from picture to picture, as in a game; each waits for the card, so this is the whole time of a picture and not only the processor's.
void time_pictures(CardRenderer& renderer, StreetShow& shown, const Options& options) {
    Snapshot snapshot;
    std::vector<double> took;
    constexpr int kFirst = 20;
    for (int i = 0; i < options.times + kFirst; ++i) {
        const Stopwatch watch;
        Look look = options.look;
        look.from.x += 0.002 * i;
        snapshot.clear();
        snapshot.seconds = i / 60.0;
        shown.fill(snapshot, snapshot.seconds);
        const View view = view_of(look, options.width, options.height);
        renderer.draw(snapshot, {&view, 1});
        static_cast<void>(renderer.rgb(view.id));
        if (i >= kFirst) {
            took.push_back(watch.milliseconds());
        }
    }
    std::ranges::sort(took);
    std::println("{} pictures of {} x {}, each read back: half take less than {:.2f} ms, one in twenty more than {:.2f} ms", options.times, options.width, options.height, took[took.size() / 2], took[took.size() * 19 / 20]);
}

// Where one looks from the eye, as two angles.
struct Eye {
    Place at;
    double turn = 0, tilt = 0;  // radians: 0 is north, and a quarter turn east
    explicit Eye(const Look& look) : at(look.from) {
        const Vec3 way = unit(look.to - look.from);
        turn = std::atan2(way.x, -way.z), tilt = std::asin(static_cast<double>(way.y));
    }
    Vec3 ahead() const { return {static_cast<float>(std::sin(turn) * std::cos(tilt)), static_cast<float>(std::sin(tilt)), static_cast<float>(-std::cos(turn) * std::cos(tilt))}; }
};

void open_window(Card& card, CardRenderer& renderer, StreetShow& shown, const Options& options) {
    constexpr double kTurns = 0.005, kSteepest = 1.5, kQuarter = 0.25;
    constexpr float kStep = 1.2F, kNotch = 4;
    ViewWindow window(card, renderer, "Flinders Street", options.width, options.height);
    std::print("{}", usage());
    Look look = options.look;
    Eye eye(look);
    renderer.look(ViewId{}, viewer::kLook);
    renderer.smooth_over_time(options.smooth);
    Snapshot snapshot;
    const Stopwatch since;
    while (true) {
        const ViewWindow::Input input = window.read();
        if (input.wants_to_close || std::ranges::contains(input.keys, "Escape")) {
            return;
        }
        eye.turn += static_cast<double>(input.right) * kTurns;
        eye.tilt = std::clamp(eye.tilt - static_cast<double>(input.down) * kTurns, -kSteepest, kSteepest);
        const Vec3 ahead = eye.ahead(), right = unit(cross(ahead, {0, 1, 0}));
        eye.at = eye.at + ahead * (input.nearer * kNotch);
        for (const std::string& key : input.keys) {
            const auto is = [&](const char* name) { return key == name; };
            eye.at = eye.at + (is("W") ? ahead : is("S") ? ahead * -1 : is("D") ? right : is("A") ? right * -1 : is("E") ? Vec3{0, 1, 0} : is("Q") ? Vec3{0, -1, 0} : Vec3{}) * kStep;
            if (is("Left") || is("Right") || is("R")) {
                look.wet = look.wet != is("R");
                look.hour = std::fmod(look.hour + (is("Left") ? 24 - kQuarter : is("Right") ? kQuarter : 0), 24);
                shown.set(look.hour, look.wet);
            }
            if (key.size() == 1 && key[0] >= '1' && key[0] < static_cast<char>('1' + named_looks().size())) {
                look = named_looks()[static_cast<std::size_t>(key[0] - '1')].look;
                eye = Eye(look);
                shown.set(look.hour, look.wet);
            }
        }
        if (!window.visible()) {
            continue;
        }
        snapshot.clear();
        snapshot.seconds = since.milliseconds() / 1000;
        shown.fill(snapshot, snapshot.seconds);
        look.from = eye.at, look.to = eye.at + eye.ahead() * 10;
        const View view = view_of(look, std::min(window.width(), kMostTextureEdge), std::min(window.height(), kMostTextureEdge));
        renderer.draw(snapshot, {&view, 1});
        window.show(view.id);
    }
}

int run(const Options& options) {
    const Stopwatch watch;
    const MapCut cut = cut_for(options);
    const Scans scans(options.materials);
    if (scans.empty()) {
        std::println("no scanned surfaces in {}: smooth_street/materials/get.py fetches them", options.materials.string());
    }
    const Town town = build_town(cut, &scans);
    const double built = watch.milliseconds();
    std::string why;
    const bool windowed = options.picture.empty() && options.folder.empty();
    const std::unique_ptr<Card> card = Card::open(windowed ? Desktop::yes : Desktop::none, why, options.careful);
    if (!card) {
        std::println(stderr, "{}: {}", kName, why);
        return 77;  // as the tests say that there is nothing to draw with
    }
    keep_driver_loaded();
    CardRenderer renderer(*card);
    renderer.draw_clouds(true);
    StreetShow shown(renderer, town, scans, options.people, options.cars);
    shown.set(options.look.hour, options.look.wet);
    if (options.count) {
        std::println("built in {:.0f} ms, with pictures and on the card after {:.0f} ms", built, watch.milliseconds());
    }
    if (windowed) {
        open_window(*card, renderer, shown, options);
        return 0;
    }
    const auto save = [&](const Look& look, const std::filesystem::path& to) {
        Snapshot snapshot;
        shown.set(look.hour, look.wet);
        shown.fill(snapshot);
        write_file(to, viewer::png_of(options.width, options.height, viewer::settled_picture(renderer, snapshot, view_of(look, options.width, options.height), options.smooth)));
    };
    for (const NamedLook& look : named_looks()) {
        if (!options.folder.empty()) {
            save(look.look, options.folder / (std::string(look.name) + ".png"));
        }
    }
    if (!options.picture.empty()) {
        save(options.look, options.picture);
    }
    if (options.count) {
        tell_numbers(renderer, shown);
    }
    if (options.times > 0) {
        time_pictures(renderer, shown, options);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::optional<Options> options;
    try {
        options = options_of({argv + 1, static_cast<std::size_t>(argc - 1)}, PROJECT_DIR);
    } catch (const std::invalid_argument& error) {
        std::println(stderr, "{}: {}", kName, error.what());
        return 2;
    }
    if (!options) {
        std::print("{}", usage());
        return 0;
    }
    try {
        return run(*options);
    } catch (const std::exception& error) {
        std::println(stderr, "{}: {}", kName, error.what());
        return 1;
    }
}
