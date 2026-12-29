// Walk and fly through saved regions in a window:
//   engine_play [FOLDER] [--from X,Y,Z,TO_X,Y,Z] [--view METRES] [--memory MB] [--sharp SHARE|auto] [--enlarge linear|fsr1] [--smooth SAMPLES] [--through-walls] [--creatures N] [--route X,Z,X,Z...] [--settings FILE] [--worlds FOLDER] [--list FILE] [--test SECONDS,WIDTH,HEIGHT PICTURE.png]
// --sharp 0.67 draws the scene with two thirds of the pixels each way, 0.5 at least, and enlarges it. With "auto" the time a
// frame takes decides. --enlarge says how. --smooth is 1, 2, 4 or 8.
// --route: in a test, run from place to place instead, until the last one or until something stays in the way.
// --through-walls flies freely, without a body that walls could stop.
// --creatures: so many walk about near the player. Without it 1, but none in a test, where it could stand in the way.
// --settings: where the player's settings are kept; usually in their folder for such things. A test keeps none without it.
// --worlds: where the worlds that were played are saved, in the same way.
// --list: a test begins in the start menu and plays this written list, see play_list.hpp. Its pictures lie beside PICTURE.png.
// --test opens nothing on the desktop: it goes straight ahead for some seconds, saves the last picture and says how fast it was.
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <numbers>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/base/frame_pace.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/change/world_save.hpp"
#include "engine/creatures/creatures.hpp"
#include "engine/hands/hands.hpp"
#include "engine/hands/player_state.hpp"
#include "engine/menu/game_menu.hpp"
#include "engine/menu/hud.hpp"
#include "engine/menu/settings.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/tools/play/play_list.hpp"
#include "engine/tools/play/row_pictures.hpp"
#include "engine/view/auto_share.hpp"
#include "engine/view/figures.hpp"
#include "engine/view/flight.hpp"
#include "engine/view/land_changes.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr float kAngle = 80;         // of view, from left to right
constexpr double kNumbersEvery = 0.5;
constexpr double kPatience = 8;       // seconds without coming closer before someone on a --route gives up
constexpr double kEdgeNear = 2;       // metres from the end of the world at which the player is told of it
constexpr double kTestStarts = 180;   // seconds within which a --test must have loaded everything
constexpr double kGoal = 1.0 / 60;    // seconds a frame may take before "automatic" draws fewer pixels

struct Options {
    std::filesystem::path folder = std::filesystem::path(PROJECT_DIR) / "build/regions";
    std::vector<double> from{24.5, 13.7, -35.5, -60, 24, 20};  // the crossing before Flinders Street Station
    std::optional<double> view, sharp;  // instead of what the settings say, for this time. A share of 0 is automatic
    double memory = 1000;
    Enlarge enlarge = Enlarge::fsr1;
    int smooth = 4;
    bool through_walls = false;
    std::optional<std::size_t> creatures;
    std::vector<double> test;  // seconds, width, height
    std::vector<double> route;
    std::filesystem::path picture, settings;
    std::filesystem::path worlds, list;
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
            out.sharp = share == "auto" ? 0 : std::clamp(tools::numbers(std::string(share).c_str()).at(0), 0.5, 1.0);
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
        } else if (word == "--creatures") {
            out.creatures = static_cast<std::size_t>(std::clamp(tools::numbers(next()).at(0), 0.0, 20000.0));
        } else if (word == "--route") {
            out.route = tools::numbers(next());
            if (out.route.empty() || out.route.size() % 2 != 0) {
                throw std::invalid_argument("--route needs x and z of each place");
            }
        } else if (word == "--settings") {
            out.settings = next();
        } else if (word == "--worlds") {
            out.worlds = next();
        } else if (word == "--list") {
            out.list = next();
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
            .crouch = a.is_held(Action::crouch), .run = a.is_held(Action::sprint), .fly = fly,
            .strike = a.is_held(Action::attack) || a.was_pressed(Action::attack), .use = a.is_held(Action::use) || a.was_pressed(Action::use),
            .pick = a.is_held(Action::pick) || a.was_pressed(Action::pick), .slot = a.slot, .scroll = a.scroll};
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

