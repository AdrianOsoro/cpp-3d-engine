// Walk and fly through saved regions in a window:
//   engine_play [FOLDER] [--from X,Y,Z,TO_X,Y,Z] [--view METRES] [--memory MB] [--sharp SHARE|auto] [--enlarge linear|fsr1] [--smooth SAMPLES] [--through-walls] [--traces FOLDER] [--route X,Z,X,Z...] [--test SECONDS,WIDTH,HEIGHT PICTURE.png]
// --sharp 0.67 draws the scene with two thirds of the pixels each way, 0.5 at least, and enlarges it. With "auto" the time a
// frame takes decides. --enlarge says how. --smooth is 1, 2, 4 or 8.
// --route: in a test, run from place to place instead, until the last one or until something stays in the way.
// --through-walls flies freely, without a body that walls could stop.
// --traces: where to write what every thread did, when a frame takes over 33 ms, on F8 and when the program fails (build/traces).
// --test opens nothing on the desktop: it goes straight ahead for some seconds, saves the last picture and says how fast it was.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <numbers>
#include <span>
#include <utility>
#include <fstream>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/auto_share.hpp"
#include "engine/view/flight.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr float kAngle = 80;         // of view, from left to right
constexpr double kLongestStep = 0.1;  // seconds: after a pause the player must not be thrown far away
constexpr double kNumbersEvery = 0.5;
constexpr double kPatience = 8;       // seconds without coming closer before someone on a --route gives up
constexpr double kEdgeNear = 2;       // metres from the end of the world at which the player is told of it
constexpr double kGoal = 1.0 / 60;    // seconds a frame may take before "automatic" draws fewer pixels

struct Options {
    std::filesystem::path folder = std::filesystem::path(PROJECT_DIR) / "build/regions", traces = std::filesystem::path(PROJECT_DIR) / "build/traces";
    std::vector<double> from{24.5, 13.7, -35.5, -60, 24, 20};  // the crossing before Flinders Street Station
    double view = 2048, memory = 1000, sharp = 1;
    bool automatic = false;
    Enlarge enlarge = Enlarge::fsr1;
    int smooth = 4;
    bool through_walls = false;
    std::vector<double> test;  // seconds, width, height
    std::vector<double> route;
    std::string picture;
};

Options read_options(int argc, char** argv) {
    Options out;
    for (int i = 1; i < argc; ++i) {
        const std::string_view word = argv[i];
        const auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                throw std::invalid_argument(std::string(word) + " needs something after it");
            }
            return argv[++i];
        };
        if (word == "--from") {
            out.from = tools::numbers(next());
            if (out.from.size() != 6) {
                throw std::invalid_argument("--from needs six numbers");
            }
        } else if (word == "--view") {
            out.view = tools::numbers(next()).at(0);
        } else if (word == "--memory") {
            out.memory = tools::numbers(next()).at(0);
        } else if (word == "--sharp") {
            const std::string_view share = next();
            out.automatic = share == "auto";
            out.sharp = out.automatic ? 1 : std::clamp(tools::numbers(std::string(share).c_str()).at(0), 0.5, 1.0);
        } else if (word == "--enlarge") {
            const std::string_view how = next();
            if (how != "linear" && how != "fsr1") {
                throw std::invalid_argument("--enlarge is linear or fsr1");
            }
            out.enlarge = how == "linear" ? Enlarge::linear : Enlarge::fsr1;
        } else if (word == "--smooth") {
            out.smooth = static_cast<int>(tools::numbers(next()).at(0));
        } else if (word == "--through-walls") {
            out.through_walls = true;
        } else if (word == "--traces") {
            out.traces = next();
        } else if (word == "--route") {
            out.route = tools::numbers(next());
            if (out.route.empty() || out.route.size() % 2 != 0) {
                throw std::invalid_argument("--route needs x and z of each place");
            }
        } else if (word == "--test") {
            out.test = tools::numbers(next());
            out.picture = next();
            if (out.test.size() != 3) {
                throw std::invalid_argument("--test needs seconds, width and height");
            }
        } else if (word.starts_with("--")) {
            throw std::invalid_argument("unknown: " + std::string(word));
        } else {
            out.folder = word;
        }
    }
    return out;
}

