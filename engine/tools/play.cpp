// Walk and fly through saved regions in a window:
//   engine_play [FOLDER] [--from X,Y,Z,TO_X,Y,Z] [--view METRES] [--memory MB] [--sharp SHARE|auto] [--enlarge linear|fsr1] [--smooth SAMPLES] [--through-walls] [--creatures N] [--borders] [--route X,Z,X,Z...] [--settings FILE] [--worlds FOLDER] [--list FILE] [--record FILE | --replay FILE] [--traces FOLDER] [--logs FOLDER] [--test SECONDS,WIDTH,HEIGHT PICTURE.png] [--most-requests N]
// --sharp 0.67 draws the scene with two thirds of the pixels each way, 0.5 at least, and enlarges it. With "auto" the time a
// frame takes decides. --enlarge says how. --smooth is 1, 2, 4 or 8.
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
// Here is what any game would need: the card, the window and the loop. The game is in play/game.hpp. When the engine gets its own
// main loop (engine/app, step B of the plan), it is this that moves there.
#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "engine/adapter/replica.hpp"
#include "engine/base/frame_pace.hpp"
#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/change/world_save.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/play/explain.hpp"
#include "engine/tools/play/frame_heap.hpp"
#include "engine/tools/play/game.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/tools/play/options.hpp"
#include "engine/tools/play/recorded.hpp"
#include "engine/tools/play/test_run.hpp"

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
        return 1;
    }
    std::string why;
    const std::unique_ptr<Card> card = Card::open(test ? Desktop::none : Desktop::yes, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return test ? 77 : 1;  // 77: a test that cannot be done here
    }
    std::println("{}", card->name());
    log_note("card", "{}", card->name());
    if (test) {
        keep_driver_loaded();  // so that a report of lost memory can name the driver
    }
    CardPainter painter(*card, 64, 64, options.smooth);
    SdlWindow window(*card, painter, "Victoria", test ? static_cast<int>(options.test[1]) : 1280, test ? static_cast<int>(options.test[2]) : 720);
    replica::RegionFolder world(options.folder, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    // One thread for the frames and one for the desktop; the rest may load.
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    FramePace pace;
    SleepWatch sleep_watch;
    FrameTimer timer;
    tools::FrameHeap heap;
    tools::Game game({painter, window, errands, pace, timer, heap}, world, options);
    tools::TestRun test_run(options);

    bool first = true, all_there = false, hidden = false;  // hidden: reading waited, since the last frame began
    double worked_before = 0;
    profiler::SlowFrames slow_frames;
    while (!game.is_over()) {
        heap.next_frame(test_run.is_measured() && all_there);
        const double wait = pace.wait(since_start.seconds());
        if (wait > 0) {
            const Timed waiting("wait for the player's limit");
            sleep_exactly(wait);
        }
        const Timed whole("frame");
        const bool slept = sleep_watch.slept(), game_halted = game.take_halt();
        const FramePace::Frame frame = pace.next(since_start.seconds(), hidden || game_halted || slept);
        const double seconds = test_run.seconds(frame);
        if (!frame.halted) {
            timer.add(frame.passed);
        }
        tools::FrameParts last = game.take_parts();
        const double worked_now = tools::worked_by_this_thread();
        last.worked = worked_now - std::exchange(worked_before, worked_now);

        hidden = !window.visible();  // reading waits then
        Actions actions = window.read_actions(seconds);
        hidden = hidden || !window.visible();
        if (slow_frames.is_worth_a_file(frame.halted ? 0 : frame.passed - wait, game.follows_beat() ? window.beat() : 0) || actions.was_pressed(Action::trace)) {
            tools::explain(frame.passed, options.traces, errands);
        }
        if (!test_run.step(game.session(), {.frame = frame, .last = last, .land_seen = game.sees_land(), .all_there = all_there}, actions)) {
            break;
        }
        if (!game.step(actions, frame, seconds)) {
            break;
        }
        // The first picture is drawn in any case: some desktops call a window covered until it has shown something.
        if (!window.visible() && !first) {
            continue;  // read_actions() waits, so this does not keep the processor busy
        }
        game.look();
        if (test_run.waits_too_long(since_start.seconds(), all_there)) {
            return 1;
        }
        game.draw(frame, seconds);
        test_run.keep_picture(painter);
        if (first && game.sees_land()) {
            first = false;
            std::println("first picture after {:.0f} ms", since_start.milliseconds());
        }
        if (!all_there && game.sees_land() && game.session().loader().state().all_there()) {
            all_there = true;
            test_run.begin_measuring();
            std::println("everything in full detail after {:.0f} ms", since_start.milliseconds());
        }
    }
    game.close();
    test_run.finish(game.session(), painter);
    if (tools::FrameHeap::kCounts && test_run.is_measured()) {
        std::print("{}", heap.report());
        if (options.most_requests && !(heap.average() <= *options.most_requests)) {
            std::println(stderr, "that is more than the {} that --most-requests allows", *options.most_requests);
            return 1;
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    tools::Options options;
    std::optional<LogFile> log;  // out here, so that it hears of what ends the game
    try {
        name_this_thread("frames");
        options = tools::read_options(argc, argv);
        std::error_code no_folder;
        std::filesystem::create_directories(options.traces, no_folder);
        profiler::write_when_crashing(options.traces / "crash.json");
        // After the profiler: whoever comes last has the first turn when the program ends badly, and a trace takes longer than a line.
        if (const std::filesystem::path data = data_folder("victoria"); options.logs.empty() && !options.is_test() && options.replay.empty() && !data.empty()) {
            options.logs = data / "logs";
        }
        if (!options.logs.empty()) {
            log.emplace(options.logs, "victoria");
        }
        if (no_folder) {
            log_warning("traces", "there will be none: no folder {}: {}", options.traces.string(), no_folder.message());
        }
        return options.replay.empty() ? play(options) : tools::replay(options);
    } catch (const std::exception& error) {
        log_error("program", "{}", error.what());
        try {
            profiler::write_trace(options.traces / "crash.json");
        } catch (const std::exception&) {  // the first trouble is the one to tell of
        }
        return 1;
    }
}
