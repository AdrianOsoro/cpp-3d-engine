// The lab: small worlds that each show one thing the engine can do, without the city.
//   engine_lab [--scene NAME] [--model FILE.shape] [--record FILE] [--smooth time] [--sky clouds] [--shadows hard]      --model shows a model of your own, see engine_convert
//   engine_lab --replay FILE     plays it again without a window, and says whether every second ends as it did then
//   engine_lab --scene NAME --steps N --picture FILE.ppm [--threads N] [--like FILE.ppm | --approve FILE.ppm]     opens nothing on the desktop
// The second plays N steps, one for each picture, prints the state of the scene and saves the last picture, of 640 x 360 points or
// --larger 3 times as many each way. It fails if a scene breaks its promise. --approve also saves it small, as the picture that is
// right; --like compares it with such a one, and fails if they are not alike. --words 1 writes on it what the window would show.
// --record also writes the steps down; every scene that is begun after the first gets a file of its own, FILE_2 and so on.
// --smooth time smooths edges by mixing each picture with those before, and not with samples, and draws occlusion. The first always does.
// --sky clouds puts clouds into the sky, which take some 200 steps to come. In the first they are always there.
// --shadows hard takes the sun for a point: all shadows have equally sharp edges. For comparing.
// --sound FILE.wav writes down what was to be heard.
// --cars FOLDER drives real models of cars, see scripts/prepare-cars.sh.
// --panel 1 shows the knobs in the picture, as Tab does in the window.
// How to add a scene: tools/lab/scene.hpp.
#include <cstdio>
#include <exception>
#include <memory>
#include <print>

#include "engine/app/run.hpp"
#include "engine/panel/panel.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/lab/lab.hpp"

int main(int argc, char** argv) {
    using namespace engine;
    try {
        const lab::Options options = lab::read_options(argc, argv);
        AppRules rules{.title = "Engine lab", .actions = lab::kKeys, .to_sun = lab::kSun, .clouds = options.clouds || !options.is_test(), .glow = true, .smooth_over_time = options.smooth_over_time || !options.is_test(), .occlusion = true, .mirrors = true, .shadows = true, .threads = options.threads, .record = options.record, .replay = options.replay, .sound = options.sound};
        if (!options.is_test() || options.panel) {
            rules.panel = open_panel;
        }
        if (options.is_test()) {
            rules.width = 640 * options.larger;
            rules.height = 360 * options.larger;
            rules.desktop = Desktop::none;
            rules.step_each_picture = true;
        }
        return run(rules, [&](Host& host) {
            if (options.is_test()) {
                keep_driver_loaded();  // so that a report of lost memory can name the driver
            }
            return std::make_unique<lab::Lab>(host, options);
        });
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return kFailed;
    }
}
