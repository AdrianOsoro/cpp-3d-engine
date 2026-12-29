// Menus as plain data: pages with a list of entries. step() takes what the player did and says what came of it; draw() puts the
// page together from flat boxes. Neither needs a window, so a test can go through every page with a written list of keys.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/draw/flat.hpp"
#include "engine/platform/actions.hpp"

namespace engine {

struct Entry {
    enum class Kind { button, choice, words };
    Kind kind = Kind::button;
    std::string name;   // for the program
    std::string label;  // for the player
    std::string page = {};                  // button: the page it opens, or nothing if step() should tell of it
    std::vector<std::string> options = {};  // choice
    std::size_t chosen = 0;
    std::string text = {};  // words: what has been typed
    std::size_t longest = 32;
    std::string value = {};  // button: what it stands at now, on the right of its label
    bool simple = false;  // words: only a to z, A to Z, digits, spaces and -, because it becomes the name of a folder
};

struct Page {
    std::string name, title;
    std::vector<Entry> entries;
    std::string note = {};  // under the title
};

struct MenuEvent {
    std::string name;  // of the entry: a button was pressed, or a choice changed. "back": the player wants to leave the first page
    friend bool operator==(const MenuEvent&, const MenuEvent&) = default;
};

class Menu {
public:
    // The first page is where it opens. Throws std::invalid_argument if a button leads nowhere.
    explicit Menu(std::vector<Page> pages);

    void open(std::string_view page);  // and forgets the way there
    std::optional<MenuEvent> step(const MenuInput& input, int width, int height);
    void draw(Flat& flat, int width, int height) const;

    const Page& page() const { return pages_[way_.back()]; }
    std::size_t selected() const { return selected_; }
    bool wants_words() const;  // the entry chosen now takes typed text
    // These throw std::out_of_range if there is none of that name.
    const Page& page(std::string_view name) const { return pages_[find(name)]; }
    Page& page(std::string_view name) { return pages_[find(name)]; }
    Entry& entry(std::string_view page, std::string_view name);
    void set_entries(std::string_view page, std::vector<Entry> entries);

private:
    struct Layout {
        int size = 1, left = 0, top = 0, width = 0, row = 0;
        std::size_t first = 0, count = 0;  // entries in view
    };
    Layout layout(int width, int height) const;
    std::size_t find(std::string_view page) const;
    std::optional<MenuEvent> choose();

    std::vector<Page> pages_;
    std::vector<std::size_t> way_;  // the pages opened one from another; the last one shows
    std::vector<std::size_t> selected_before_;
    std::size_t selected_ = 0;
};

}  // namespace engine
