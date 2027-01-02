// A test street without cells: the crossing of Flinders Street and Swanston Street in Melbourne. In a window one flies through it; with --picture it makes a picture and ends.
// What the words on its command line mean stands in smooth_street/views.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <format>
#include <functional>
#include <map>
#include <numbers>
#include <print>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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

// What most of the triangles and calls go to: names that differ only by a number count as one.
void tell_heaviest(const Town& town) {
    struct Sum {
        std::size_t things = 0, meshes = 0, kept = 0, shown = 0;
    };
    std::map<std::string, Sum> sums;
    const auto count = [&](std::string name, const Solid& solid, std::size_t times) {
        name.resize(std::min(name.find_last_not_of("0123456789- ") + 1, name.size()));
        Sum& sum = sums[name];
        sum.things += times, sum.kept += solid.triangles(), sum.shown += solid.triangles() * times;
        sum.meshes += static_cast<std::size_t>(std::ranges::count_if(solid.shapes, [](const Shape& shape) { return !shape.triangles.empty(); }));
    };
    std::ranges::for_each(town.built, [&](const Built& one) { count(one.name, one.solid, 1); });
    std::ranges::for_each(town.stamps, [&](const Stamp& one) { count(one.name, one.solid, one.stands.size()); });
    std::vector<std::pair<std::string, Sum>> all(sums.begin(), sums.end());
    std::ranges::sort(all, std::greater{}, [](const auto& one) { return one.second.shown; });
    std::println("{:24} {:>7} {:>7} {:>10} {:>10}", "", "things", "meshes", "kept", "shown");
    for (const auto& [name, sum] : all) {
        std::println("{:24} {:7} {:7} {:10} {:10}", name, sum.things, sum.meshes, sum.kept, sum.shown);
    }
}
// The same picture with one kind of things alone, each time without what stands before it: so the numbers are a little above their share.
void tell_shares(CardRenderer& renderer, StreetShow& shown, const Options& options) {
    using Only = StreetShow::Only;
    constexpr std::array<std::pair<Only, const char*>, 5> kKinds{{{Only::built, "once where it is"}, {Only::stamps, "set many times"}, {Only::cars, "cars"}, {Only::people, "people"}, {Only::all, "all"}}};
    for (const auto& [only, name] : kKinds) {
        Snapshot snapshot;
        shown.fill(snapshot, options.look.from, 0, only);
        const View view = view_of(options.look, options.width, options.height);
        renderer.draw(snapshot, {&view, 1});
        const CardNumbers& last = renderer.numbers(view.id);
        std::println("{:18} {:5} calls, {:8} triangles", name, last.calls, last.triangles);
    }
}
// What half of them stay under, and what 99 of 100 do.
std::string told(std::vector<double> took) {
    std::ranges::sort(took);
    return std::format("{:.2f} and {:.2f} ms", took[took.size() / 2], took[took.size() * 99 / 100]);
}
// The eye walks a little from picture to picture, as in a game, and edges are smoothed over time as there. First each waits for the card, so that the whole time of every picture is known;
// then the card is asked for the next ones while it still draws, as when a game runs: only how long all took together says anything there.
void time_pictures(Card& card, CardRenderer& renderer, StreetShow& shown, const Options& options) {
    renderer.smooth_over_time(true);
    Snapshot snapshot;
    std::vector<double> filled, handed_in, whole;
    int number = 0;
    const auto draw = [&] {
        const Stopwatch watch;
        Look look = options.look;
        look.from.x += 0.002 * number;
        snapshot.clear();
        snapshot.seconds = number++ / 60.0;
        shown.fill(snapshot, look.from, snapshot.seconds);
        filled.push_back(watch.milliseconds());
        const View view = view_of(look, options.width, options.height);
        renderer.draw(snapshot, {&view, 1});
        handed_in.push_back(watch.milliseconds() - filled.back());
    };
    constexpr int kFirst = 60;  // the card's clock and the maps of what stands still have settled by then
    for (int i = 0; i < kFirst; ++i) {
        draw(), card.wait();
    }
    std::println("the pictures begin"), std::fflush(stdout);  // for whoever wants to look at them alone
    filled.clear(), handed_in.clear();
    for (int i = 0; i < options.times; ++i) {
        const Stopwatch watch;
        draw(), card.wait();
        whole.push_back(watch.milliseconds());
    }
    std::println("{} pictures of {} x {}, half and 99 of 100 stay under: {}; of that the processor fills the snapshot in {} and draws it in {}", options.times, options.width, options.height, told(whole), told(filled), told(handed_in));
    filled.clear(), handed_in.clear(), whole.clear();
    constexpr int kAhead = 3, kRounds = 20;  // more than three at once would only ask for more memory
    for (int i = 0; i < options.times / (kAhead * kRounds) * kRounds; ++i) {
        const Stopwatch watch;
        for (int k = 0; k < kAhead; ++k) {
            draw();
        }
        card.wait();
        whole.push_back(watch.milliseconds() / kAhead);
    }
    if (!whole.empty()) {
        std::println("three at once without waiting between them: each {}; of that the processor fills in {} and draws in {}", told(whole), told(filled), told(handed_in));
    }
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
        shown.fill(snapshot, eye.at, snapshot.seconds);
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
        shown.fill(snapshot, look.from);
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
        tell_heaviest(town);
        tell_numbers(renderer, shown);
        tell_shares(renderer, shown, options);
    }
    if (options.times > 0) {
        time_pictures(*card, renderer, shown, options);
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
