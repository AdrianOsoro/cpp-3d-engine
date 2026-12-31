#include "engine/menu/game_menu.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <span>

#include "engine/view/auto_share.hpp"

namespace engine {

namespace {

constexpr std::array<double, 7> kViews{256, 512, 1024, 1536, 2048, 3072, 4096};
const std::vector<std::string> kShadows{"off", "normal", "fine"};  // as in Settings::shadows
constexpr std::array<double, 9> kSpeeds{0.25, 0.5, 0.75, 1, 1.25, 1.5, 2, 3, 4};
constexpr std::array<double, 7> kMostFrames{30, 60, 90, 120, 144, 165, 240};

std::size_t nearest(std::span<const double> values, double value) {
    return static_cast<std::size_t>(std::ranges::min_element(values, {}, [&](double one) { return std::abs(one - value); }) - values.begin());
}

template <typename Format>
std::vector<std::string> options(std::span<const double> values, Format format) {
    std::vector<std::string> out;
    for (const double value : values) {
        out.push_back(format(value));
    }
    return out;
}

Entry button(std::string name, std::string label, std::string page = {}) { return {.name = std::move(name), .label = std::move(label), .page = std::move(page)}; }
Entry choice(std::string name, std::string label, std::vector<std::string> options) {
    return {.kind = Entry::Kind::choice, .name = std::move(name), .label = std::move(label), .options = std::move(options)};
}

// Going first, then what the game is about, then the rest.
std::vector<Control> in_order(const Bindings& bindings) {
    std::vector<Control> out;
    const auto add = [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to; ++i) {
            out.push_back(static_cast<Control>(i));
        }
    };
    constexpr std::size_t kAfterGoing = index_of(Control::right) + 1;
    add(0, kAfterGoing);
    add(kOwnControls, bindings.controls());
    add(kAfterGoing, kOwnControls);
    return out;
}

std::vector<Entry> key_entries(const Bindings& bindings) {
    std::vector<Entry> out;
    for (const Control control : in_order(bindings)) {
        out.push_back(button(std::string(bindings.name_of(control)), std::string(bindings.label_of(control))));
    }
    out.push_back(button("usual keys", "All as at the start"));
    return out;
}

std::vector<Page> all_pages(std::string title, const Bindings& bindings) {
    std::vector<std::string> shares = options(kShares, [](double share) { return std::format("{:.0f} %", share * 100); });
    shares.insert(shares.begin(), "automatic");
    std::vector<std::string> most_frames = options(kMostFrames, [](double frames) { return std::format("{:.0f}", frames); });
    most_frames.insert(most_frames.begin(), "no limit");
    const std::vector<std::string> no_yes{"no", "yes"};
    return {
        {.name = "start", .title = std::move(title), .entries = {}},
        {.name = "pause", .title = "Pause", .entries = {button("go on", "Back to the game"), button("", "Settings", "settings"), button("to start", "Leave this world"), button("quit", "Quit")}},
        {.name = "worlds", .title = "Your worlds", .entries = {}},
        {.name = "new", .title = "New world", .entries = {{.kind = Entry::Kind::words, .name = "name", .label = "Name", .simple = true}, button("create", "Create")}},
        {.name = "settings",
         .title = "Settings",
         .entries = {choice("view", "View distance", options(kViews, [](double view) { return std::format("{:.0f} m", view); })), choice("share", "Sharpness", std::move(shares)), choice("shadows", "Shadows", kShadows),
                     choice("mouse", "Mouse speed", options(kSpeeds, [](double speed) { return std::format("{:.0f} %", speed * 100); })), choice("mouse_turned", "Invert mouse", no_yes),
                     choice("full_screen", "Full screen", no_yes), choice("follow_beat", "No tearing", no_yes),
                     choice("most_frames", "Most frames", std::move(most_frames)), button("", "Keys", "keys"), button("show keys", "Show the keys again")}},
        {.name = "keys", .title = "Keys", .entries = key_entries(bindings)},
    };
}

// "World 1", or the first number that is still free.
std::string free_name(const std::vector<std::string>& worlds) {
    for (int i = 1;; ++i) {
        if (std::string name = std::format("World {}", i); std::ranges::find(worlds, name) == worlds.end()) {
            return name;
        }
    }
}

std::string without_outer_spaces(std::string_view text) {
    const std::size_t first = text.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string() : std::string(text.substr(first, text.find_last_not_of(' ') - first + 1));
}

}  // namespace

GameMenu::GameMenu(std::string title, const Settings& settings, std::vector<std::string> worlds) : keys_(settings.bindings), menu_(all_pages(std::move(title), keys_)) {
    know_worlds(std::move(worlds));
    show(settings);
}

void GameMenu::open_start() {
    forget_question();
    menu_.open("start");
    open_ = true;
}

void GameMenu::forget_question() {
    asks_.reset();
    menu_.page("keys").note.clear();
}

void GameMenu::open_pause() {
    forget_question();
    menu_.open("pause");
    open_ = true;
}

