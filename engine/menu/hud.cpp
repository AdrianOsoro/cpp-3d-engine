#include "engine/menu/hud.hpp"

#include <algorithm>
#include <cmath>
#include <ranges>

namespace engine {

namespace {

constexpr Colour kWords{255, 255, 255}, kGround{10, 14, 20, 130}, kChosen{255, 255, 255, 230};
constexpr int kPlace = 24, kPicture = 16, kGap = 2;  // of the row, in points
constexpr std::size_t kMostMessages = 4;

Colour on_screen(const std::array<float, 3>& light) {
    const auto part = [&](std::size_t i) { return static_cast<std::uint8_t>(std::lround(255 * std::pow(std::clamp(light[i], 0.0F, 1.0F), 1 / 2.2F))); };
    return {part(0), part(1), part(2)};
}

int row_top(int height, int size) { return height - (kPlace + 6) * size; }

}  // namespace

int letter_size(int height) { return std::max(1, height / 400); }

void Hud::draw(Flat& flat, int width, int height) const {
    const int size = letter_size(height);
    // White on a dark rim: one of the two shows on every ground.
    const int arm = 5 * size, middle_x = width / 2, middle_y = height / 2, thin = std::max(1, size / 2);
    flat.box(middle_x - arm - thin, middle_y - 2 * thin, 2 * arm + 2 * thin, 4 * thin, {0, 0, 0, 110});
    flat.box(middle_x - 2 * thin, middle_y - arm - thin, 4 * thin, 2 * arm + 2 * thin, {0, 0, 0, 110});
    flat.box(middle_x - arm, middle_y - thin, 2 * arm, 2 * thin, kWords);
    flat.box(middle_x - thin, middle_y - arm, 2 * thin, 2 * arm, kWords);
    if (row.empty()) {
        return;
    }
    const int step = (kPlace + kGap) * size, top = row_top(height, size);
    int x = (width - static_cast<int>(row.size()) * step + kGap * size) / 2;
    for (std::size_t i = 0; i < row.size(); ++i, x += step) {
        flat.box(x, top, kPlace * size, kPlace * size, kGround);
        if (!row[i].name.empty()) {
            const int left = x + (kPlace - kPicture) / 2 * size, foot = top + (kPlace + kPicture) / 2 * size;  // one sixteenth is one point
            for (const FlatPart& part : row[i].shape) {
                flat.box(left + part.left * size, foot - part.top * size, (part.right - part.left) * size, (part.top - part.bottom) * size, on_screen(row[i].colour));
            }
        }
        flat.text(x + 2 * size, top + 2 * size, std::max(1, size / 2), std::to_string(i + 1), kWords);
        if (i == chosen) {
            flat.frame(x, top, kPlace * size, kPlace * size, size, kChosen);
        }
    }
    if (chosen < row.size() && !row[chosen].name.empty()) {
        const std::string& name = row[chosen].name;
        flat.text((width - text_width(name, size)) / 2, top - 11 * size, size, name, kWords);
    }
}

void Messages::say(std::string_view text, double seconds) {
    if (const auto same = std::ranges::find(messages_, text, &Message::text); same != messages_.end()) {
        same->left = std::max(same->left, seconds);
        return;
    }
    messages_.push_back({std::string(text), seconds});
    if (messages_.size() > kMostMessages) {
        messages_.erase(messages_.begin());
    }
}

void Messages::step(double seconds) {
    for (Message& message : messages_) {
        message.left -= seconds;
    }
    std::erase_if(messages_, [](const Message& message) { return message.left <= 0; });
}

void Messages::draw(Flat& flat, int width, int height) const {
    const int size = letter_size(height);
    int y = row_top(height, size) - 30 * size;
    for (auto message = messages_.rbegin(); message != messages_.rend(); ++message, y -= 16 * size) {
        const int wide = text_width(message->text, size);
        flat.box((width - wide) / 2 - 4 * size, y - 3 * size, wide + 8 * size, 13 * size, kGround);
        flat.text((width - wide) / 2, y, size, message->text, kWords);
    }
}

std::vector<Hint> usual_hints(const std::function<std::string(Control)>& label) {
    using Of = Hint::Of;
    const auto key = [&](Action action) { return label(control_of(action)); };
    const std::string going = label(Control::forward) + " " + label(Control::left) + " " + label(Control::back) + " " + label(Control::right);
    return {
        {Of::turning, {}, "look", "Mouse", "look round"},
        {Of::going, {}, "walk", going, "walk"},
        {Of::action, Action::jump, "jump", key(Action::jump), "jump; fly up"},
        {Of::action, Action::sprint, "run", key(Action::sprint), "run"},
        {Of::action, Action::crouch, "crouch", key(Action::crouch), "crouch; fly down"},
        {Of::action, Action::attack, "take", key(Action::attack), "take away"},
        {Of::action, Action::use, "put", key(Action::use), "put down; open a door"},
        {Of::choosing, {}, "choose", "Wheel, 1 to 9", "choose what to put down"},
        {Of::action, Action::pick, "pick", key(Action::pick), "take the same kind in hand"},
        {Of::action, Action::fly, "fly", key(Action::fly), "fly, and walk again"},
        {Of::action, Action::menu, "menu", key(Action::menu), "menu"},
    };
}

bool Hints::step(const Actions& actions, std::set<std::string>& known) const {
    bool fresh = false;
    for (const Hint& hint : hints_) {
        const bool used = hint.of == Hint::Of::turning ? actions.turn_right != 0 || actions.turn_up != 0
                          : hint.of == Hint::Of::going ? actions.forward != 0 || actions.right != 0
                          : hint.of == Hint::Of::choosing ? actions.slot >= 0 || actions.scroll != 0
                                                       : actions.was_pressed(hint.action);
        fresh = (used && known.insert(hint.name).second) || fresh;
    }
    return fresh;
}

void Hints::draw(Flat& flat, int, int height, const std::set<std::string>& known) const {
    const int size = letter_size(height), step = 12 * size;
    // Gone through twice, first to measure and then to draw: a list of those to show would ask for memory in every frame.
    auto open = hints_ | std::views::filter([&](const Hint& hint) { return !known.contains(hint.name); });
    int keys = 0, does = 0, lines = 0;
    for (const Hint& hint : open) {
        keys = std::max(keys, text_width(hint.keys, size));
        does = std::max(does, text_width(hint.does, size));
        ++lines;
    }
    if (lines == 0) {
        return;
    }
    const int left = 8 * size, high = lines * step;
    int y = (height - high) / 2;
    flat.box(left - 4 * size, y - 4 * size, keys + does + 16 * size, high + 4 * size, kGround);
    for (const Hint& hint : open) {
        flat.text(left, y, size, hint.keys, {255, 226, 150});
        flat.text(left + keys + 8 * size, y, size, hint.does, kWords);
        y += step;
    }
}

}  // namespace engine
