#include "engine/platform/bindings.hpp"

#include <algorithm>
#include <ranges>

namespace engine {

namespace {

// In the order of Control. What is missing at the end would be empty.
constexpr std::array<std::string_view, kControls> kNames{"forward", "back", "left", "right", "jump", "crouch", "sprint", "use", "attack", "fly", "menu", "full_screen", "numbers", "fewer_pixels", "pick", "borders", "trace", "next", "previous"};
static_assert(all_named(kNames), "a control without a name, or two with the same");

std::string_view device_of(std::string_view input) { return input.substr(0, input.find(' ')); }
bool makes_sense(std::string_view input) {
    const std::string_view device = device_of(input);
    return (device == "key" || device == "mouse" || device == "pad") && input.size() > device.size() + 1;
}

}  // namespace

std::string_view name_of(Control control) { return kNames[static_cast<std::size_t>(control)]; }
std::optional<Control> control_named(std::string_view name) {
    const auto found = std::ranges::find(kNames, name);
    return found == kNames.end() ? std::nullopt : std::optional(static_cast<Control>(found - kNames.begin()));
}

Bindings::Bindings()
    : inputs_{{{"key W"}, {"key S"}, {"key A"}, {"key D"},
               {"key Space", "pad a"},                            // jump
               {"key Left Ctrl", "key C", "pad b"},               // crouch
               {"key Left Shift", "key Right Shift", "pad leftstick"},  // sprint
               {"mouse right", "key E", "pad x", "pad lefttrigger"},    // use
               {"mouse left", "pad righttrigger"},                // attack
               {"key F", "pad y"},                                // fly
               {"key Escape", "pad start"},                       // menu
               {"key F11"},                                       // full screen
               {"key F3", "pad back"},                            // numbers
               {"key F4"},                                        // fewer pixels
               {"mouse middle", "pad rightstick"},                // pick
               {"key F6"},                                        // borders
               {"key F8"},                                        // trace
               {"pad rightshoulder"},                             // next
               {"pad leftshoulder"}}} {}                          // previous

void Bindings::take_away(std::string_view input) {
    for (std::vector<std::string>& inputs : inputs_) {
        std::erase(inputs, input);
    }
}

bool Bindings::bind(Control control, std::string_view input) {
    if (input == kAlwaysMenu || !makes_sense(input)) {
        return false;
    }
    std::vector<std::string>& mine = inputs_[static_cast<std::size_t>(control)];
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
    const Bindings usual;
    std::string out;
    for (std::size_t i = 0; i < kControls; ++i) {
        if (inputs_[i] == usual.inputs_[i]) {
            continue;
        }
        const std::string start = "control " + std::string(kNames[i]) + " =";
        if (inputs_[i].empty()) {
            out += start + "\n";
        }
        for (const std::string& input : inputs_[i]) {
            out += start + " " + input + "\n";
        }
    }
    return out;
}

void Bindings::Reader::line(std::string_view control, std::string_view input) {
    const std::optional<Control> which = control_named(control);
    if (!which || (!input.empty() && !makes_sense(input))) {
        return;
    }
    std::vector<std::string>& mine = to_.inputs_[static_cast<std::size_t>(*which)];
    if (!std::exchange(read_[static_cast<std::size_t>(*which)], true)) {
        mine.clear();
        if (*which == control_of(Action::menu)) {
            mine.emplace_back(kAlwaysMenu);
        }
    }
    if (!input.empty() && input != kAlwaysMenu) {
        to_.take_away(input);
        mine.emplace_back(input);
    }
}

}  // namespace engine
