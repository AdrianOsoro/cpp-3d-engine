// How long the graphics card needs for a picture of saved regions: engine_card_bench FOLDER WIDTH,HEIGHT,SAMPLES,VIEW [PICTURES_FOLDER]
// Nothing appears on the desktop. SDL has no clock on the card itself, so two times are taken:
//   alone: a picture is asked for and waited for. This is what the player waits for at least, the way there and back included.
//   in a row: as many as possible one after another, divided by their number. This is what frames a second depend on.
#include <algorithm>
#include <filesystem>
#include <format>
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
    if (argc < 3) {
        std::println(stderr, "engine_card_bench FOLDER WIDTH,HEIGHT,SAMPLES,VIEW [PICTURES_FOLDER]");
        return 2;
    }
    const std::vector<double> how = tools::numbers(argv[2]);
    const int width = static_cast<int>(how.at(0)), height = static_cast<int>(how.at(1)), samples = static_cast<int>(how.at(2));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    std::println("{}; {} x {}, {} samples", card->name(), width, height, samples);
    struct View {
        const char* name;
        Place from, to;
    };
    const std::vector<View> views{{"street", {-60, 12, 120}, {40, 14, -60}}, {"overview", {-60, 40, 120}, {40, 20, -60}}, {"far", {-480, 180, 480}, {200, 0, -200}}, {"straight down", {0, 300, 0}, {1, 0, -1}}};
    for (const View& view : views) {
        CardPainter painter(*card, width, height, samples);
        replica::RegionFolder world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
        LoadRules rules;
        rules.view = how.at(3);
        WorldLoader loader(world, painter, errands, rules);
        const Camera camera = Camera::looking(view.from, view.to, 80, width, height);
        std::vector<DrawItem> items;
        do {
            loader.update(view.from, {});
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || loader.state().under_way > 0 || loader.state().late > 0);
        const auto many = [&](int count, bool wait) {
            const Stopwatch watch;
            for (int i = 0; i < count; ++i) {
                painter.draw(camera, items);
                if (wait) {
                    card->wait();
                }
            }
            card->wait();
            return watch.milliseconds() / count;
        };
        many(20, true);
        std::vector<double> alone;
        for (int i = 0; i < 100; ++i) {
            alone.push_back(many(1, true));
        }
        std::ranges::sort(alone);
        double asking = 1e9;
        for (int i = 0; i < 20; ++i) {
            const Stopwatch watch;
            painter.draw(camera, items);
            asking = std::min(asking, watch.milliseconds());
            card->wait();
        }
        const CardNumbers& n = painter.numbers();
        std::println("{:14} alone {:.2f} ms (99 % under {:.2f}), in a row {:.2f} ms, of it {:.2f} ms for the processor; {:.2f} million triangles, {} sections, {} commands, {} calls; {:.0f} MB of meshes in {:.0f} MB", view.name,
                     alone[50], alone[98], many(100, false), asking, static_cast<double>(n.triangles) / 1e6, n.sections, n.commands, n.calls, static_cast<double>(n.mesh_bytes) / 1e6,
                     static_cast<double>(n.reserved_bytes) / 1e6);
        if (argc > 3) {
            std::filesystem::create_directories(argv[3]);
            write_png(std::filesystem::path(argv[3]) / std::format("{}.png", view.name), width, height, painter.rgb());
        }
    }
}
