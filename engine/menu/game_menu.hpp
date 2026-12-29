// The pages of the game itself: the start, a pause, a new world, the settings. It says what the player wants and does nothing
// about it, so the program around it decides how a world is opened or saved.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/menu/menu.hpp"
#include "engine/menu/settings.hpp"
#include "engine/platform/bindings.hpp"

namespace engine {

struct MenuWish {
    enum class What { play, create, go_on, to_start, quit, changed, show_keys, bind, usual_keys };
    What what{};
    std::string name = {};  // play, create: of the world. changed: of the setting, for GameMenu::copy. bind: of the control
    std::string input = {};  // bind: what was pressed for it, for Bindings::bind
    friend bool operator==(const MenuWish&, const MenuWish&) = default;
};

// What cannot be saved is told once; whoever still wants to leave, and asks for it again with nothing in between, may then go.
class UnsavedWarning {
public:
    // After each try to save before leaving; `problem` is empty if it went well.
    bool may_leave(const std::string& problem) { return std::exchange(told_, problem) == problem || problem.empty(); }
    void forget() { told_.clear(); }  // someone plays on

private:
    std::string told_;
};

class GameMenu {
public:
    // `worlds` begins with the one played last. The bindings in `settings` say which actions there are.
    GameMenu(std::string title, const Settings& settings, std::vector<std::string> worlds);

    void open_start();
    void open_pause();
    void close() { open_ = false; }
    bool is_open() const { return open_; }
    void know_worlds(std::vector<std::string> worlds);
    void show(const Settings& settings);  // after a setting was changed elsewhere, such as full screen by its key
    void show_keys(const std::function<std::string(Control)>& label);  // what each control has now, in the player's words
    // The next key that goes down is an answer to the menu and nothing else.
    bool asks_for_key() const { return open_ && asks_.has_value(); }
    void complain(std::string_view text);  // under the title of the page for a new world

    // Going on, playing and creating leave the menu open: whoever carries it out closes it when it has worked.
    std::optional<MenuWish> step(const MenuInput& input, int width, int height);
    void draw(Flat& flat, int width, int height) const { menu_.draw(flat, width, height); }
    void copy(std::string_view setting, Settings& to) const;  // what the player has chosen for it
    const Menu& pages() const { return menu_; }

private:
    void forget_question();
    std::vector<std::string> worlds_;
    const Bindings keys_;  // only for the names of what can be bound
    Menu menu_;
    std::optional<Control> asks_;  // a key is wanted for this
    bool open_ = false;
};

}  // namespace engine
