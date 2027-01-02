#include "engine/tools/play/game.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <iterator>
#include <print>
#include <utility>

#include "engine/base/log.hpp"
#include "engine/tools/play/keys.hpp"
#include "engine/tools/play/numbers.hpp"
#include "engine/view/auto_share.hpp"
#include "engine/view/eye.hpp"

namespace tools {

using namespace engine;

namespace {

constexpr float kAngle = 80;  // of view, from left to right
constexpr double kNumbersEvery = 0.5;
constexpr double kEdgeNear = 2;  // metres from the end of the world at which the player is told of it

std::filesystem::path settings_file(const Options& options) {
    const std::filesystem::path home = settings_folder("victoria");
    return !options.settings.empty() ? options.settings : options.is_test() || home.empty() ? "" : home / "settings.txt";
}

std::filesystem::path worlds_folder(const Options& options) {
    return !options.worlds.empty() ? options.worlds : options.is_test() || !options.record.empty() || data_folder("victoria").empty() ? "" : data_folder("victoria") / "worlds";
}

Settings usual_settings() { return {.bindings = Bindings(kKeys)}; }

Settings settings_now(Settings kept, const Options& options) {
    kept.view = options.view.value_or(kept.view);
    kept.share = options.sharp.value_or(kept.share);
    kept.shadows = options.shadows.value_or(kept.shadows);
    return kept;
}

ShadowQuality quality_of(const std::string& shadows) { return shadows == "off" ? ShadowQuality::off : shadows == "fine" ? ShadowQuality::fine : ShadowQuality::normal; }

LoadRules load_rules(const Settings& settings, const Options& options) {
    LoadRules rules;
    rules.view = settings.view;
    rules.memory = static_cast<std::size_t>(options.memory * 1e6);
    return rules;
}

std::vector<std::string> names_of(const SavedWorlds& saved, bool any) {
    std::vector<std::string> out;
    if (any) {
        for (const SavedWorlds::World& one : saved.list()) {
            out.push_back(one.name);
        }
    }
    return out;
}

bool world_ends_near(const WorldLoader& loader, Place at) {
    for (const auto& [x, z] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
        if (loader.ends_at({at.x + x * kEdgeNear, at.y, at.z + z * kEdgeNear})) {
            return true;
        }
    }
    return false;
}

}  // namespace

// START

CityGame::CityGame(Host& host, WorldSource& source, const Options& options, const Stopwatch& since_start)
    : host_(host), source_(source), options_(options), since_start_(since_start), test_run_(options), settings_file_(settings_file(options)), kept_(settings_file_.empty() ? usual_settings() : load_settings(settings_file_, usual_settings())),
      settings_(settings_now(kept_, options)), teaches_(!options.is_test() || !settings_file_.empty()), rules_(load_rules(settings_, options)), worlds_folder_(worlds_folder(options)), saved_(worlds_folder_),
      worlds_(names_of(saved_, !worlds_folder_.empty())), menu_("Victoria", settings_, worlds_), pictures_(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt", host.errands()),
      shows_borders_(options.borders), numbers_(options.is_test() && options.list.empty()), since_numbers_(kNumbersEvery) {
    host_.painter().adapt_eye(EyeRules{});  // rooms are lit by lamps that are weak beside the sun
    // Behind the start menu lies the world that was played last, so that going on with it takes no time.
    const bool recording = !options.record.empty();
    if (recording) {
        thrown_away_.emplace();
    }
    enter(worlds_.empty() ? "" : worlds_.front());
    follow_settings();
    follow_bindings();
    if (recording) {
        if (!trouble_.empty()) {
            log_warning("recording", "{}", trouble_);  // why there is no save, before the recording is refused
        }
        session_->record(options.record, land_in(options.folder));
        std::println("written down in {}; the world itself is not kept", options.record.string());
        host_.window().hold_mouse(!options.is_test());
    } else if (!options.is_test() || !options.list.empty()) {
        menu_.open_start();
    }
    if (!trouble_.empty()) {
        messages_.say(trouble_, 10);
    }
}

// WORLDS

bool CityGame::enter(const std::string& name) {
    host_.halt();
    trouble_.clear();
    session_.reset();  // first, so that the card and the memory never hold two worlds
    const bool first = name.empty() && thrown_away_;  // another world, chosen in the menu, is not recorded
    const std::filesystem::path folder = first ? thrown_away_->folder() : name.empty() || worlds_folder_.empty() ? "" : saved_.folder_of(name);
    const std::size_t creatures = options_.creatures.value_or(options_.is_test() ? 0 : 1);
    try {
        session_.emplace(name, folder, source_, host_.painter(), host_.errands(), host_.jobs(), rules_, options_.from, options_.through_walls, creatures);
        return true;
    } catch (const std::exception& error) {
        trouble_ = error.what();
        session_.emplace("", "", source_, host_.painter(), host_.errands(), host_.jobs(), rules_, options_.from, options_.through_walls, creatures);
        return false;
    }
}

void CityGame::start_playing(const std::string& name) {
    if (session_->name() != name && !enter(name)) {
        messages_.say(trouble_, 10);
        return;
    }
    std::erase(worlds_, name);
    worlds_.insert(worlds_.begin(), name);
    menu_.know_worlds(worlds_);
    if (thrown_away_ && !name.empty()) {
        messages_.say("This world is not written down");
    }
    menu_.close();
    unsaved_.forget();
    fresh_.forget_held();
    host_.window().hold_mouse(!options_.is_test());
}

bool CityGame::save_world() {
    const std::string problem = session_->save();
    const bool may_leave = unsaved_.may_leave(problem);
    if (problem.empty()) {
        if (session_->is_saved() && !session_->name().empty()) {
            messages_.say("Saved");
        }
    } else {
        messages_.say(problem + ". Once more leaves without saving", 10);
    }
    return may_leave;
}

// SETTINGS

void CityGame::follow_settings() {
    const LookRules usual;
    host_.window().look_by({.mouse = usual.mouse * static_cast<float>(settings_.mouse), .stick = usual.stick, .mouse_turned = settings_.mouse_turned});
    rules_.view = settings_.view;
    session_->loader().see(settings_.view);
    if (!host_.follow({.share = settings_.share, .enlarge = options_.enlarge, .shadows = quality_of(settings_.shadows), .full_screen = settings_.full_screen, .follow_beat = settings_.follow_beat, .most_frames = settings_.most_frames})) {
        messages_.say("This screen always waits for whole pictures", 5);
        kept_.follow_beat = settings_.follow_beat = !settings_.follow_beat;
    }
    menu_.show(settings_);
}

std::string CityGame::keys_of(Control control, bool all) const {
    std::string out;
    for (const std::string& input : settings_.bindings.of(control)) {
        if (all || (out.empty() && !input.starts_with("pad "))) {
            out += (out.empty() ? "" : ", ") + host_.window().label_of(input);
        }
    }
    return out;
}

void CityGame::follow_bindings() {
    for (const std::string& unknown : host_.window().use_bindings(settings_.bindings)) {
        messages_.say("There is no \"" + unknown + "\" here, see the settings", 10);
    }
    menu_.show_keys([&](Control control) { return keys_of(control, true); });
    hints_ = Hints(usual_hints([&](Control control) { return keys_of(control, false); }));
}

void CityGame::save_settings_now() {
    if (!settings_file_.empty() && !save_settings(settings_file_, kept_)) {
        messages_.say("The settings could not be saved");
    }
}

// STEP

void CityGame::press_keys(const Actions& actions) {
    if (actions.was_pressed(Control::full_screen)) {
        kept_.full_screen = settings_.full_screen = !host_.window().fills_screen();
        follow_settings();
        save_settings_now();
    }
    if (actions.was_pressed(Control::numbers)) {
        numbers_ = !numbers_;
        since_numbers_ = kNumbersEvery;
    }
    if (actions.was_pressed(Action::borders)) {
        shows_borders_ = !shows_borders_;
    }
    if (actions.was_pressed(Control::fewer_pixels)) {
        kept_.share = settings_.share = next_share(settings_.share);
        follow_settings();
        save_settings_now();
        since_numbers_ = kNumbersEvery;
    }
}

void CityGame::answer(const MenuWish& wish) {
    switch (wish.what) {
        case MenuWish::What::play:
        case MenuWish::What::create: start_playing(wish.name); break;
        case MenuWish::What::go_on: start_playing(session_->name()); break;
        case MenuWish::What::to_start:
            if (save_world()) {
                menu_.open_start();
            }
            break;
        case MenuWish::What::quit:
            if (save_world()) {
                leave(0, Leave::after_picture);
            }
            break;
        case MenuWish::What::changed:
            menu_.copy(wish.name, settings_);
            menu_.copy(wish.name, kept_);
            follow_settings();
            save_settings_now();
            break;
        case MenuWish::What::bind:
        case MenuWish::What::usual_keys:
            if (wish.what == MenuWish::What::usual_keys) {
                settings_.bindings = settings_.bindings.usual();
            } else if (const std::optional<Control> control = settings_.bindings.control_named(wish.name)) {
                settings_.bindings.bind(*control, wish.input);
            }
            kept_.bindings = settings_.bindings;
            follow_bindings();
            save_settings_now();
            break;
        case MenuWish::What::show_keys:
            kept_.known_keys.clear();
            settings_.known_keys.clear();
            save_settings_now();
            break;
    }
}

void CityGame::use_menu(Actions& actions) {
    Window& window = host_.window();
    if (menu_.asks_for_key()) {
        actions.pressed.fill(false);  // the key is meant for the menu
    }
    press_keys(actions);
    if (menu_.is_open()) {
        if (const std::optional<MenuWish> wish = menu_.step(actions.menu, window.width(), window.height())) {
            answer(*wish);
        }
        actions = {};  // nothing of it is meant for the game
    } else {
        fresh_.step(actions);
        if (teaches_ && hints_.step(actions, settings_.known_keys)) {
            kept_.known_keys = settings_.known_keys;
            save_settings_now();
        }
        if (actions.was_pressed(Control::menu)) {
            window.hold_mouse(false);
            menu_.open_pause();
            actions = {};
        }
    }
    window.take_text(menu_.is_open() && menu_.pages().wants_words());
}

void CityGame::note_loading() {
    if (!saw_land_ && sees_land_) {
        saw_land_ = true;
        std::println("first picture after {:.0f} ms", since_start_.milliseconds());
    }
    if (all_there_) {
        return;
    }
    // Since when each has been there without a break.
    const auto note = [&](std::optional<double>& since, bool there) { since = there ? since.value_or(since_start_.milliseconds()) : std::optional<double>(); };
    note(land_since_, sees_land_ && session_->loader().state().all_there());
    note(light_since_, land_since_ && session_->all_there());
    note(sky_since_, host_.numbers().sky_ready);
    if (land_since_ && light_since_ && sky_since_) {
        all_there_ = true;
        test_run_.begin_measuring();
        std::println("everything in full detail after {:.0f} ms: the land after {:.0f}, its light after {:.0f}, the sky after {:.0f}", since_start_.milliseconds(), *land_since_, *light_since_, *sky_since_);
    }
}

// The first two seconds, in which everything is made for the first time.
void CityGame::note_start(const Frame& frame) {
    if (!options_.is_test() || start_told_) {
        return;
    }
    if (since_start_.seconds() < 2) {
        ++start_frames_;
        longest_at_start_ = std::max(longest_at_start_, frame.passed);
        longest_on_card_ = std::max(longest_on_card_, host_.numbers().seconds_until_done);
        return;
    }
    start_told_ = true;
    std::println("{} frames in the first two seconds, the longest {:.1f} ms; no picture was done later than {:.1f} ms after it was handed in", start_frames_, longest_at_start_ * 1000, longest_on_card_ * 1000);
}

void CityGame::frame(Actions& actions, const Frame& frame) {
    heap_.next_frame(test_run_.is_measured() && all_there_);
    frame_ = frame;
    note_start(frame);
    FrameParts last = std::exchange(parts_, {});
    last.painting = frame.painting;
    const double worked_now = worked_by_this_thread();
    last.worked = worked_now - std::exchange(worked_before_, worked_now);

    if (!test_run_.step(*session_, {.frame = frame, .last = last, .land_seen = sees_land_, .all_there = all_there_, .menu_open = menu_.is_open(), .trouble = trouble_}, actions, host_)) {
        leave(0, Leave::now);
        return;
    }
    use_menu(actions);
    const Stopwatch watch;
    session_->frame(actions, frame.seconds, menu_.is_open());
    parts_.game = watch.milliseconds();
}

void CityGame::step(const Actions& actions) {
    const Stopwatch watch;
    session_->step(actions);
    parts_.game += watch.milliseconds();
    parts_.creatures += std::exchange(session_->creature_steps().in_this_frame, 0);
}

// DRAW

void CityGame::draw_hud(Picture& picture) {
    if (const std::array<std::string, kRow>& row = session_->row(); pictures_.want(row)) {
        hud_.row.clear();
        std::ranges::transform(row, std::back_inserter(hud_.row), [&](const std::string& name) { return pictures_.of(name); });
    }
    if (menu_.is_open()) {
        return;
    }
    if (world_ends_near(session_->loader(), session_->eye())) {
        messages_.say("The world ends here", 0.5);
    }
    if (!sees_land_) {
        messages_.say("Loading...", 0.2);
    }
    hud_.chosen = session_->chosen();
    hud_.draw(picture.flat, picture.width, picture.height);
    if (teaches_) {
        hints_.draw(picture.flat, picture.width, picture.height, settings_.known_keys);
    }
}

void CityGame::draw(Picture& picture, double share) {
    session_->look_from(share);
    picture.camera = session_->gaze().camera(session_->eye(), kAngle, picture.width, picture.height);
    const Stopwatch choosing_watch;
    session_->loader().choose(picture.camera, picture.items);
    if (Casters& casters = picture.casters; casters.wanted) {
        session_->loader().casters(casters.coarse_within, casters.items, casters.coarser);  // fills them anew only if they have changed
    }
    sees_land_ = !picture.items.empty();
    if (sees_land_) {
        session_->show_creatures(picture.camera, picture.items, picture.casters.moving);
    }
    parts_.choosing = choosing_watch.milliseconds();
    for (const std::string& problem : session_->take_problems()) {
        messages_.say(problem, 8);
    }
    if (test_run_.waits_too_long(since_start_.seconds(), all_there_)) {
        leave(1, Leave::now);
        return;
    }

    messages_.step(frame_.seconds);
    draw_hud(picture);
    since_numbers_ += frame_.passed;
    live_.step(host_, frame_.passed);
    if (numbers_ && since_numbers_ >= kNumbersEvery) {
        since_numbers_ = 0;
        write_numbers(number_lines_, host_.numbers(), session_->loader().state(), host_.times(), live_, session_->eye(), options_.enlarge, host_.share(), settings_.share <= 0);
        heap_.add_line(number_lines_);
    }
    if (numbers_) {
        const int size = letter_size(picture.height);
        picture.flat.box(0, 0, text_width(number_lines_, size) + 8 * size, text_height(number_lines_, size) + 8 * size, {20, 26, 32, 170});  // or a bright sky swallows them
        picture.flat.text(4 * size, 4 * size, size, number_lines_, {240, 240, 240});
    }
    if (menu_.is_open()) {
        menu_.draw(picture.flat, picture.width, picture.height);
    } else {
        picture.edges = session_->looked_at();
    }
    messages_.draw(picture.flat, picture.width, picture.height);
    if (shows_borders_) {
        borders_.draw(session_->loader(), picture.camera, picture.lines);
        session_->draw_body(picture.lines);
    }
    note_loading();
}

// LEAVE

bool CityGame::close() {
    if (!save_world()) {
        return false;
    }
    leave(0, Leave::now);
    return true;
}

void CityGame::leave(int code, Leave when) {
    session_->take_problems();  // so that all of them are printed
    if (code == 0) {
        if (FrameHeap::kCounts && test_run_.is_measured()) {
            std::print("{}", heap_.report());
            if (options_.most_requests && !(heap_.average() <= *options_.most_requests)) {
                std::println(stderr, "that is more than the {} that --most-requests allows", *options_.most_requests);
                code = 1;
            }
        }
        test_run_.finish(*session_, host_);
    }
    host_.leave(code, when);
}

}  // namespace tools