bool world_ends_near(const WorldLoader& loader, Place at) {
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (loader.ends_at({at.x + x * kEdgeNear, at.y, at.z + z * kEdgeNear})) {
            return true;
        }
    }
    return false;
}

double worked_by_this_thread() {  // milliseconds; without the time in which it waited, for the card or for its turn on the processor
    timespec now{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<double>(now.tv_sec) * 1e3 + static_cast<double>(now.tv_nsec) / 1e6;
}

// Where the time of a frame went, in milliseconds. `creatures` is a part of `game`; `worked` is measured over all of it.
struct FrameParts {
    double game = 0, creatures = 0, choosing = 0, painting = 0, worked = 0;
};

// What a --test has seen, one entry for each frame.
struct Measured {
    std::vector<double> frames;                     // seconds
    double seconds = 0, halted = 0;                 // halts are no frames, and their time is counted apart
    std::size_t halts = 0;
    std::size_t gaps = 0, late = 0, most_late = 0;  // pictures with a gap, with something too coarse, and how much at worst

    FrameParts of_longest;
    double longest = 0;

    void note(const FramePace::Frame& frame, const LoadState& state, const FrameParts& parts) {
        if (frame.halted) {
            ++halts;
            halted += frame.passed;
        } else {
            frames.push_back(frame.passed);
            if (frame.passed > longest) {
                longest = frame.passed;
                of_longest = parts;
            }
            seconds += frame.passed;
        }
        gaps += state.gaps > 0 ? 1 : 0;
        late += state.late > 0 ? 1 : 0;
        most_late = std::max(most_late, state.late);
    }
    void print(const CardPainter& painter, const LoadState& state) {
        std::ranges::sort(frames);
        std::println("{} frames of {} x {}, {:.2f} ms each, one in a hundred longer than {:.2f} ms, longest {:.2f} ms; {} triangles, {} commands in {} calls; {:.0f} MB on the card", frames.size(),
                     painter.width(), painter.height(), seconds * 1000 / static_cast<double>(frames.size()), frames[frames.size() * 99 / 100] * 1000, frames.back() * 1000, painter.numbers().triangles,
                     painter.numbers().commands, painter.numbers().calls, static_cast<double>(painter.numbers().reserved_bytes) / 1e6);
        std::println("in the longest frame: game {:.1f} ms, {:.1f} of it for the creatures; choosing what is seen {:.1f}; painting and showing {:.1f}. In all of it this thread worked {:.1f} ms",
                     of_longest.game, of_longest.creatures, of_longest.choosing, of_longest.painting, of_longest.worked);
        std::println("{} pictures with a gap, {} with something too coarse ({} places at worst); {:.0f} MB of world at most", gaps, late, most_late, static_cast<double>(state.most_memory) / 1e6);
        if (halts > 0) {
            std::println("left out: {} halts, {:.0f} ms together", halts, halted * 1000);
        }
    }
};

// How many pixels the scene is drawn with. The player's share, or what the time of a frame allows.
class Sharpness {
public:
    void next_step(Settings& settings) const {  // 100 %, 77 %, ... 50 %, automatic, and from the start
        const auto lower = std::ranges::find_if(kShares, [&](double one) { return one < settings.share; });
        settings.share = settings.share <= 0 ? 1 : lower == kShares.end() ? 0 : *lower;
    }
    // `least`: seconds that a frame takes in any case, by the screen's beat or the player's limit
    double share(const Settings& settings, const FramePace::Frame& frame, double least) {
        if (settings.share > 0) {
            chooser_ = AutoShare(kGoal);
            return settings.share;
        }
        chooser_.set_goal(std::max(kGoal, least));
        return frame.halted ? chooser_.share() : chooser_.next(frame.passed);  // a halt is no fault of the graphics card
    }

private:
    AutoShare chooser_{kGoal};
};

std::string numbers_of(const CardPainter& painter, const LoadState& state, FrameTimes times, Place eye, const Options& options, double share, bool automatic) {
    const CardNumbers& drawn = painter.numbers();
    std::string out = std::format("{:.0f} frames a second, slow ones {:.1f} ms, slowest {:.0f} ms\n{:.2f} million triangles in {} sections, {} draw calls\n{:.0f} {:.0f} {:.0f}   {:.0f} MB of world, {:.0f} MB on the card",
                                  times.average > 0 ? 1 / times.average : 0, times.slow * 1000, times.worst * 1000, static_cast<double>(drawn.triangles) / 1e6, drawn.sections, drawn.calls, eye.x, eye.y, eye.z,
                                  static_cast<double>(state.memory) / 1e6, static_cast<double>(drawn.reserved_bytes) / 1e6);
    out += std::format("\n{} x {} pixels, {:.0f} %{}", painter.scene_width(), painter.scene_height(), share * 100, automatic ? ", automatic" : "");
    if (share < 1) {
        out += std::format(", enlarged to {} x {} by {}", painter.width(), painter.height(), options.enlarge == Enlarge::fsr1 ? "FSR 1" : "mixing");
    }
    return out;
}

// How long the creatures take in a step, once all of them are there.
struct StepTimes {
    std::vector<double> all;  // milliseconds
    double in_this_frame = 0;
    void note(double milliseconds) {
        in_this_frame += milliseconds;
        if (all.size() < 100'000) {
            all.push_back(milliseconds);
        }
    }
};

// One world being played, from the moment it is chosen. Another world gets another one of these.
class Session {
public:
    // Without a folder nothing is saved. Throws std::runtime_error if there is a save that cannot be used.
    Session(std::string name, const std::filesystem::path& folder, WorldSource& source, Painter& painter, Errands& errands, const LoadRules& rules, std::span<const double> from, bool through_walls, std::size_t creatures)
        : name_(std::move(name)), save_(folder.empty() ? nullptr : std::make_unique<WorldSave>(folder, kRegionEdge)), errands_(errands), loader_(source, painter, errands, rules, save_.get()),
          changes_(loader_, land_, jobs_), painter_(painter), creatures_(things_, jobs_), wanted_creatures_(creatures), through_walls_(through_walls), player_({}) {
        const Gaze gaze = Gaze::towards({from[0], from[1], from[2]}, {from[3], from[4], from[5]});
        PlayerState state{.feet = {from[0], from[1] - static_cast<double>(Pace{}.eyes), from[2]}, .yaw = gaze.yaw, .pitch = gaze.pitch};
        std::ranges::copy(replica::first_row(), state.row.begin());
        if (save_) {
            if (const std::optional<Bytes> kept = save_->kept(kPlayer)) {
                state = player_state_from(*kept).value_or(state);
            }
        }
        player_.put(state.feet);
        player_.frame(land_.cells(), land_.solids(), 0, {.turn_right = static_cast<float>(state.yaw), .turn_up = static_cast<float>(state.pitch)});
        flying_ = state.flying;
        hands_.slot = state.slot;
        for (std::size_t i = 0; i < kRow; ++i) {
            hands_.row[i] = state.row[i].empty() ? kUnknown : loader_.names().number(state.row[i]);
        }
        look_through_eyes();
    }

    // While it is paused the land still loads, but nobody moves.
    void step(const Actions& actions, double seconds, bool paused) {
        if (through_walls_) {
            if (!paused) {
                flight_.step(actions, seconds);
            }
            loader_.update(flight_.eye, paused ? engine::Vec3{} : flight_.velocity);
            return;
        }
        loader_.update(player_.eye().at, paused ? engine::Vec3{} : player_.walker().body.velocity);
        land_.update(loader_);
        if (!paused) {
            flying_ = flying_ != actions.was_pressed(Action::fly);
            player_.frame(LandWithCreatures<LoadedLand>{land_, creatures_}, seconds, wishes_of(actions, flying_), [&](const Walker& walker, const Wishes& now) {
                {
                    Ground ground(land_.cells(), land_.solids());
                    creatures_.near(walker.body, kArm, near_);
                    step_hands(ground, land_.hands(), hands_, walker, near_, now, {}, 1.0F / 60, deed_);
                }
                if (!deed_.empty()) {
                    changes_.change(deed_);
                }
                changes_.end_step();
                const bool all_here = creatures_.size() >= wanted_creatures_;
                const Stopwatch watch;
                for (int i = 0; i < kNewInAStep && creatures_.size() < wanted_creatures_; ++i) {
                    creatures_.settle(land_.cells(), land_.solids(), walker.body, 6, wanted_creatures_ > 50 ? 120 : 20);
                }
                creatures_.step(land_.cells(), land_.solids(), walker.body);
                if (all_here) {
                    creature_steps_.note(watch.milliseconds());
                }
            });
            look_through_eyes();
        }
        if (save_) {
            keep_player();  // in every frame, so that a save holds the player and the world of the same moment
            if ((since_kept_ += seconds) > 1) {
                since_kept_ = 0;
                if (const std::size_t regions = loader_.state().regions; regions != seen_regions_) {  // only new land can bring new ones
                    seen_regions_ = regions;
                    misfits_ = save_->misfits().size();
                }
            }
            save_->update(seconds, errands_);
        }
    }

    // Everything to the disk, now. Returns what went wrong, or nothing.
    std::string save() {
        if (!save_) {
            return {};
        }
        keep_player();
        return save_->save();
    }
    // What the player should be told, each thing once.
    std::vector<std::string> take_problems() {
        std::vector<std::string> out;
        for (const std::vector<std::string>& all = loader_.state().problems; told_ < all.size(); ++told_) {
            std::println(stderr, "{}", all[told_]);
            out.push_back(all[told_]);
        }
        if (!save_) {
            return out;
        }
        std::ranges::move(save_->take_problems(), std::back_inserter(out));
        if (misfits_ > told_misfits_) {  // the regions were made anew from another map since
            told_misfits_ = misfits_;
            out.push_back(std::format("The land has changed: {} of your changes do not fit there now. They are kept", misfits_));
        }
        return out;
    }
    bool is_saved() const { return save_ != nullptr; }

    std::array<std::string, kRow> row() {  // the names; empty where nothing lies
        std::array<std::string, kRow> out;
        std::ranges::transform(hands_.row, out.begin(), [&](CellId id) { return id == kUnknown ? std::string() : loader_.names().name(id); });
        return out;
    }
    std::size_t chosen() const { return hands_.slot; }
    std::optional<BoxEdges> looked_at() const {
        if (through_walls_ || !hands_.seen) {
            return std::nullopt;
        }
        const Outline outline = outline_of(land_.solids(), *hands_.seen);
        return BoxEdges{outline.low, outline.high};
    }
    std::string name_of_cell(Int3 cell) {
        const CellId id = CellReader(land_.cells()).at(cell);
        return id == kUnknown ? "nothing loaded" : loader_.names().name(id);
    }

    // The creatures in view, for the picture that comes now.
    void show_creatures(const Camera& camera, std::vector<DrawItem>& items) {
        if (!figures_) {
            const CellId kind = loader_.names().number(std::string(replica::creature_look()));
            if (const LookTable* const looks = loader_.looks_of(kind)) {
                figures_.emplace(painter_, *looks, kind, standing_figure());
            }
        }
        if (figures_) {
            figures_->add<Head>(things_, camera, static_cast<float>(player_.share()), 200, items);
        }
    }
    std::size_t creatures() const { return creatures_.size(); }
    StepTimes& creature_steps() { return creature_steps_; }

    const std::string& name() const { return name_; }
    WorldLoader& loader() { return loader_; }
    Place eye() const { return flight_.eye; }
    Place feet() const { return place_of(player_.walker().body.at); }
    const Gaze& gaze() const { return flight_.gaze; }

private:
    static constexpr std::string_view kPlayer = "player";
    static constexpr double kArm = 6;  // metres: nothing is built further away
    static constexpr int kNewInAStep = 8;

    void look_through_eyes() {
        const Eye eye = player_.eye();
        flight_.eye = eye.at;
        flight_.gaze = {static_cast<double>(eye.yaw), static_cast<double>(eye.pitch)};
    }
    void keep_player() {
        PlayerState state{.feet = feet(), .yaw = flight_.gaze.yaw, .pitch = flight_.gaze.pitch, .flying = flying_, .slot = hands_.slot};
        for (std::size_t i = 0; i < kRow; ++i) {
            state.row[i] = hands_.row[i] == kUnknown ? std::string() : loader_.names().name(hands_.row[i]);
        }
        save_->keep(kPlayer, to_bytes(state));
    }

    std::string name_;
    // In this order: loading reads from the save, so the loader has to go first.
    std::unique_ptr<WorldSave> save_;
    Errands& errands_;
    Jobs jobs_;
    WorldLoader loader_;
    LoadedLand land_;
    LandChanges changes_;
    Painter& painter_;
    Things things_;  // all that lives here
    Creatures creatures_;
    std::size_t wanted_creatures_;
    std::vector<Body> near_;
    std::optional<Figures> figures_;
    StepTimes creature_steps_;
    bool through_walls_, flying_ = false;
    Flight flight_;  // the eye, also of someone who walks
    Player player_;
    Hands hands_;
    Deed deed_;
    double since_kept_ = 0;
    std::size_t misfits_ = 0, told_misfits_ = 0, seen_regions_ = 0, told_ = 0;  // told_: problems of the loader
};

// When something goes wrong in the middle of the game, such as a lost graphics card, the world is all right and can still be saved.
// What went wrong goes on its way, whatever comes of the saving.
class SaveInTrouble {
public:
    explicit SaveInTrouble(std::optional<Session>& session) : session_(session) {}
    SaveInTrouble(const SaveInTrouble&) = delete;
    SaveInTrouble& operator=(const SaveInTrouble&) = delete;
    ~SaveInTrouble() {
        if (std::uncaught_exceptions() == before_ || !session_ || !session_->is_saved()) {
            return;
        }
        try {
            const std::string problem = session_->save();
            std::println(stderr, "{}", problem.empty() ? "The world is saved." : problem);
        } catch (const std::exception& error) {
            std::fputs(error.what(), stderr);
        }
    }

private:
    std::optional<Session>& session_;
    int before_ = std::uncaught_exceptions();
};

int play(const Options& options) {
    const Stopwatch since_start;
    const bool test = !options.test.empty();
    const std::size_t creatures = options.creatures.value_or(test ? 0 : 1);
    if (!has_regions(options.folder)) {
        std::println(stderr, "No regions in {}. engine_export makes them; see engine/README.md.", options.folder.string());
        return 1;
    }
    const std::filesystem::path home = settings_folder("victoria");
    const std::filesystem::path settings_file = !options.settings.empty() ? options.settings : test || home.empty() ? "" : home / "settings.txt";
    Settings kept = settings_file.empty() ? Settings{} : load_settings(settings_file);
    const bool teaches = !test || !settings_file.empty();  // shows the keys that were never used
    Settings settings = kept;  // with what the command line says instead
    settings.view = options.view.value_or(settings.view);
    settings.share = options.sharp.value_or(settings.share);

    std::string why;
    const std::unique_ptr<Card> card = Card::open(test ? Desktop::none : Desktop::yes, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return test ? 77 : 1;  // 77: a test that cannot be done here
    }
    std::println("{}", card->name());
    if (test) {
        keep_driver_loaded();  // so that a report of lost memory can name the driver
    }
    CardPainter painter(*card, 64, 64, options.smooth);
    SdlWindow window(*card, painter, "Victoria", test ? static_cast<int>(options.test[1]) : 1280, test ? static_cast<int>(options.test[2]) : 720);
    replica::RegionFolder world(options.folder, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    // One thread for the frames and one for the desktop; the rest may load.
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = settings.view;
    rules.memory = static_cast<std::size_t>(options.memory * 1e6);
    const std::filesystem::path worlds_folder = !options.worlds.empty() ? options.worlds : test || data_folder("victoria").empty() ? "" : data_folder("victoria") / "worlds";
    const SavedWorlds saved(worlds_folder);
    std::vector<std::string> worlds;  // the one played last comes first
    if (!worlds_folder.empty()) {
        for (const SavedWorlds::World& one : saved.list()) {
            worlds.push_back(one.name);
        }
    }
    std::optional<Session> session;
    const SaveInTrouble save_in_trouble(session);
    // False, and a world without a save behind the menu, if the one that was wanted cannot be used.
    std::string trouble;
    bool stood_still = false;  // since the last frame began, for a reason that has nothing to do with speed
    const auto enter = [&](const std::string& name) {
        stood_still = true;
        session.reset();  // first, so that the card and the memory never hold two worlds
        try {
            session.emplace(name, name.empty() || worlds_folder.empty() ? "" : saved.folder_of(name), world, painter, errands, rules, options.from, options.through_walls, creatures);
            return true;
        } catch (const std::exception& error) {
            trouble = error.what();
            session.emplace("", "", world, painter, errands, rules, options.from, options.through_walls, creatures);
            return false;
        }
    };
    // Behind the start menu lies the world that was played last, so that going on with it takes no time.
    enter(worlds.empty() ? "" : worlds.front());

    GameMenu menu("Victoria", settings, worlds);
    tools::RowPictures pictures(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt", errands);
    const Hints hints(usual_hints());
    Messages messages;
    FreshPresses fresh;
    Flat flat;
    const auto save_settings_now = [&] {
        if (!settings_file.empty() && !save_settings(settings_file, kept)) {
            messages.say("The settings could not be saved");
        }
    };
    // Makes everything follow the settings, after a change and at the start.
    FramePace pace;
    SleepWatch sleep_watch;
    bool follows_beat = true;
    const auto follow_settings = [&] {
        const LookRules usual;
        window.look_by({.mouse = usual.mouse * static_cast<float>(settings.mouse), .stick = usual.stick, .mouse_turned = settings.mouse_turned});
        rules.view = settings.view;
        session->loader().see(settings.view);
        if (window.fills_screen() != settings.full_screen) {
            window.fill_screen(settings.full_screen);
        }
        if (follows_beat != settings.follow_beat) {
            if (window.follow_beat(settings.follow_beat)) {
                follows_beat = settings.follow_beat;
            } else {
                messages.say("This screen always waits for whole pictures", 5);
                kept.follow_beat = settings.follow_beat = follows_beat;
            }
        }
        pace.limit_to(settings.most_frames);
        menu.show(settings);
    };
    follow_settings();
    UnsavedWarning unsaved;
    const auto start_playing = [&](const std::string& name) {
        if (session->name() != name && !enter(name)) {
            messages.say(trouble, 10);
            return;
        }
        std::erase(worlds, name);
        worlds.insert(worlds.begin(), name);
        menu.know_worlds(worlds);
        menu.close();
        unsaved.forget();
        fresh.forget_held();
        window.hold_mouse(!test);
    };
    // True if it may be left now.
    const auto save_world = [&] {
        const std::string problem = session->save();
        const bool may_leave = unsaved.may_leave(problem);
        if (problem.empty()) {
            if (session->is_saved() && !session->name().empty()) {
                messages.say("Saved");
            }
        } else {
            messages.say(problem + ". Once more leaves without saving", 10);
        }
        return may_leave;
    };
    tools::PlayList list = options.list.empty() ? tools::PlayList() : tools::PlayList(options.list);
    const bool listed = !options.list.empty();
    if (!test || listed) {
        menu.open_start();
    }
    if (!trouble.empty()) {
        messages.say(trouble, 10);
    }

    std::vector<DrawItem> items;
    FrameTimer timer;
    Sharpness sharpness;
    bool numbers = test && !listed, first = true, all_there = false, over = false;
    double since_numbers = kNumbersEvery;
    std::string number_lines;
    Measured measured;
    FrameParts parts;  // of the frame before, until the next begins
    double worked_before = 0;
    Runner runner(options.route);
    while (!over) {
        sleep_exactly(pace.wait(since_start.seconds()));
        const bool slept = sleep_watch.slept();
        const FramePace::Frame frame = pace.next(since_start.seconds(), std::exchange(stood_still, false) || slept);
        const double passed = frame.passed, seconds = listed ? tools::PlayList::kFrame : frame.world;
        if (!frame.halted) {
            timer.add(passed);
        }
        const double worked_now = worked_by_this_thread();
        parts.worked = worked_now - std::exchange(worked_before, worked_now);
        const FrameParts last = std::exchange(parts, {});
        stood_still = !window.visible();  // reading waits then
        Actions actions = window.read_actions(seconds);
        stood_still = stood_still || !window.visible();
        std::optional<std::string> picture;
        if (listed) {
            if (list.done()) {
                std::println("the list was played to its end");
                break;
            }
            const LoadState& state = session->loader().state();
            picture = list.step({.eye = session->eye(), .feet = session->feet(), .yaw = session->gaze().yaw, .pitch = session->gaze().pitch,
                                 .all_loaded = !items.empty() && state.under_way == 0 && state.late == 0, .name_of_cell = [&](Int3 cell) { return session->name_of_cell(cell); }},
                                actions);
        } else if (test && all_there) {
            if (options.route.empty()) {
                actions.forward = 1;
            } else if (!runner.run(session->eye(), session->gaze().yaw, seconds, actions)) {
                break;
            }
            measured.note(frame, session->loader().state(), last);
        }
        if (test && !listed && measured.seconds >= options.test[0]) {
            break;
        }
        if (actions.wants_to_close && save_world()) {
            break;
        }

        if (actions.was_pressed(Action::full_screen)) {
            kept.full_screen = settings.full_screen = !window.fills_screen();
            follow_settings();
            save_settings_now();
        }
        if (actions.was_pressed(Action::numbers)) {
            numbers = !numbers;
            since_numbers = kNumbersEvery;
        }
        if (actions.was_pressed(Action::fewer_pixels)) {
            sharpness.next_step(settings);
            kept.share = settings.share;
            menu.show(settings);
            save_settings_now();
            since_numbers = kNumbersEvery;
        }

        if (menu.is_open()) {
            if (const std::optional<MenuWish> wish = menu.step(actions.menu, window.width(), window.height())) {
                switch (wish->what) {
                    case MenuWish::What::play:
                    case MenuWish::What::create: start_playing(wish->name); break;
                    case MenuWish::What::go_on: start_playing(session->name()); break;
                    case MenuWish::What::to_start:
                        if (save_world()) {
                            menu.open_start();
                        }
                        break;
                    case MenuWish::What::quit: over = save_world(); break;
                    case MenuWish::What::changed:
                        menu.copy(wish->name, settings);
                        menu.copy(wish->name, kept);
                        follow_settings();
                        save_settings_now();
                        break;
                    case MenuWish::What::show_keys:
                        kept.known_keys.clear();
                        settings.known_keys.clear();
                        save_settings_now();
                        break;
                }
            }
            actions = {};  // nothing of it is meant for the game
        } else {
            fresh.step(actions);
            if (teaches && hints.step(actions, settings.known_keys)) {
                kept.known_keys = settings.known_keys;
                save_settings_now();
            }
            if (actions.was_pressed(Action::menu)) {
                window.hold_mouse(false);
                menu.open_pause();
                actions = {};
            }
        }
        window.take_text(menu.is_open() && menu.pages().wants_words());

        const double share = sharpness.share(settings, frame, std::max(follows_beat ? window.beat() : 0, settings.most_frames > 0 ? 1 / settings.most_frames : 0));
        const bool paused = menu.is_open();
        const Stopwatch game_watch;
        session->step(actions, seconds, paused);
        parts.game = game_watch.milliseconds();
        parts.creatures = std::exchange(session->creature_steps().in_this_frame, 0);
        WorldLoader& loader = session->loader();
        // The first picture is drawn in any case: some desktops call a window covered until it has shown something.
        if (!window.visible() && !first) {
            continue;  // read_actions() waits, so this does not keep the processor busy
        }
        if (painter.width() != window.width() || painter.height() != window.height()) {
            painter.resize(window.width(), window.height());
        }
        painter.draw_share(share, options.enlarge);
        const Camera camera = session->gaze().camera(session->eye(), kAngle, painter.width(), painter.height());
        const Stopwatch choosing_watch;
        loader.choose(camera, items);
        if (!items.empty()) {
            session->show_creatures(camera, items);
        }
        parts.choosing = choosing_watch.milliseconds();

        const int width = painter.width(), height = painter.height();
        for (const std::string& problem : session->take_problems()) {
            messages.say(problem, 8);
        }
        if (test && !listed && !all_there && since_start.seconds() > kTestStarts) {
            std::println(stderr, "after {:.0f} s the land round the start is still not there", since_start.seconds());
            return 1;
        }
        messages.step(seconds);
        flat.clear();
        const std::array<std::string, kRow> row = session->row();
        pictures.want(row);
        if (!paused) {
            if (world_ends_near(loader, session->eye())) {
                messages.say("The world ends here", 0.5);
            }
            if (items.empty()) {
                messages.say("Loading...", 0.2);
            }
            Hud hud{.chosen = session->chosen()};
            std::ranges::transform(row, std::back_inserter(hud.row), [&](const std::string& name) { return pictures.of(name); });
            hud.draw(flat, width, height);
            if (teaches) {
                hints.draw(flat, width, height, settings.known_keys);
            }
        }
        since_numbers += passed;
        if (numbers && since_numbers >= kNumbersEvery) {
            since_numbers = 0;
            number_lines = numbers_of(painter, loader.state(), timer.times(), session->eye(), options, share, settings.share <= 0);
        }
        if (numbers) {
            const int size = letter_size(height);
            flat.text(4 * size, 4 * size, size, number_lines, {240, 240, 240});
        }
        if (paused) {
            menu.draw(flat, width, height);
        }
        messages.draw(flat, width, height);
        const Stopwatch painting_watch;
        painter.put_on_top(flat);
        painter.show_edges(paused ? std::nullopt : session->looked_at());
        painter.draw(camera, items);
        window.show();
        parts.painting = painting_watch.milliseconds();
        if (picture) {
            write_png(options.picture.parent_path() / (*picture + ".png"), width, height, painter.rgb());
        }
        if (first && !items.empty()) {
            first = false;
            std::println("first picture after {:.0f} ms", since_start.milliseconds());
        }
        if (!all_there && !items.empty() && loader.state().under_way == 0 && loader.state().late == 0) {
            all_there = true;
            std::println("everything in full detail after {:.0f} ms", since_start.milliseconds());
        }
    }
    const LoadState& state = session->loader().state();
    session->take_problems();  // so that all of them are printed
    if (test) {
        if (!measured.frames.empty()) {
            measured.print(painter, state);
            if (std::vector<double> times = session->creature_steps().all; !times.empty()) {
                std::ranges::sort(times);
                std::println("{} creatures: half of the steps took less than {:.2f} ms, 99 % less than {:.2f} ms, the longest {:.2f} ms", session->creatures(), times[times.size() / 2], times[times.size() * 99 / 100], times.back());
            }
        }
        if (!options.route.empty()) {
            std::println("{} of {} places reached; at {:.0f} {:.0f} {:.0f} after {:.0f} s", runner.reached(), options.route.size() / 2, session->eye().x, session->eye().y, session->eye().z, measured.seconds);
        }
        write_png(options.picture, painter.width(), painter.height(), painter.rgb());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return play(read_options(argc, argv));
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