bool has_regions(const std::filesystem::path& folder) {
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(folder, error)) {
        if (file.path().extension() == ".vox") {
            return true;
        }
    }
    return false;
}

Wishes wishes_of(const Actions& a, bool fly) {
    return {.forward = a.forward, .right = a.right, .turn_right = a.turn_right, .turn_up = a.turn_up, .jump = a.is_held(Action::jump) || a.was_pressed(Action::jump),
            .crouch = a.is_held(Action::crouch), .run = a.is_held(Action::sprint), .fly = fly};
}

// Runs along a list of places as a player would, by turning the head and pressing keys.
class Runner {
public:
    explicit Runner(std::span<const double> route) : route_(route) {}
    // False at the end of the route, or if it comes no closer.
    bool run(Place eye, double yaw, double seconds, Actions& actions) {
        while (next_ < route_.size()) {
            const double x = route_[next_] - eye.x, z = route_[next_ + 1] - eye.z, distance = std::hypot(x, z);
            if (distance > 1) {
                waited_ += seconds;
                if (distance < closest_ - 0.5) {
                    waited_ = 0;
                    closest_ = distance;
                }
                const double turn = std::remainder(std::atan2(x, -z) - yaw, 2 * std::numbers::pi);
                actions.turn_right = static_cast<float>(std::clamp(turn, -4 * seconds, 4 * seconds));
                actions.forward = std::abs(turn) < 0.5 ? 1 : 0;
                actions.held[static_cast<std::size_t>(Action::sprint)] = true;
                if (waited_ > 0.5) {  // round a post: some steps to one side, then further to the other
                    actions.right = waited_ < 1.5 ? 1.0F : waited_ < 4 ? -1.0F : 1.0F;
                    actions.held[static_cast<std::size_t>(Action::jump)] = true;
                }
                return waited_ < kPatience;
            }
            next_ += 2;
            closest_ = 1e9;
        }
        return false;
    }
    std::size_t reached() const { return next_ / 2; }

private:
    std::span<const double> route_;
    std::size_t next_ = 0;
    double closest_ = 1e9, waited_ = 0;
};

// Says what took so long in the frame before this one, and lets an errand write what all threads did.
void explain(double frame, const std::filesystem::path& folder, Errands& errands) {
    static int number = 0;
    const std::filesystem::path file = folder / std::format("frame_{}.json", ++number);
    const auto found = profiler::slowest_within("frame");
    std::println("a frame of {:.0f} ms{}: {}", frame * 1000, found ? std::format(", {:.0f} of them in \"{}\"", found->seconds * 1000, found->name) : "", file.string());
    errands.send([file] {
        const Timed timed("errand: write a trace");
        try {
            std::filesystem::create_directories(file.parent_path());
            profiler::write_trace(file);
        } catch (const std::exception& error) {
            std::println(stderr, "{}", error.what());
        }
    });
}

bool world_ends_near(const WorldLoader& loader, Place at) {
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (loader.ends_at({at.x + x * kEdgeNear, at.y, at.z + z * kEdgeNear})) {
            return true;
        }
    }
    return false;
}

