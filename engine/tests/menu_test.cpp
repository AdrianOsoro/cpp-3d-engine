// Menus, settings and the screen while playing, without a window: written lists of keys go through every page.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <print>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

#include "engine/menu/game_menu.hpp"
#include "engine/menu/hud.hpp"
#include "engine/menu/settings.hpp"
#include "engine/tests/check.hpp"
#include "engine/tools/play/keys.hpp"

using namespace engine;
using tools::Action;
using tools::usual_hints;

namespace {

constexpr int kWide = 1280, kHigh = 720;
using What = MenuWish::What;

MenuInput input_of(std::string_view word) {
    MenuInput out;
    if (word.starts_with('"')) {
        out.typed = word.substr(1);
        return out;
    }
    for (const auto& [name, field] : {std::pair{"up", &MenuInput::up}, {"down", &MenuInput::down}, {"left", &MenuInput::left}, {"right", &MenuInput::right}, {"choose", &MenuInput::choose}, {"back", &MenuInput::back},
                                      {"erase", &MenuInput::erase}}) {
        if (word == name) {
            out.*field = true;
            return out;
        }
    }
    CHECK(!"no such key");
    return out;
}

// Plays the words one after another and returns what the last one brought.
std::optional<MenuWish> play(GameMenu& menu, const std::string& words) {
    std::optional<MenuWish> last;
    std::istringstream stream(words);
    for (std::string word; stream >> word;) {
        last = menu.step(input_of(word), kWide, kHigh);
        Flat flat;
        menu.draw(flat, kWide, kHigh);
        CHECK(!flat.boxes().empty());
    }
    return last;
}

void test_every_page() {
    GameMenu menu("A game", {}, {"Home", "Old"});
    CHECK(!menu.is_open());
    menu.open_start();
    CHECK(menu.is_open() && menu.pages().page().name == "start");
    CHECK(play(menu, "choose") == MenuWish(What::play, "Home"));
    CHECK(!play(menu, "down choose") && menu.pages().page().name == "worlds");
    CHECK(play(menu, "down choose") == MenuWish(What::play, "Old"));
    CHECK(!play(menu, "back") && menu.pages().page().name == "start" && menu.pages().selected() == 1);  // where it was left
    CHECK(!play(menu, "back") && menu.pages().page().name == "start");
    CHECK(play(menu, "up up choose") == MenuWish(What::quit));  // over the upper end

    menu.open_start();
    CHECK(!play(menu, "down down choose") && menu.pages().page().name == "new" && menu.pages().wants_words());
    CHECK(play(menu, "choose choose") == MenuWish(What::create, "World 1"));
    CHECK(play(menu, "up erase \"7 \"/ \"\u00e9 \"-b choose choose") == MenuWish(What::create, "World 7-b"));
    menu.open_start();
    play(menu, "down down choose");
    CHECK(menu.pages().page().entries[0].text == "World 7-b");  // neither a slash nor what no folder should be called

    menu.open_pause();
    CHECK(play(menu, "choose") == MenuWish(What::go_on));
    CHECK(play(menu, "back") == MenuWish(What::go_on));
    CHECK(play(menu, "down down choose") == MenuWish(What::to_start));
    CHECK(play(menu, "down choose") == MenuWish(What::quit));
    CHECK(!play(menu, "up up choose") && menu.pages().page().name == "settings");
    CHECK(play(menu, "up choose") == MenuWish(What::show_keys));
    menu.close();
    CHECK(!menu.is_open());

    menu.know_worlds({});  // the first time there is nothing to choose from
    menu.open_start();
    CHECK(play(menu, "choose") == MenuWish(What::create, "World 1"));
}

void test_names() {
    GameMenu menu("A game", {}, {"World 1"});
    menu.open_start();
    play(menu, "down choose");
    CHECK(menu.pages().page().name == "new" && menu.pages().page().entries[0].text == "World 2");
    play(menu, "erase \"1");
    CHECK(!play(menu, "choose choose") && !menu.pages().page().note.empty());  // there already
    play(menu, "up");
    for (int i = 0; i < 40; ++i) {
        play(menu, "erase");
    }
    CHECK(menu.pages().page().note.empty() && !play(menu, "choose choose") && !menu.pages().page().note.empty());  // no name
    play(menu, "up");
    MenuInput spaces;
    spaces.typed = "  Port Phillip  ";
    menu.step(spaces, kWide, kHigh);
    CHECK(play(menu, "choose choose") == MenuWish(What::create, "Port Phillip"));
    play(menu, "up");
    for (int i = 0; i < 40; ++i) {
        play(menu, "\"abc");
    }
    CHECK(menu.pages().page().entries[0].text.size() == 32);
}

void test_settings_page() {
    Settings settings{.view = 2048, .share = 1, .mouse = 1};
    GameMenu menu("A game", settings, {});
    for (const Entry& entry : menu.pages().page("settings").entries) {
        CHECK(entry.kind == Entry::Kind::button || text_width(entry.label, 1) <= 85);  // no label is cut
    }
    menu.open_pause();
    CHECK(play(menu, "down choose left") == MenuWish(What::changed, "view"));
    menu.copy("view", settings);
    CHECK(settings.view == 1536 && settings.mouse == 1);
    for (int i = 0; i < 20; ++i) {
        play(menu, "right");
    }
    CHECK(!play(menu, "right"));  // the end: nothing changes any more
    menu.copy("view", settings);
    CHECK(settings.view == 4096);
    CHECK(play(menu, "down left") == MenuWish(What::changed, "share"));
    menu.copy("share", settings);
    CHECK(settings.share == 0);
    CHECK(settings.shadows == "normal" && play(menu, "down right") == MenuWish(What::changed, "shadows"));
    menu.copy("shadows", settings);
    CHECK(settings.shadows == "fine" && !play(menu, "right") && play(menu, "left left") == MenuWish(What::changed, "shadows"));
    menu.copy("shadows", settings);
    CHECK(settings.shadows == "off");
    CHECK(play(menu, "down right") == MenuWish(What::changed, "mouse") && play(menu, "down choose") == MenuWish(What::changed, "mouse_turned"));
    menu.copy("mouse", settings);
    menu.copy("mouse_turned", settings);
    CHECK(settings.mouse == 1.25 && settings.mouse_turned && !settings.full_screen);
    settings.full_screen = true;  // by its key
    menu.show(settings);
    CHECK(play(menu, "down choose") == MenuWish(What::changed, "full_screen"));
    menu.copy("full_screen", settings);
    CHECK(!settings.full_screen && settings.view == 4096);
    CHECK(play(menu, "down choose") == MenuWish(What::changed, "follow_beat") && play(menu, "down right right") == MenuWish(What::changed, "most_frames"));
    menu.copy("follow_beat", settings);
    menu.copy("most_frames", settings);
    CHECK(!settings.follow_beat && settings.most_frames == 60);
}

// "Press a key" for a control: the next key is the answer and nothing else, and the menu tells what came of it.
void test_keys_page() {
    const Bindings city(tools::kKeys);
    GameMenu menu("A game", {.bindings = city}, {});
    menu.show_keys([&](Control control) { return control == Control::next ? std::string() : "<" + std::string(city.name_of(control)) + ">"; });
    menu.open_pause();
    CHECK(!play(menu, "down choose up up choose") && menu.pages().page().name == "keys");
    const std::vector<Entry>& entries = menu.pages().page().entries;
    CHECK(entries.size() == city.controls() + 1);
    std::set<Control> shown;
    for (std::size_t i = 0; i < city.controls(); ++i) {
        const std::optional<Control> control = city.control_named(entries[i].name);
        CHECK(control && shown.insert(*control).second && entries[i].label == city.label_of(*control) && text_width(entries[i].label, 1) <= 85);
        CHECK(entries[i].value == (control == Control::next ? "-" : "<" + entries[i].name + ">"));
    }
    CHECK(entries[0].name == "forward" && entries[4].name == "jump" && entries[12].name == "menu");  // going, the game, the rest
    CHECK(!menu.asks_for_key());
    const auto press = [&](const char* input) {
        MenuInput answer = input_of("choose");  // whatever it means to a menu, it is no order now
        answer.pressed = input;
        return menu.step(answer, kWide, kHigh);
    };
    CHECK(!play(menu, "down down down down choose") && menu.asks_for_key() && !menu.pages().page().note.empty());
    CHECK(text_width(menu.pages().page().note, 1) <= 260);
    CHECK(!play(menu, "down up back") && menu.asks_for_key());  // nothing went down: it waits on
    CHECK(press("key J") == MenuWish(What::bind, "jump", "key J") && !menu.asks_for_key() && menu.pages().page().note.empty());
    CHECK(!play(menu, "choose") && !press("key Escape") && !menu.asks_for_key() && menu.pages().page().name == "keys");
    CHECK(!play(menu, "choose") && !press("pad start") && !menu.asks_for_key());
    CHECK(!play(menu, "down down down down down down down down choose") && press("pad start") == MenuWish(What::bind, "menu", "pad start"));
    CHECK(!play(menu, "choose") && menu.asks_for_key());
    menu.open_start();  // the question goes with the page
    CHECK(!menu.asks_for_key());
    menu.open_pause();
    CHECK(play(menu, "down choose up up choose up choose") == MenuWish(What::usual_keys));
}

// The mouse finds each entry where it is drawn: the chosen one has a ground of its own colour.
void test_mouse() {
    for (const auto& [width, height] : {std::pair{640, 360}, {1280, 720}, {1920, 1200}, {3840, 2160}, {300, 900}}) {
        GameMenu menu("A game", {}, {"a", "b"});
        menu.open_start();
        std::set<std::size_t> met;
        for (int y = 0; y < height; ++y) {
            MenuInput input;
            input.pointer_x = width / 2;
            input.pointer_y = y;
            input.pointer_moved = true;
            CHECK(!menu.step(input, width, height));
            met.insert(menu.pages().selected());
            Flat flat;
            menu.draw(flat, width, height);
            CHECK(std::ranges::all_of(flat.boxes(), [&](const FlatBox& box) { return box.y + box.height <= height + 2 && box.x >= -2; }));
        }
        CHECK(met.size() == 5);
        MenuInput click;
        click.pointer_x = width / 2;
        click.pointer_y = height - 1;
        click.clicked = true;
        CHECK(!menu.step(click, width, height));  // beside all entries
        Flat flat;
        menu.draw(flat, width, height);
        const auto chosen = std::ranges::find(flat.boxes(), Colour{50, 96, 140, 235}, &FlatBox::colour);
        CHECK(chosen != flat.boxes().end());
        click.pointer_y = chosen->y + chosen->height / 2;
        CHECK(menu.step(click, width, height) == MenuWish(What::quit));
    }
}

void test_long_list() {
    std::vector<std::string> worlds;
    for (int i = 0; i < 30; ++i) {
        worlds.push_back("w" + std::to_string(i));
    }
    GameMenu menu("A game", {}, worlds);
    menu.open_start();
    play(menu, "down choose");
    for (std::size_t i = 0; i < worlds.size(); ++i) {
        CHECK(menu.pages().selected() == i);
        Flat flat;
        menu.draw(flat, kWide, kHigh);
        CHECK(std::ranges::find(flat.boxes(), Colour{50, 96, 140, 235}, &FlatBox::colour) != flat.boxes().end());  // in view
        CHECK(play(menu, "choose") == MenuWish(What::play, worlds[i]));
        play(menu, "down");
    }
    CHECK(menu.pages().selected() == 0);
    MenuInput wheel;
    wheel.scroll = 100;
    menu.step(wheel, kWide, kHigh);
    CHECK(menu.pages().selected() == 29);
}

void test_wrong_pages() {
    bool thrown = false;
    try {
        Menu({{.name = "a", .title = "a", .entries = {{.name = "x", .label = "x", .page = "nowhere"}}}});
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    CHECK(thrown);
    Menu empty({{.name = "a", .title = "a", .entries = {}}});
    CHECK(!empty.step(input_of("down"), kWide, kHigh) && !empty.step(input_of("choose"), kWide, kHigh) && empty.step(input_of("back"), kWide, kHigh) == MenuEvent{"back"});
}

void test_settings_file(const std::filesystem::path& folder) {
    const Settings some{.view = 1536, .share = 0, .shadows = "fine", .mouse = 0.75, .mouse_turned = true, .full_screen = true, .follow_beat = false, .most_frames = 144, .known_keys = {"look", "walk"}};
    CHECK(settings_from(to_text(some)) == some && settings_from(to_text({})) == Settings{} && settings_from("") == Settings{});
    const Settings usual{.bindings = Bindings(tools::kKeys)};
    Settings keys = some;
    keys.bindings = usual.bindings;
    CHECK(keys.bindings.bind(control_of(Action::jump), "key J") && keys.bindings.bind(Control::menu, "key M") && keys != some && settings_from(to_text(keys), usual) == keys);
    const Settings odd = settings_from("view = 1e99\nshare=0.1\r\nmouse = fast\nmouse_turned = maybe\nnonsense\n= 3\nshadows = pretty\nfull_screen = yes\nmost_frames = 1\nfollow_beat = 0\nview = nan\nknown =\n");
    CHECK(odd.view == 8192 && odd.share == 0.5 && odd.shadows == "normal" && odd.mouse == 1 && !odd.mouse_turned && odd.full_screen && odd.follow_beat && odd.most_frames == 10 && odd.known_keys.empty());

    const std::filesystem::path file = folder / "deeper/settings.txt";
    CHECK(load_settings(file) == Settings{});
    CHECK(save_settings(file, some) && load_settings(file) == some && save_settings(file, {}) && load_settings(file) == Settings{});
    CHECK(std::distance(std::filesystem::directory_iterator(file.parent_path()), {}) == 1);  // nothing else is left there
    std::ofstream(folder / "a file") << "x";
    CHECK(!save_settings(folder / "a file/settings.txt", some) && !save_settings({}, some));

    CHECK(setenv("XDG_CONFIG_HOME", "/some/where", 1) == 0 && settings_folder("game") == "/some/where/game");
    CHECK(setenv("XDG_CONFIG_HOME", "not/absolute", 1) == 0 && setenv("HOME", "/home/me", 1) == 0 && settings_folder("game") == "/home/me/.config/game");
    CHECK(unsetenv("XDG_CONFIG_HOME") == 0 && unsetenv("HOME") == 0 && settings_folder("game").empty());
}

void test_hud() {
    Flat flat;
    Hud hud;
    hud.draw(flat, kWide, kHigh);
    const std::size_t cross = flat.boxes().size();
    CHECK(cross == 4);
    hud.row.resize(9);
    hud.row[2] = {"Stone", {1, 0, 0.5F}};
    hud.chosen = 2;
    flat.clear();
    hud.draw(flat, kWide, kHigh);
    CHECK(std::ranges::count(flat.boxes(), Colour{255, 0, 186}, &FlatBox::colour) == 1);  // brighter than the light is strong, as screens want it
    CHECK(std::ranges::all_of(flat.boxes(), [](const FlatBox& box) { return box.x >= 0 && box.y >= 0 && box.x + box.width <= kWide && box.y + box.height <= kHigh; }));

    Messages messages;
    messages.say("Saved", 1);
    messages.say("Saved", 2);
    messages.say("Other", 1);
    CHECK(messages.size() == 2);
    messages.step(1.5);
    CHECK(messages.size() == 1);
    messages.step(1);
    CHECK(messages.size() == 0);
    for (int i = 0; i < 10; ++i) {
        messages.say(std::to_string(i));
    }
    CHECK(messages.size() == 4);
}

void test_hints() {
    CHECK(std::ranges::contains(usual_hints([](Control) { return std::string("x"); }), control_of(Action::use), [](const Hint& hint) { return hint.of == Hint::Of::control ? hint.control : Control::numbers; }));  // to build is what it is about
    const Bindings city(tools::kKeys);
    const auto label = [&](Control control) { return std::string(city.name_of(control)); };
    const Hints hints(usual_hints(label));
    CHECK(std::ranges::contains(usual_hints(label), "forward left back right", &Hint::keys) && std::ranges::contains(usual_hints(label), "crouch", &Hint::keys));
    std::set<std::string> known;
    Actions nothing;
    CHECK(!hints.step(nothing, known) && known.empty());
    Actions walk;
    walk.forward = 1;
    CHECK(hints.step(walk, known) && !hints.step(walk, known) && known.contains("walk"));
    Flat before, after;
    hints.draw(before, kWide, kHigh, known);
    CHECK(!before.boxes().empty());
    Actions all;
    all.turn_up = 1;
    all.scroll = 1;
    all.pressed.fill(true);
    CHECK(hints.step(all, known));
    hints.draw(after, kWide, kHigh, known);
    CHECK(after.boxes().empty());
}

void test_unsaved_warning() {
    UnsavedWarning warning;
    CHECK(warning.may_leave("") && !warning.may_leave("the disk is full") && warning.may_leave("the disk is full"));
    // Saved in between: the same trouble later is told again.
    CHECK(warning.may_leave("") && !warning.may_leave("the disk is full"));
    CHECK(!warning.may_leave("no permission") && !warning.may_leave("the disk is full"));
    warning.forget();
    CHECK(!warning.may_leave("the disk is full") && warning.may_leave("the disk is full"));
}

void test_fresh_presses() {
    const auto at = index_of(control_of(Action::attack));
    FreshPresses fresh;
    const auto step = [&](bool held, bool pressed) {
        Actions a;
        a.held[at] = held;
        a.pressed[at] = pressed;
        fresh.step(a);
        return std::pair{a.held[at], a.pressed[at]};
    };
    CHECK(step(true, true) == std::pair(true, true));
    fresh.forget_held();
    CHECK(step(true, false) == std::pair(false, false) && step(true, false) == std::pair(false, false));
    CHECK(step(false, false) == std::pair(false, false) && step(true, true) == std::pair(true, true));
}

}  // namespace

int main() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("engine_menu_test_" + std::to_string(std::rand()) + "_" + std::filesystem::current_path().filename().string());
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    test_every_page();
    test_names();
    test_settings_page();
    test_keys_page();
    test_mouse();
    test_long_list();
    test_wrong_pages();
    test_settings_file(folder);
    test_hud();
    test_hints();
    test_unsaved_warning();
    test_fresh_presses();
    std::filesystem::remove_all(folder);
    std::println("menus, settings and the screen while playing are right");
}
