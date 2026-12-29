// The lab: small worlds that each show one thing the engine can do, without the city.
//   engine_lab [--scene NAME]
//   engine_lab --scene NAME --steps N --picture FILE.ppm [--like FILE.ppm | --approve FILE.ppm]     opens nothing on the desktop
// The second plays N steps, one for each picture, prints the state of the scene and saves the last picture. --approve also saves it
// small, as the picture that is right; --like compares it with such a one, and fails if they are not alike.
// How to add a scene: tools/lab/scene.hpp.
#include <cstdio>
#include <exception>
#include <memory>
#include <print>

#include "engine/app/run.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/lab/lab.hpp"

int main(int argc, char** argv) {
    using namespace engine;
    try {
        const lab::Options options = lab::read_options(argc, argv);
        AppRules rules{.title = "Engine lab", .actions = lab::kKeys};
        if (options.is_test()) {
            rules.width = 640;
            rules.height = 360;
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
