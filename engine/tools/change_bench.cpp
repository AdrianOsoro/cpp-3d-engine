// How soon a change of the land is seen, and what it costs the frames: engine_change_bench FOLDER [WIDTH,HEIGHT,VIEW] [PICTURES_FOLDER]
// Nothing appears on the desktop. Frames come sixty times a second, as on most screens, and each waits for the card.
//   frames until seen: 1 means that the very next picture after the one of the step shows the change
//   longest frame: the work of a frame with all that belongs to it, without the waiting for the next one
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <thread>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/land_changes.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr double kFrame = 1000.0 / 60;  // milliseconds
constexpr int kTurns = 20;              // each deed is done and undone so often

struct Case {
    const char* name;
    std::vector<Deed> deeds;
};

double middle(std::vector<double> values) {
    std::ranges::sort(values);
    return values.empty() ? 0 : values[values.size() / 2];
}
double most(const std::vector<double>& values) { return values.empty() ? 0 : std::ranges::max(values); }

int run(int argc, char** argv) {
    const std::vector<double> how = argc > 2 ? tools::numbers(argv[2]) : std::vector<double>{1920, 1080, 2048};
    const int width = static_cast<int>(how.at(0)), height = static_cast<int>(how.at(1));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    std::println("{}; {} x {}", card->name(), width, height);
    CardPainter painter(*card, width, height, 4);
    replica::RegionFolder world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    Jobs jobs;
    LoadRules rules;
    rules.view = how.at(2);
    WorldLoader loader(world, painter, errands, rules);
    LoadedLand land;
    LandChanges changes(loader, land, jobs);

    const Place eye{-60, 40, 120};
    const Camera camera = Camera::looking(eye, {40, 20, -60}, 80, width, height);
    std::vector<DrawItem> items;
    const auto frame = [&](auto act) {
        const Stopwatch watch;
        loader.update(eye, {});
        land.update(loader);
        act();
        loader.choose(camera, items);
        painter.draw(camera, items);
        card->wait();
        const double took = watch.milliseconds();
        std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(std::max(0.0, kFrame - took)));
        return took;
    };
    const Stopwatch loading;
    for (int quiet = 0; quiet < 60;) {
        frame([] {});
        quiet = items.empty() || !loader.state().all_there() ? 0 : quiet + 1;
    }
    std::println("loaded in {:.1f} s: {} names, {:.0f} MB", loading.milliseconds() / 1000, loader.names().size(), static_cast<double>(loader.state().memory) / 1e6);
    std::vector<double> still;
    still.reserve(200);
    for (int i = 0; i < 200; ++i) {
        still.push_back(frame([] {}));
    }
    std::println("without changes: a frame {:.2f} ms, longest {:.2f} ms", middle(still), most(still));

    // The ground at a place, so that every change can be seen.
    const auto top = [&](int x, int z) {
        CellReader cells(land.cells());
        int y = 100;
        while (y > -40 && cells.at({x, y, z}) == kEmpty) {
            --y;
        }
        return Int3{x, y, z};
    };
    const CellId glow = loader.names().number("minecraft:glowstone");
    for (const Stopwatch asked; !loader.knows(glow);) {  // as a game does with what lies in the row, before anyone can put it down
        frame([] {});
        if (loader.knows(glow)) {
            std::println("a name that no region has: its looks are there after {:.0f} ms", asked.milliseconds());
        }
    }
    std::vector<Case> cases{{"one block", {{{top(-20, 60), glow}}}}, {"1,000 spread out", {}}, {"1,000 in one heap", {}}, {"1,000 dug out as one", {Deed{}}}};
    for (int i = 0; i < 1000; ++i) {
        cases[1].deeds.push_back({{top(-120 + i % 40 * 5, -20 + i / 40 * 6), glow}});
        const Int3 middle_of = top(-20, 60);
        cases[2].deeds.push_back({{middle_of + Int3{i % 10, 2 + i / 100, i / 10 % 10}, glow}});
        cases[3].deeds[0].push_back({middle_of + Int3{i % 10, -i / 100, i / 10 % 10}, kEmpty});
    }
    for (const Case& one : cases) {
        std::vector<double> waited, seen_after, frames, steps, ends, settling;
        std::size_t done = 0;
        for (int turn = 0; turn < 2 * kTurns; ++turn) {
            const Stopwatch since;
            const DeedNumber before = changes.last();
            frames.push_back(frame([&] {
                const Stopwatch watch;
                if (turn % 2 == 0) {
                    done = changes.change_all(one.deeds);
                } else {
                    std::vector<Deed> back;
                    back.reserve(done);
                    for (std::size_t i = 0; i < done; ++i) {
                        back.push_back(undo_of(changes.done(before - i)));
                    }
                    if (changes.change_all(back) != done) {
                        throw std::logic_error("something could not be undone");
                    }
                }
                steps.push_back(watch.milliseconds());
                const Stopwatch end;
                changes.end_step();
                ends.push_back(end.milliseconds());
            }));
            int count = 0;
            while (loader.state().remaking > 0) {
                frames.push_back(frame([] {}));
                ++count;
            }
            waited.push_back(count);
            seen_after.push_back(since.milliseconds());
            if (turn == 2 * kTurns - 2 && argc > 3) {
                std::filesystem::create_directories(argv[3]);
                write_png(std::filesystem::path(argv[3]) / std::format("{}.png", one.name), width, height, painter.rgb());
            }
        }
        for (int i = 0; i < 120; ++i) {  // now the coarser levels follow
            settling.push_back(frame([] {}));
        }
        std::println("{:20} {:4} deeds: frames until seen {:.0f}, at most {:.0f} ({:.1f} ms); deeds {:.2f} ms, at most {:.2f}, end of step {:.2f}, at most {:.2f}; frame {:.2f} ms, longest {:.2f}; longest while the distance follows {:.2f}", one.name, done,
                     middle(waited), most(waited), most(seen_after), middle(steps), most(steps), middle(ends), most(ends), middle(frames), most(frames), most(settling));
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "engine_change_bench FOLDER [WIDTH,HEIGHT,VIEW] [PICTURES_FOLDER]");
        return 2;
    }
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
