// Plays the real game by a written list, one order to a line, so that menus, hands and saving can be tried without anyone at
// the keys. What follows a # is a remark. Nothing here is told to the game but what a player could press.
//   key WORD...               up, down, left, right, choose, back or erase in a menu; menu for Esc
//   type TEXT                 letters, in a menu
//   press key J               any key or button by its name in bindings.hpp, for a menu that asks for one
//   land                      waits until everything round here is loaded and drawn; fails if the menu is open then, and so does
//                             whatever only the world itself understands
//   wait SECONDS [ACTION...]  forward, back, left, right, or an action by its name in keys.hpp: held as long as that
//   aim X Y Z, look YAW PITCH turns the head to a point, or by degrees; yaw 0 is north, 90 east
//   go X Z [ACTION...]        walks straight on to there, or runs or flies if the actions say so
//   slot 1..9                 chooses from the row
//   use, attack [SECONDS]     presses once, or holds
//   above HEIGHT, below HEIGHT, cell X Y Z NAME     fail if it is not so
//   memory NAME               says how much memory and how many open files the program has
//   picture NAME              saves what the screen shows after this
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/maths.hpp"
#include "engine/platform/actions.hpp"

namespace tools {

class PlayList {
public:
    static constexpr double kFrame = 1.0 / 60;  // seconds. Every frame counts as long as this, however long it takes

    struct Around {  // what the list may ask about
        engine::Place eye, feet;
        double yaw = 0, pitch = 0;
        bool all_loaded = false;
        bool menu_open = false;       // then every key and button is the menu's
        std::string_view trouble = {};  // why the last world could not be entered, if that is so
        std::function<std::string(engine::Int3)> name_of_cell;
        std::function<std::string()> memory;
    };

    PlayList() = default;
    explicit PlayList(const std::filesystem::path& file);  // throws std::runtime_error
    bool done() const { return next_ == orders_.size(); }
    // What is pressed in this frame. Returns the name of a picture if one is wanted of it. Throws std::runtime_error, with the
    // number of the line, if something is not as the list says.
    std::optional<std::string> step(const Around& around, engine::Actions& actions);

private:
    struct Order {
        int line = 0;
        std::vector<std::string> words;
    };
    std::vector<Order> orders_;
    std::size_t next_ = 0;
    int frame_ = 0;  // of the present order
    double closest_ = 1e9, waited_ = 0;
};

}  // namespace tools
