// Pictures from the graphics card, and how long each takes:
//   engine_card_look FOLDER WIDTH,HEIGHT,SAMPLES,VIEW EYE_X,Y,Z,TO_X,Y,Z PICTURE.png [EYE... PICTURE.png]...
// The same land for all of them, loaded once round each eye, so that the look of the same place can be compared from day to day.
// Nothing appears on the desktop.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <print>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

int main(int argc, char** argv) {
    if (argc < 5 || argc % 2 == 0) {
        std::println(stderr, "engine_card_look FOLDER WIDTH,HEIGHT,SAMPLES,VIEW EYE_X,Y,Z,TO_X,Y,Z PICTURE.png ...");
        return 2;
    }
    const std::vector<double> how = tools::numbers(argv[2]);
    const int width = static_cast<int>(how.at(0)), height = static_cast<int>(how.at(1));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, std::getenv("SDL_VULKAN_LIBRARY") != nullptr);  // see card_clock.cpp
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    CardPainter painter(*card, width, height, static_cast<int>(how.at(2)));
    // What to leave out, to see what it costs: PLAIN=clouds, glow or both
    const char* const plain = std::getenv("PLAIN");
    const std::string_view without = plain == nullptr ? "" : plain;
    const Stopwatch cloud_watch;
    painter.draw_clouds(without != "clouds" && without != "both");
    painter.draw_glow(without != "glow" && without != "both");
    card->wait();
    std::println("clouds made in {:.0f} ms", cloud_watch.milliseconds());
    replica::RegionFolder world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = how.at(3);
    WorldLoader loader(world, painter, errands, rules);
    std::vector<DrawItem> items;
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::vector<double> n = tools::numbers(argv[i]);
        const Place eye{n.at(0), n.at(1), n.at(2)};
        const Camera camera = Camera::looking(eye, {n.at(3), n.at(4), n.at(5)}, 80, width, height);
        do {
            loader.update(eye, {});
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || loader.state().under_way > 0 || loader.state().late > 0);
        std::vector<double> times, asking;  // the whole, and the processor's part of it
        for (int frame = 0; frame < 220; ++frame) {
            const Stopwatch watch;
            painter.draw(camera, items);
            const double asked = watch.milliseconds();
            card->wait();
            if (frame >= 20) {  // the card first has to wake up
                times.push_back(watch.milliseconds());
                asking.push_back(asked);
            }
        }
        std::ranges::sort(times);
        std::ranges::sort(asking);
        std::println("{:40} {:.2f} ms, a tenth under {:.2f}, 99 % under {:.2f}; the processor {:.2f}, 99 % under {:.2f}", argv[i + 1], times[times.size() / 2], times[times.size() / 10], times[times.size() * 99 / 100], asking[asking.size() / 2],
                     asking[asking.size() * 99 / 100]);
        write_png(argv[i + 1], width, height, painter.rgb());
    }
}
