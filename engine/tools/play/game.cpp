#include "engine/tools/play/game.hpp"

#include <algorithm>
#include <array>
#include <exception>
#include <iterator>

#include "engine/tools/play/keys.hpp"
#include "engine/tools/play/numbers.hpp"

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
    return !options.worlds.empty() ? options.worlds : options.is_test() || data_folder("victoria").empty() ? "" : data_folder("victoria") / "worlds";
}

Settings usual_settings() { return {.bindings = Bindings(kKeys)}; }

Settings settings_now(Settings kept, const Options& options) {
    kept.view = options.view.value_or(kept.view);
    kept.share = options.sharp.value_or(kept.share);
    return kept;
}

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

Game::Game(const Host& host, WorldSource& source, const Options& options)
    : host_(host), source_(source), options_(options), settings_file_(settings_file(options)), kept_(settings_file_.empty() ? usual_settings() : load_settings(settings_file_, usual_settings())),
      settings_(settings_now(kept_, options)), teaches_(!options.is_test() || !settings_file_.empty()), rules_(load_rules(settings_, options)), worlds_folder_(worlds_folder(options)), saved_(worlds_folder_),
      worlds_(names_of(saved_, !worlds_folder_.empty())), menu_("Victoria", settings_, worlds_), pictures_(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt", host.errands),
      shows_borders_(options.borders), numbers_(options.is_test() && options.list.empty()), since_numbers_(kNumbersEvery) {
    // Behind the start menu lies the world that was played last, so that going on with it takes no time.
    enter(worlds_.empty() ? "" : worlds_.front());
    follow_settings();
    follow_bindings();
    if (!options.is_test() || !options.list.empty()) {
        menu_.open_start();
    }
    if (!trouble_.empty()) {
        messages_.say(trouble_, 10);
    }
}

// WORLDS

bool Game::enter(const std::string& name) {
    halted_ = true;
    trouble_.clear();
    session_.reset();  // first, so that the card and the memory never hold two worlds
    const std::size_t creatures = options_.creatures.value_or(options_.is_test() ? 0 : 1);
    try {
        session_.emplace(name, name.empty() || worlds_folder_.empty() ? "" : saved_.folder_of(name), source_, host_.painter, host_.errands, rules_, options_.from, options_.through_walls, creatures);
        return true;
    } catch (const std::exception& error) {
        trouble_ = error.what();
        session_.emplace("", "", source_, host_.painter, host_.errands, rules_, options_.from, options_.through_walls, creatures);
        return false;
    }
}

void Game::start_playing(const std::string& name) {
    if (session_->name() != name && !enter(name)) {
        messages_.say(trouble_, 10);
        return;
    }
    std::erase(worlds_, name);
    worlds_.insert(worlds_.begin(), name);
    menu_.know_worlds(worlds_);
    menu_.close();
    unsaved_.forget();
    fresh_.forget_held();
    host_.window.hold_mouse(!options_.is_test());
}

bool Game::save_world() {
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

void Game::follow_settings() {
    const LookRules usual;
    SdlWindow& window = host_.window;
    window.look_by({.mouse = usual.mouse * static_cast<float>(settings_.mouse), .stick = usual.stick, .mouse_turned = settings_.mouse_turned});
    rules_.view = settings_.view;
    session_->loader().see(settings_.view);
    if (window.fills_screen() != settings_.full_screen) {
        window.fill_screen(settings_.full_screen);
    }
    if (follows_beat_ != settings_.follow_beat) {
        if (window.follow_beat(settings_.follow_beat)) {
            follows_beat_ = settings_.follow_beat;
        } else {
            messages_.say("This screen always waits for whole pictures", 5);
            kept_.follow_beat = settings_.follow_beat = follows_beat_;
        }
    }
    host_.pace.limit_to(settings_.most_frames);
    menu_.show(settings_);
}

std::string Game::keys_of(Control control, bool all) const {
    std::string out;
    for (const std::string& input : settings_.bindings.of(control)) {
        if (all || (out.empty() && !input.starts_with("pad "))) {
            out += (out.empty() ? "" : ", ") + host_.window.label_of(input);
        }
    }
    return out;
}

void Game::follow_bindings() {
    for (const std::string& unknown : host_.window.use_bindings(settings_.bindings)) {
        messages_.say("There is no \"" + unknown + "\" here, see the settings", 10);
    }
    menu_.show_keys([&](Control control) { return keys_of(control, true); });
    hints_ = Hints(usual_hints([&](Control control) { return keys_of(control, false); }));
}

void Game::save_settings_now() {
    if (!settings_file_.empty() && !save_settings(settings_file_, kept_)) {
        messages_.say("The settings could not be saved");
    }
}

// STEP

void Game::press_keys(const Actions& actions) {
    if (actions.was_pressed(Control::full_screen)) {
        kept_.full_screen = settings_.full_screen = !host_.window.fills_screen();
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
        sharpness_.next_step(settings_);
        kept_.share = settings_.share;
        menu_.show(settings_);
        save_settings_now();
        since_numbers_ = kNumbersEvery;
    }
}

void Game::answer(const MenuWish& wish) {
    switch (wish.what) {
        case MenuWish::What::play:
        case MenuWish::What::create: start_playing(wish.name); break;
        case MenuWish::What::go_on: start_playing(session_->name()); break;
        case MenuWish::What::to_start:
            if (save_world()) {
                menu_.open_start();
            }
            break;
        case MenuWish::What::quit: over_ = save_world(); break;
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

bool Game::step(Actions actions, const FramePace::Frame& frame, double seconds) {
    SdlWindow& window = host_.window;
    if (actions.wants_to_close && save_world()) {
        return false;
    }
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

    share_ = sharpness_.share(settings_, frame, std::max(follows_beat_ ? window.beat() : 0, settings_.most_frames > 0 ? 1 / settings_.most_frames : 0));
    const Stopwatch game_watch;
    session_->step(actions, seconds, menu_.is_open());
    parts_.game = game_watch.milliseconds();
    parts_.creatures = std::exchange(session_->creature_steps().in_this_frame, 0);
    return true;
}

// DRAW

void Game::look() {
    CardPainter& painter = host_.painter;
    if (painter.width() != host_.window.width() || painter.height() != host_.window.height()) {
        painter.resize(host_.window.width(), host_.window.height());
    }
    painter.draw_share(share_, options_.enlarge);
    camera_ = session_->gaze().camera(session_->eye(), kAngle, painter.width(), painter.height());
    const Stopwatch choosing_watch;
    session_->loader().choose(*camera_, items_);
    if (!items_.empty()) {
        session_->show_creatures(*camera_, items_);
    }
    parts_.choosing = choosing_watch.milliseconds();
    for (const std::string& problem : session_->take_problems()) {
        messages_.say(problem, 8);
    }
}

void Game::draw_hud(int width, int height) {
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
    if (items_.empty()) {
        messages_.say("Loading...", 0.2);
    }
    hud_.chosen = session_->chosen();
    hud_.draw(flat_, width, height);
    if (teaches_) {
        hints_.draw(flat_, width, height, settings_.known_keys);
    }
}

void Game::draw(const FramePace::Frame& frame, double seconds) {
    CardPainter& painter = host_.painter;
    const int width = painter.width(), height = painter.height();
    const bool paused = menu_.is_open();
    messages_.step(seconds);
    flat_.clear();
    draw_hud(width, height);
    since_numbers_ += frame.passed;
    if (numbers_ && since_numbers_ >= kNumbersEvery) {
        since_numbers_ = 0;
        write_numbers(number_lines_, painter, session_->loader().state(), host_.timer.times(), session_->eye(), options_.enlarge, share_, settings_.share <= 0);
        host_.heap.add_line(number_lines_);
    }
    if (numbers_) {
        const int size = letter_size(height);
        flat_.text(4 * size, 4 * size, size, number_lines_, {240, 240, 240});
    }
    if (paused) {
        menu_.draw(flat_, width, height);
    }
    messages_.draw(flat_, width, height);
    debug_.clear();
    if (shows_borders_) {
        borders_.draw(session_->loader(), *camera_, debug_);
        session_->draw_body(debug_);
    }
    const Stopwatch painting_watch;
    painter.show_lines(debug_);
    painter.put_on_top(flat_);
    painter.show_edges(paused ? std::nullopt : session_->looked_at());
    painter.draw(*camera_, items_);
    host_.window.show();
    parts_.painting = painting_watch.milliseconds();
}

// CLOSE

void Game::close() {
    session_->take_problems();  // so that all of them are printed
}

}  // namespace tools
