#include "engine/platform/bindings.hpp"

#include <algorithm>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace engine {

Bindings::Bindings(const ActionTable& game) : game_(game), inputs_(kOwnControls + game.rows().size()) {
    for (std::size_t i = 0; i < inputs_.size(); ++i) {
        for (const std::string_view input : row_of(static_cast<Control>(i)).usual) {
            if (!input.empty()) {
                take_away(input);  // the game's come last, so it is the engine's own that lose
                inputs_[i].emplace_back(input);
            }
        }
    }
}

const ActionRow& Bindings::row_of(Control control) const {
    const std::size_t i = index_of(control);
    if (i >= controls()) {
        throw std::out_of_range("this game has no such action");
    }
    return i < kOwnControls ? kOwnRows[i] : game_.rows()[i - kOwnControls];
}

std::optional<Control> Bindings::control_named(std::string_view name) const {
    for (std::size_t i = 0; i < controls(); ++i) {
        if (name_of(static_cast<Control>(i)) == name) {
            return static_cast<Control>(i);
        }
    }
    return std::nullopt;
}

void Bindings::take_away(std::string_view input) {
    for (std::vector<std::string>& inputs : inputs_) {
        std::erase(inputs, input);
    }
}

bool Bindings::bind(Control control, std::string_view input) {
    if (input == kAlwaysMenu || !makes_sense(input)) {
        return false;
    }
    std::vector<std::string>& mine = inputs_.at(index_of(control));
    const auto had = std::ranges::find_if(inputs_, [&](const std::vector<std::string>& one) { return std::ranges::contains(one, input); });
    const auto goes = [&](const std::string& one) { return device_of(one) == device_of(input) && one != kAlwaysMenu; };
    std::string old;
    if (const auto first = std::ranges::find_if(mine, goes); first != mine.end()) {
        old = *first;
    }
    if (had != inputs_.end() && &*had != &mine) {
        if (old.empty()) {
            std::erase(*had, input);
        } else {
            std::ranges::replace(*had, std::string(input), old);
        }
    }
    std::erase_if(mine, goes);
    mine.insert(mine.begin() + (std::ranges::contains(mine, kAlwaysMenu) ? 1 : 0), std::string(input));  // that one stays the first
    return true;
}

std::string Bindings::to_text() const {
    const Bindings usual = this->usual();
    std::string out;
    for (std::size_t i = 0; i < controls(); ++i) {
        if (inputs_[i] == usual.inputs_[i]) {
            continue;
        }
        const std::string start = "control " + std::string(name_of(static_cast<Control>(i))) + " =";
        if (inputs_[i].empty()) {
            out += start + "\n";
        }
        for (const std::string& input : inputs_[i]) {
            out.append(start).append(" ").append(input).append("\n");
        }
    }
    return out;
}

void Bindings::Reader::line(std::string_view control, std::string_view input) {
    const std::optional<Control> which = to_.control_named(control);
    if (!which || (!input.empty() && !makes_sense(input))) {
        return;
    }
    std::vector<std::string>& mine = to_.inputs_[index_of(*which)];
    if (!std::exchange(read_[index_of(*which)], true)) {
        mine.clear();
        if (*which == Control::menu) {
            mine.emplace_back(kAlwaysMenu);
        }
    }
    if (!input.empty() && input != kAlwaysMenu) {
        to_.take_away(input);
        mine.emplace_back(input);
    }
}

}  // namespace engine
