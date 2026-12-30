#include "engine/menu/menu.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

#include "engine/draw/letters.hpp"

namespace engine {

namespace {

constexpr Colour kDim{8, 12, 18, 150}, kRow{20, 26, 34, 200}, kChosen{50, 96, 140, 235}, kWords{255, 255, 255}, kQuiet{190, 200, 210};
// In points of a letter; `size` pixels make a point.
constexpr int kWidth = 190, kRowHigh = 17, kGap = 3, kTitle = 34, kFoot = 12, kMostRows = 8;

bool is_continuation(char c) { return (static_cast<unsigned char>(c) & 0xc0) == 0x80; }

std::size_t signs_in(std::string_view text) { return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) { return !is_continuation(c); })); }

void erase_last_sign(std::string& text) {
    while (!text.empty() && is_continuation(text.back())) {
        text.pop_back();
    }
    if (!text.empty()) {
        text.pop_back();
    }
}

// Cuts at the end what does not fit.
std::string fitting(std::string text, int size, int width) {
    if (text_width(text, size) <= width) {
        return text;
    }
    while (!text.empty() && text_width(text + "...", size) > width) {
        erase_last_sign(text);
    }
    return text + "...";
}

bool may_be_typed(const Entry& entry, char32_t sign) {
    if (entry.simple) {
        return (sign >= U'a' && sign <= U'z') || (sign >= U'A' && sign <= U'Z') || (sign >= U'0' && sign <= U'9') || sign == U' ' || sign == U'-';
    }
    return sign >= U' ' && sign != 0x7f && sign != U'\ufffd';
}

}  // namespace

Menu::Menu(std::vector<Page> pages) : pages_(std::move(pages)) {
    if (pages_.empty()) {
        throw std::invalid_argument("a menu needs a page");
    }
    for (const Page& page : pages_) {
        for (const Entry& entry : page.entries) {
            if (!entry.page.empty() && std::ranges::find(pages_, entry.page, &Page::name) == pages_.end()) {
                throw std::invalid_argument("no such page: " + entry.page);
            }
        }
    }
    way_.push_back(0);
}

std::size_t Menu::find(std::string_view page) const {
    const auto found = std::ranges::find(pages_, page, &Page::name);
    if (found == pages_.end()) {
        throw std::out_of_range("no such page: " + std::string(page));
    }
    return static_cast<std::size_t>(found - pages_.begin());
}

void Menu::open(std::string_view page) {
    way_.assign(1, find(page));
    selected_before_.clear();
    selected_ = 0;
}

Entry& Menu::entry(std::string_view page, std::string_view name) {
    std::vector<Entry>& entries = pages_[find(page)].entries;
    const auto found = std::ranges::find(entries, name, &Entry::name);
    if (found == entries.end()) {
        throw std::out_of_range("no such entry: " + std::string(name));
    }
    return *found;
}

void Menu::set_entries(std::string_view page, std::vector<Entry> entries) {
    pages_[find(page)].entries = std::move(entries);
    const std::size_t count = this->page().entries.size();
    selected_ = std::min(selected_, count - std::min<std::size_t>(count, 1));
}

bool Menu::wants_words() const { return selected_ < page().entries.size() && page().entries[selected_].kind == Entry::Kind::words; }

Menu::Layout Menu::layout(int width, int height) const {
    Layout out;
    const std::size_t entries = page().entries.size();
    out.count = std::min<std::size_t>(entries, kMostRows);
    // The chosen entry stays in view, with one more on each side where there is one.
    if (entries > out.count) {
        out.first = std::min(selected_ + 2 > out.count ? selected_ + 2 - out.count : 0, entries - out.count);
    }
    const int high = kTitle + static_cast<int>(out.count) * (kRowHigh + kGap) + kFoot;
    out.size = std::max(1, std::min({height / 260, width / (kWidth + 10), height / (high + 6)}));
    out.width = std::min(kWidth * out.size, width);
    out.row = kRowHigh * out.size;
    out.left = (width - out.width) / 2;
    out.top = std::max(0, (height - high * out.size) / 2) + kTitle * out.size;
    return out;
}

std::optional<MenuEvent> Menu::choose() {
    Entry& entry = pages_[way_.back()].entries[selected_];
    if (entry.kind == Entry::Kind::button) {
        if (entry.page.empty()) {
            return MenuEvent{entry.name};
        }
        way_.push_back(find(entry.page));
        selected_before_.push_back(selected_);
        selected_ = 0;
        return std::nullopt;
    }
    if (entry.kind == Entry::Kind::choice && !entry.options.empty()) {
        entry.chosen = (entry.chosen + 1) % entry.options.size();
        return MenuEvent{entry.name};
    }
    if (entry.kind == Entry::Kind::words) {
        selected_ = std::min(selected_ + 1, page().entries.size() - 1);  // done with typing: on to the next
    }
    return std::nullopt;
}

