// What lies on the screen while playing: a cross in the middle, the row of things to place, short messages, and for a new player
// the keys. Only looks: what is in the row and which one is chosen is decided elsewhere.
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/draw/flat.hpp"
#include "engine/draw/side_view.hpp"
#include "engine/platform/actions.hpp"
#include "engine/platform/bindings.hpp"

namespace engine {

int letter_size(int height);  // pixels to a point for everything here, by the height of the picture

struct RowThing {
    std::string name;                // empty: nothing lies in this place
    std::array<float, 3> colour{};  // as in Material: light, not yet what a screen shows
    std::vector<FlatPart> shape = {FlatPart{}};
};

struct Hud {
    std::vector<RowThing> row = {};  // usually nine; without any, no row is drawn
    std::size_t chosen = 0;
    void draw(Flat& flat, int width, int height) const;
};

// Short messages above the row. The same one again stays longer instead of standing there twice.
class Messages {
public:
    void say(std::string_view text, double seconds = 4);
    void step(double seconds);
    void draw(Flat& flat, int width, int height) const;
    std::size_t size() const { return messages_.size(); }

private:
    struct Message {
        std::string text;
        double left = 0;
    };
    std::vector<Message> messages_;
};

// The keys, on the left, until each was used once. Which ones the player knows is kept with the settings.
struct Hint {
    enum class Of { turning, going, choosing, action };
    Of of = Of::action;
    Action action{};
    std::string name;  // for the settings
    std::string keys, does;
};
// `label`: the key of a control in the player's words.
std::vector<Hint> usual_hints(const std::function<std::string(Control)>& label);

class Hints {
public:
    explicit Hints(std::vector<Hint> hints) : hints_(std::move(hints)) {}
    // Adds to `known` what was used. True if that was something new.
    bool step(const Actions& actions, std::set<std::string>& known) const;
    void draw(Flat& flat, int width, int height, const std::set<std::string>& known) const;

private:
    std::vector<Hint> hints_;
};

}  // namespace engine