void GameMenu::know_worlds(std::vector<std::string> worlds) {
    worlds_ = std::move(worlds);
    std::vector<Entry> start;
    if (worlds_.empty()) {
        start.push_back(button("first", "Play"));
    } else {
        start.push_back(button("latest", "Play " + worlds_.front()));
    }
    if (worlds_.size() > 1) {
        start.push_back(button("", "Other worlds", "worlds"));
    }
    if (!worlds_.empty()) {
        start.push_back(button("", "New world", "new"));
    }
    start.push_back(button("", "Settings", "settings"));
    start.push_back(button("quit", "Quit"));
    menu_.set_entries("start", std::move(start));
    std::vector<Entry> all;
    all.reserve(worlds_.size());
    for (const std::string& world : worlds_) {
        all.push_back(button("world", world));
    }
    menu_.set_entries("worlds", std::move(all));
    menu_.entry("new", "name").text = free_name(worlds_);
    menu_.page("new").note.clear();
}

void GameMenu::show(const Settings& settings) {
    const auto set = [&](std::string_view name, std::size_t chosen) { menu_.entry("settings", name).chosen = chosen; };
    set("view", nearest(kViews, settings.view));
    set("share", settings.share <= 0 ? 0 : 1 + nearest(kShares, settings.share));
    set("shadows", static_cast<std::size_t>(std::ranges::find(kShadows, settings.shadows) - kShadows.begin()));
    set("mouse", nearest(kSpeeds, settings.mouse));
    set("mouse_turned", settings.mouse_turned ? 1 : 0);
    set("full_screen", settings.full_screen ? 1 : 0);
    set("follow_beat", settings.follow_beat ? 1 : 0);
    set("most_frames", settings.most_frames <= 0 ? 0 : 1 + nearest(kMostFrames, settings.most_frames));
}

void GameMenu::copy(std::string_view setting, Settings& to) const {
    // Only the settings page has choices, and it was open when one of them changed.
    const auto chosen = [&] {
        const std::vector<Entry>& entries = menu_.page("settings").entries;
        const auto found = std::ranges::find(entries, setting, &Entry::name);
        return found == entries.end() ? 0 : found->chosen;
    }();
    if (setting == "view") {
        to.view = kViews[chosen];
    } else if (setting == "share") {
        to.share = chosen == 0 ? 0 : kShares[chosen - 1];
    } else if (setting == "shadows") {
        to.shadows = kShadows[chosen];
    } else if (setting == "mouse") {
        to.mouse = kSpeeds[chosen];
    } else if (setting == "mouse_turned") {
        to.mouse_turned = chosen == 1;
    } else if (setting == "full_screen") {
        to.full_screen = chosen == 1;
    } else if (setting == "follow_beat") {
        to.follow_beat = chosen == 1;
    } else if (setting == "most_frames") {
        to.most_frames = chosen == 0 ? 0 : kMostFrames[chosen - 1];
    }
}

void GameMenu::show_keys(const std::function<std::string(Control)>& label) {
    for (std::size_t i = 0; i < keys_.controls(); ++i) {
        const auto control = static_cast<Control>(i);
        const std::string keys = label(control);
        menu_.entry("keys", keys_.name_of(control)).value = keys.empty() ? "-" : keys;
    }
}

void GameMenu::complain(std::string_view text) { menu_.page("new").note = text; }

std::optional<MenuWish> GameMenu::step(const MenuInput& input, int width, int height) {
    using What = MenuWish::What;
    if (asks_) {
        if (input.pressed.empty()) {
            return std::nullopt;
        }
        const Control control = *std::exchange(asks_, std::nullopt);
        menu_.page("keys").note.clear();
        const bool gives_up = input.pressed == kAlwaysMenu || (input.pressed == "pad start" && control != Control::menu);
        return gives_up ? std::nullopt : std::optional(MenuWish{What::bind, std::string(keys_.name_of(control)), input.pressed});
    }
    if (!input.typed.empty() || input.erase) {
        menu_.page("new").note.clear();
    }
    const std::string page = menu_.page().name;
    const std::optional<MenuEvent> event = menu_.step(input, width, height);
    if (!event) {
        return std::nullopt;
    }
    const std::string& name = event->name;
    if (name == "back") {  // from the start there is no way back but to quit, and that has its own button
        return page == "pause" ? std::optional(MenuWish{What::go_on}) : std::nullopt;
    }
    if (page == "keys") {
        asks_ = keys_.control_named(name);
        if (!asks_) {
            return MenuWish{What::usual_keys};
        }
        menu_.page("keys").note = std::format("{}: press its new key, or Esc", keys_.label_of(*asks_));
        return std::nullopt;
    }
    if (page == "settings") {
        return name == "show keys" ? MenuWish{What::show_keys} : MenuWish{What::changed, name};
    }
    if (name == "first") {
        return MenuWish{What::create, free_name(worlds_)};
    }
    if (name == "latest") {
        return MenuWish{What::play, worlds_.front()};
    }
    if (name == "world") {
        return MenuWish{What::play, worlds_[menu_.selected()]};
    }
    if (name == "create") {
        const std::string wanted = without_outer_spaces(menu_.entry("new", "name").text);
        if (wanted.empty()) {
            complain("It needs a name");
        } else if (std::ranges::find(worlds_, wanted) != worlds_.end()) {
            complain("There is already a world with this name");
        } else {
            return MenuWish{What::create, wanted};
        }
        return std::nullopt;
    }
    return MenuWish{name == "go on" ? What::go_on : name == "to start" ? What::to_start : What::quit};
}

}  // namespace engine