int play(const Options& options) {
    const Stopwatch since_start;
    const bool test = !options.test.empty();
    if (!has_regions(options.folder)) {
        std::println(stderr, "No regions in {}. engine_export makes them; see engine/README.md.", options.folder.string());
        return 1;
    }
    std::string why;
    const std::unique_ptr<Card> card = Card::open(test ? Desktop::none : Desktop::yes, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    std::println("{}", card->name());
    CardPainter painter(*card, 64, 64, options.smooth);
    SdlWindow window(*card, painter, "Victoria", test ? static_cast<int>(options.test[1]) : 1280, test ? static_cast<int>(options.test[2]) : 720);
    replica::RegionFolder world(options.folder, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    // One thread for the frames and one for the desktop; the rest may load.
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = options.view;
    rules.memory = static_cast<std::size_t>(options.memory * 1e6);
    WorldLoader loader(world, painter, errands, rules);

    const std::vector<double>& at = options.from;
    Flight flight{.eye = {at[0], at[1], at[2]}, .gaze = Gaze::towards({at[0], at[1], at[2]}, {at[3], at[4], at[5]})};
    LoadedLand land;
    Player player({at[0], at[1] - static_cast<double>(Pace{}.eyes), at[2]});  // its feet
    player.frame(land.cells(), land.solids(), 0, {.turn_right = static_cast<float>(flight.gaze.yaw), .turn_up = static_cast<float>(flight.gaze.pitch)});
    bool flying = false;
    std::vector<DrawItem> items;
    FrameTimer timer;
    AutoShare chooser(kGoal);
    bool automatic = options.automatic;
    double share = options.sharp;
    bool numbers = test, first = true, all_there = false;
    double since_numbers = kNumbersEvery, flown = 0;
    std::uint64_t scopes = 0;  // of the profiler, before the measured frames
    std::vector<double> frames;  // of a test
    std::size_t gaps = 0, late = 0, most_late = 0;  // pictures with a gap, pictures with something too coarse, and how much at worst
    Runner runner(options.route);
    bool at_edge = false;
    profiler::SlowFrames slow_frames;
    if (!test) {
        window.hold_mouse(true);
    }
    while (true) {
        const Timed frame("frame");
        const double passed = timer.next_frame(), seconds = std::min(passed, kLongestStep);
        Actions actions = window.read_actions(seconds);
        if (slow_frames.is_worth_a_file(window.visible() ? passed : 0) || actions.was_pressed(Action::trace)) {
            explain(passed, options.traces, errands);
        }
        if (test && all_there) {
            if (options.route.empty()) {
                actions.forward = 1;
            } else if (!runner.run(flight.eye, flight.gaze.yaw, seconds, actions)) {
                break;
            }
            flown += passed;
            frames.push_back(passed);
        }
        if (actions.wants_to_close || (actions.was_pressed(Action::menu) && !window.holds_mouse()) || (test && flown >= options.test[0])) {
            break;
        }
        const bool held = window.holds_mouse();
        if (actions.was_pressed(Action::menu)) {
            window.hold_mouse(false);
        } else if (actions.was_pressed(Action::attack) && !test) {
            window.hold_mouse(true);
        }
        if (actions.was_pressed(Action::full_screen)) {
            window.fill_screen(!window.fills_screen());
        }
        if (actions.was_pressed(Action::numbers)) {
            numbers = !numbers;
        }
        if (actions.was_pressed(Action::fewer_pixels)) {  // 100 %, 77 %, ... 50 %, automatic, and from the start
            const auto lower = std::ranges::find_if(kShares, [&](double one) { return one < share; });
            if (automatic) {
                share = 1;
            } else if (lower != kShares.end()) {
                share = *lower;
            }
            automatic = !automatic && lower == kShares.end();
            if (automatic) {
                chooser = AutoShare(kGoal);
            }
        }
        if (automatic) {
            chooser.set_goal(std::max(kGoal, window.beat()));
            share = chooser.next(passed);
        }
        if (actions.was_pressed(Action::fewer_pixels) || actions.was_pressed(Action::numbers) || held != window.holds_mouse()) {
            since_numbers = kNumbersEvery;
        }
        if (options.through_walls) {
            flight.step(actions, seconds);
            loader.update(flight.eye, flight.velocity);
        } else {
            flying = flying != actions.was_pressed(Action::fly);
            loader.update(player.eye().at, player.walker().body.velocity);
            land.update(loader);
            player.frame(land.cells(), land.solids(), seconds, wishes_of(actions, flying));
            const Eye eye = player.eye();
            flight.eye = eye.at;
            flight.gaze = {static_cast<double>(eye.yaw), static_cast<double>(eye.pitch)};
        }
        // The first picture is drawn in any case: some desktops call a window covered until it has shown something.
        if (!window.visible() && !first) {
            continue;  // read_actions() waits, so this does not keep the processor busy
        }
        if (painter.width() != window.width() || painter.height() != window.height()) {
            painter.resize(window.width(), window.height());
        }
        painter.draw_share(share, options.enlarge);
        const Camera camera = flight.gaze.camera(flight.eye, kAngle, painter.width(), painter.height());
        loader.choose(camera, items);
        painter.draw(camera, items);

        if (test && all_there) {
            gaps += loader.state().gaps > 0 ? 1 : 0;
            late += loader.state().late > 0 ? 1 : 0;
            most_late = std::max(most_late, loader.state().late);
        }
        since_numbers += passed;
        if (const bool near = world_ends_near(loader, flight.eye); near != at_edge) {
            at_edge = near;
            since_numbers = kNumbersEvery;
        }
        if (since_numbers >= kNumbersEvery) {
            since_numbers = 0;
            std::string lines;
            if (numbers) {
                const FrameTimes times = timer.times();
                lines = std::format("{:.0f} frames a second, slow ones {:.1f} ms\n{:.2f} million triangles in {} sections, {} draw calls\n{:.0f} {:.0f} {:.0f}   {:.0f} MB of world, {:.0f} MB on the card",
                                    times.average > 0 ? 1 / times.average : 0, times.slow * 1000, static_cast<double>(painter.numbers().triangles) / 1e6, painter.numbers().sections,
                                    painter.numbers().calls, flight.eye.x, flight.eye.y, flight.eye.z, static_cast<double>(loader.state().memory) / 1e6, static_cast<double>(painter.numbers().reserved_bytes) / 1e6);
            }
            if (numbers) {
                lines += std::format("\nthe card is done {:.1f} ms after a picture is handed in\n{} x {} pixels, {:.0f} %{}", painter.seconds_until_done() * 1000, painter.scene_width(), painter.scene_height(), share * 100, automatic ? ", automatic" : "");
                lines += share < 1 ? std::format(", enlarged to {} x {} by {}", painter.width(), painter.height(), options.enlarge == Enlarge::fsr1 ? "FSR 1" : "mixing") : "";
            }
            if (at_edge) {
                lines += std::string(lines.empty() ? "" : "\n") + "The world ends here.";
            }
            if (!test && !window.holds_mouse()) {
                lines += std::string(lines.empty() ? "" : "\n") + "Click to go on, Esc to quit";
            }
            painter.write(lines);
        }
        window.show();
        if (first && !items.empty()) {
            first = false;
            std::println("first picture after {:.0f} ms", since_start.milliseconds());
        }
        if (!all_there && !items.empty() && loader.state().under_way == 0 && loader.state().late == 0) {
            all_there = true;
            scopes = profiler::scopes();
            std::println("everything in full detail after {:.0f} ms", since_start.milliseconds());
        }
    }
    for (const std::string& problem : loader.state().problems) {
        std::println(stderr, "{}", problem);
    }
    if (test && !frames.empty()) {
        std::ranges::sort(frames);
        double sum = 0;
        for (const double one : frames) {
            sum += one;
        }
        std::println("{} frames of {} x {}, {:.2f} ms each, one in a hundred longer than {:.2f} ms, longest {:.2f} ms; {} triangles, {} commands in {} calls; {:.0f} MB on the card", frames.size(),
                     painter.width(), painter.height(), sum * 1000 / static_cast<double>(frames.size()), frames[frames.size() * 99 / 100] * 1000, frames.back() * 1000, painter.numbers().triangles,
                     painter.numbers().commands, painter.numbers().calls, static_cast<double>(painter.numbers().reserved_bytes) / 1e6);
        std::println("the card was done {:.2f} ms after the last picture was handed in", painter.seconds_until_done() * 1000);
        if (ENGINE_PROFILER != 0) {
            const double each = static_cast<double>(profiler::scopes() - scopes) / static_cast<double>(frames.size()), cost = profiler::seconds_of_a_scope();
            std::println("the profiler: {:.0f} scopes a frame on all threads, {:.0f} ns each, {:.3f} % of a frame", each, cost * 1e9, each * cost * static_cast<double>(frames.size()) / sum * 100);
        }
        std::println("{} pictures with a gap, {} with something too coarse ({} places at worst); {:.0f} MB of world at most", gaps, late, most_late, static_cast<double>(loader.state().most_memory) / 1e6);
        if (!options.route.empty()) {
            std::println("{} of {} places reached; at {:.0f} {:.0f} {:.0f} after {:.0f} s", runner.reached(), options.route.size() / 2, flight.eye.x, flight.eye.y, flight.eye.z, flown);
        }
        write_png(options.picture, painter.width(), painter.height(), painter.rgb());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    try {
        name_this_thread("frames");
        options = read_options(argc, argv);
        std::filesystem::create_directories(options.traces);
        profiler::write_when_crashing(options.traces / "crash.json");
        return play(options);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        try {
            profiler::write_trace(options.traces / "crash.json");
        } catch (const std::exception&) {  // the first trouble is the one to tell of
        }
        return 1;
    }
}
