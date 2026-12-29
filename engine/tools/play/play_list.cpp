#include "engine/tools/play/play_list.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <numbers>
#include <print>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "engine/tools/play/keys.hpp"

namespace tools {

using namespace engine;

namespace {

constexpr double kDegree = std::numbers::pi / 180;
constexpr double kPatience = 5;     // seconds without coming closer
constexpr double kLoadPatience = 120;  // seconds of frames

void hold(Actions& actions, const std::string& word, bool now) {
    for (const auto& [name, field, value] : {std::tuple{"forward", &Actions::forward, 1.0F}, {"back", &Actions::forward, -1.0F}, {"right", &Actions::right, 1.0F}, {"left", &Actions::right, -1.0F}}) {
        if (word == name) {
            actions.*field = value;
            return;
        }
    }
    for (const ActionRow& row : kKeyRows) {
        if (word == row.name) {
            const auto action = static_cast<Action>(row.action);
            now ? actions.press(action) : actions.hold(action);
            return;
        }
    }
    throw std::runtime_error("no such action: " + word);
}

void key(Actions& actions, const std::string& word) {
    if (word == "menu") {
        actions.press(Control::menu);
        actions.menu.back = true;
        return;
    }
    for (const auto& [name, field] : {std::pair{"up", &MenuInput::up}, {"down", &MenuInput::down}, {"left", &MenuInput::left}, {"right", &MenuInput::right}, {"choose", &MenuInput::choose},
                                      {"back", &MenuInput::back}, {"erase", &MenuInput::erase}}) {
        if (word == name) {
            actions.menu.*field = true;
            return;
        }
    }
    throw std::runtime_error("no such key: " + word);
}

// What only does something in the world itself. While a menu is open it would go there, or nowhere.
bool is_for_the_world(const std::vector<std::string>& words) {
    return std::ranges::contains(std::array{"use", "attack", "slot", "look", "aim", "go"}, words[0]) || (words[0] == "wait" && words.size() > 2);
}

// Whether "oak_door[open=true]" is true of "minecraft:oak_door[facing=east,open=true]".
bool is_like(std::string_view name, std::string_view wanted) {
    const auto parts = [](std::string_view text) {
        std::vector<std::string> out(1);
        for (const char c : text.substr(text.find(':') + 1)) {  // 0 if there is none
            if (c == '[' || c == ',') {
                out.emplace_back();
            } else if (c != ']') {
                out.back() += c;
            }
        }
        return out;
    };
    const auto have = parts(name), want = parts(wanted);
    return have[0] == want[0] && std::ranges::all_of(want, [&](const std::string& part) { return std::ranges::contains(have, part); });
}

}  // namespace

PlayList::PlayList(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) {
        throw std::runtime_error("cannot read " + file.string());
    }
    int number = 0;
    for (std::string line; std::getline(in, line);) {
        ++number;
        std::istringstream words(line.substr(0, line.find('#')));
        Order order{number, {}};
        for (std::string word; words >> word;) {
            order.words.push_back(word);
        }
        if (!order.words.empty()) {
            orders_.push_back(std::move(order));
        }
    }
}