std::optional<MenuEvent> Menu::step(const MenuInput& input, int width, int height) {
    if (input.back) {
        if (way_.size() == 1) {
            return MenuEvent{"back"};
        }
        way_.pop_back();
        selected_ = selected_before_.back();
        selected_before_.pop_back();
        return std::nullopt;
    }
    std::vector<Entry>& entries = pages_[way_.back()].entries;
    if (entries.empty()) {
        return std::nullopt;
    }
    if (input.up != input.down) {
        selected_ = (selected_ + (input.up ? entries.size() - 1 : 1)) % entries.size();
    }
    if (input.scroll != 0) {
        const auto last = static_cast<std::ptrdiff_t>(entries.size()) - 1;
        selected_ = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(selected_) + input.scroll, 0, last));
    }
    bool chosen = input.choose, onward = input.right, backward = input.left;
    if (input.pointer_moved || input.clicked) {
        const Layout at = layout(width, height);
        const int down = input.pointer_y - at.top, step = at.row + kGap * at.size;
        if (input.pointer_x >= at.left && input.pointer_x < at.left + at.width && down >= 0 && down % step < at.row && static_cast<std::size_t>(down / step) < at.count) {
            selected_ = at.first + static_cast<std::size_t>(down / step);
            if (input.clicked && entries[selected_].kind == Entry::Kind::choice) {
                // Of the value, the left half goes back. Everything else, the name too, goes on.
                const bool on_left = input.pointer_x >= at.left + at.width / 2 && input.pointer_x < at.left + at.width * 3 / 4;
                (on_left ? backward : onward) = true;
            } else {
                chosen = chosen || (input.clicked && entries[selected_].kind == Entry::Kind::button);
            }
        }
    }
    Entry& entry = entries[selected_];
    if (entry.kind == Entry::Kind::words) {
        if (input.erase) {
            erase_last_sign(entry.text);
        }
        for (std::string_view rest = input.typed; !rest.empty();) {
            const std::string_view before = rest;
            if (may_be_typed(entry, take_sign(rest)) && signs_in(entry.text) < entry.longest) {
                entry.text += before.substr(0, before.size() - rest.size());
            }
        }
    }
    if (entry.kind == Entry::Kind::choice && !entry.options.empty() && onward != backward) {
        const std::size_t before = entry.chosen;
        entry.chosen = onward ? std::min(entry.chosen + 1, entry.options.size() - 1) : entry.chosen - (entry.chosen > 0 ? 1 : 0);
        return entry.chosen != before ? std::optional(MenuEvent{entry.name}) : std::nullopt;
    }
    return chosen ? choose() : std::nullopt;
}

void Menu::draw(Flat& flat, int width, int height) const {
    const Layout at = layout(width, height);
    const int size = at.size, pad = 5 * size;
    flat.box(0, 0, width, height, kDim);
    const std::string& title = page().title;
    const int big = 2 * size, title_y = at.top - (kTitle - 3) * size;
    flat.text((width - text_width(title, big)) / 2, title_y, big, title, kWords);
    if (!page().note.empty()) {
        flat.text((width - text_width(page().note, size)) / 2, title_y + 20 * size, size, page().note, kQuiet);
    }
    int y = at.top;
    for (std::size_t i = at.first; i < at.first + at.count; ++i, y += at.row + kGap * size) {
        const Entry& entry = page().entries[i];
        const bool chosen = i == selected_;
        flat.box(at.left, y, at.width, at.row, chosen ? kChosen : kRow);
        const int text_y = y + pad;
        if (entry.kind == Entry::Kind::button && entry.value.empty()) {
            const std::string label = fitting(entry.label, size, at.width - 2 * pad);
            flat.text(at.left + (at.width - text_width(label, size)) / 2, text_y, size, label, kWords);
            continue;
        }
        flat.text(at.left + pad, text_y, size, fitting(entry.label, size, at.width / 2 - 2 * pad), kWords);
        const int from = at.left + at.width / 2, wide = at.width / 2 - pad;
        if (entry.kind == Entry::Kind::words) {
            flat.box(from, y + 2 * size, wide + pad - 2 * size, at.row - 4 * size, {0, 0, 0, 120});
            std::string shown = entry.text + (chosen ? "_" : "");
            while (text_width(shown, size) > wide - 2 * size) {  // the end is what is being typed
                do {
                    shown.erase(0, 1);
                } while (!shown.empty() && is_continuation(shown.front()));
            }
            flat.text(from + 2 * size, text_y, size, shown, kWords);
            continue;
        }
        if (entry.kind == Entry::Kind::button) {
            const std::string value = fitting(entry.value, size, wide);
            flat.text(from + (wide - text_width(value, size)) / 2, text_y, size, value, kWords);
            continue;
        }
        const std::string value = entry.options.empty() ? "" : fitting(entry.options[entry.chosen], size, wide - 20 * size);
        flat.text(from + (wide - text_width(value, size)) / 2, text_y, size, value, kWords);
        if (chosen && entry.chosen > 0) {
            flat.text(from, text_y, size, "<", kWords);
        }
        if (chosen && entry.chosen + 1 < entry.options.size()) {
            flat.text(from + wide - 4 * size, text_y, size, ">", kWords);
        }
    }
    if (page().entries.size() > at.count) {
        const std::string where = std::format("{} of {}", selected_ + 1, page().entries.size());
        flat.text((width - text_width(where, size)) / 2, y + 2 * size, size, where, kQuiet);
    }
}

}  // namespace engine
