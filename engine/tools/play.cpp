// Walk and fly through saved regions in a window:
//   engine_play [FOLDER] [--from X,Y,Z,TO_X,Y,Z] [--view METRES] [--memory MB] [--sharp SHARE|auto] [--enlarge linear|fsr1] [--shadows off|normal|fine] [--smooth SAMPLES|time] [--through-walls] [--creatures N] [--borders] [--route X,Z,X,Z...] [--settings FILE] [--worlds FOLDER] [--list FILE] [--record FILE | --replay FILE] [--traces FOLDER] [--logs FOLDER] [--test SECONDS,WIDTH,HEIGHT PICTURE.png] [--most-requests N]
// --sharp 0.67 draws the scene with two thirds of the pixels each way, 0.5 at least, and enlarges it. With "auto" the time a
// frame takes decides. --enlarge says how. --shadows: of the sun, instead of what the settings say. --smooth is "time",
// one sample, mixed with the pictures before, unless something else is said; or 1, 2, 4 or 8 samples, without soft shade and mirrors.
// --route: in a test, run from place to place instead, until the last one or until something stays in the way.
// --through-walls flies freely, without a body that walls could stop.
// --traces: where to write what every thread did, when a frame takes over 33 ms, on F8 and when the program fails (build/traces).
// --logs: where to write the log (~/.local/share/victoria/logs; a --test writes none unless told where).
// --creatures: so many walk about near the player. Without it 1, but none in a test, where it could stand in the way.
// --borders: begins with the lines of F6.
// --settings: where the player's settings are kept; usually in their folder for such things. A test keeps none without it.
// --worlds: where the worlds that were played are saved, in the same way.
// --list: a test begins in the start menu and plays this written list, see play/play_list.hpp. Its pictures lie beside PICTURE.png.
// --record writes every step of the player into FILE while they play, in a new world that is not kept. A --list then begins in
// that world and not in the menu. --replay plays FILE again without a window, on the same regions, and says whether every second
// ends as it did then.
// --test opens nothing on the desktop: it goes straight ahead for some seconds, saves the last picture and says how fast it was.
// --most-requests: such a test stands still, since new land needs memory, and fails if its frames ask the heap for some more often
// than this on average. Only for a program built with ENGINE_COUNT_HEAP, as in the debug preset.
//
// The engine opens the window and runs the loop (engine/app/run.hpp); the game is in play/game.hpp.
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <print>
#include <system_error>

#include "engine/adapter/replica.hpp"
#include "engine/app/run.hpp"
#include "engine/base/timing.hpp"
#include "engine/change/world_save.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/play/game.hpp"
#include "engine/tools/play/keys.hpp"
#include "engine/tools/play/options.hpp"
#include "engine/tools/play/recorded.hpp"

using namespace engine;

namespace {

bool has_regions(const std::filesystem::path& folder) {
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(folder, error)) {
        if (file.path().extension() == ".vox") {
            return true;
        }
    }
    return false;
}

int play(const tools::Options& options) {
    const Stopwatch since_start;
    const bool test = options.is_test();
    if (!has_regions(options.folder)) {
        std::println(stderr, "No regions in {}. engine_export makes them; see engine/README.md.", options.folder.string());
        return kFailed;
    }
    AppRules rules{.title = "Victoria", .actions = tools::kKeys, .samples = options.smooth, .clouds = true, .glow = true, .smooth_over_time = options.smooth_over_time, .occlusion = true, .mirrors = true, .shadows = true, .traces = options.traces, .logs = options.logs, .desktop = test ? Desktop::none : Desktop::yes, .step_each_picture = !options.list.empty()};
    if (const std::filesystem::path data = data_folder("victoria"); rules.logs.empty() && !test && !data.empty()) {
        rules.logs = data / "logs";
    }
    if (test) {
        rules.width = static_cast<int>(options.test[1]);
        rules.height = static_cast<int>(options.test[2]);
    }
    replica::RegionFolder world(options.folder, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");  // errands read from it, so it is here
    return run(rules, [&](Host& host) {
        if (test) {
            keep_driver_loaded();  // so that a report of lost memory can name the driver
        }
        return std::make_unique<tools::CityGame>(host, world, options, since_start);
    });
}

// Plays again what was written down, without a card. A game is recorded because something in it goes wrong, so an error here leaves
// the same traces; a log only where one is asked for.
int play_again(const tools::Options& options) {
    return run_without_window({.title = "Victoria", .traces = options.traces, .logs = options.logs}, [&] { return tools::replay(options); });
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const tools::Options options = tools::read_options(argc, argv);
        return options.replay.empty() ? play(options) : play_again(options);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return kFailed;
    }
}