std::optional<std::string> PlayList::step(const Around& around, Actions& actions) {
    if (done()) {
        return std::nullopt;
    }
    const Order& order = orders_[next_];
    const std::vector<std::string>& words = order.words;
    const auto word = [&](std::size_t i) -> const std::string& {
        if (i >= words.size()) {
            throw std::runtime_error("something is missing");
        }
        return words[i];
    };
    const auto number = [&](std::size_t i) {
        std::size_t used = 0;
        const double value = std::stod(word(i), &used);
        if (used != word(i).size()) {
            throw std::runtime_error("no number: " + word(i));
        }
        return value;
    };
    const auto turn_to = [&](double yaw, double pitch) {
        actions.turn_right = static_cast<float>(std::remainder(yaw - around.yaw, 2 * std::numbers::pi));
        actions.turn_up = static_cast<float>(pitch - around.pitch);
    };
    std::optional<std::string> picture;
    bool over = true;
    try {
        const std::string& what = word(0);
        const int frame = frame_++;
        bool must_be_closed = is_for_the_world(words);
        if (what == "key") {  // down in one frame and up in the next, one after another
            if (frame % 2 == 0) {
                key(actions, word(static_cast<std::size_t>(1 + frame / 2)));
            }
            over = static_cast<std::size_t>(1 + (frame + 1) / 2) >= words.size();
        } else if (what == "type") {
            for (std::size_t i = 1; i < words.size(); ++i) {
                actions.menu.typed += (i > 1 ? " " : "") + words[i];
            }
        } else if (what == "press") {
            for (std::size_t i = 1; i < words.size(); ++i) {
                actions.menu.pressed += (i > 1 ? " " : "") + words[i];
            }
        } else if (what == "land") {
            // The first frames ask for what is missing; before that nothing is under way.
            over = frame > 10 && around.all_loaded;
            must_be_closed = over;
            if (frame * kFrame > kLoadPatience * 60) {
                throw std::runtime_error("the land does not come");
            }
        } else if (what == "wait") {
            for (std::size_t i = 2; i < words.size(); ++i) {
                hold(actions, words[i], frame == 0);
            }
            over = (frame + 1) * kFrame >= number(1);
        } else if (what == "use" || what == "attack") {
            const double seconds = words.size() > 1 ? number(1) : 0;
            over = frame > 0 && frame * kFrame >= seconds;
            if (!over) {
                hold(actions, what, frame == 0);
            }
        } else if (what == "slot") {
            actions.slot = static_cast<int>(number(1)) - 1;
        } else if (what == "look") {
            turn_to(number(1) * kDegree, number(2) * kDegree);
        } else if (what == "aim") {
            const engine::Vec3 line = Place{number(1), number(2), number(3)} - around.eye;
            turn_to(std::atan2(line.x, -line.z), std::atan2(line.y, std::hypot(line.x, line.z)));
        } else if (what == "go") {
            const double x = number(1) - around.feet.x, z = number(2) - around.feet.z, distance = std::hypot(x, z);
            if (frame == 0 || distance < closest_ - 0.05) {
                closest_ = distance;
                waited_ = 0;
            } else if ((waited_ += kFrame) > kPatience) {
                throw std::runtime_error("something is in the way");
            }
            over = distance < (words.size() > 3 ? 2 : 0.4);  // who flies fast makes almost a metre in a frame
            if (!over) {
                turn_to(std::atan2(x, -z), 0);
                actions.forward = 1;
                for (std::size_t i = 3; i < words.size(); ++i) {
                    hold(actions, words[i], frame == 0);
                }
            }
        } else if (what == "above" || what == "below") {
            if ((what == "above") != (around.feet.y > number(1))) {
                throw std::runtime_error("the feet are at " + std::to_string(around.feet.y));
            }
        } else if (what == "cell") {
            const std::string name = around.name_of_cell({static_cast<int>(number(1)), static_cast<int>(number(2)), static_cast<int>(number(3))});
            if (!is_like(name, word(4))) {
                throw std::runtime_error("there is " + name);
            }
        } else if (what == "memory") {
            std::println("memory {}: {}", word(1), around.memory());
        } else if (what == "picture") {
            picture = word(1);
        } else {
            throw std::runtime_error("no such order: " + what);
        }
        if (must_be_closed && around.menu_open) {
            throw std::runtime_error("the menu is still open" + (around.trouble.empty() ? "" : ": " + std::string(around.trouble)));
        }
    } catch (const std::exception& error) {
        throw std::runtime_error("line " + std::to_string(order.line) + ": " + error.what());
    }
    if (over) {
        ++next_;
        frame_ = 0;
    }
    return picture;
}

}  // namespace tools
