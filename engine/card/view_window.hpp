// A small window on the desktop for who draws with a CardRenderer: it shows a view, and tells what mouse and keyboard did. Nothing of engine/voxel comes along.
// For viewers and tools. A game has more to ask of its window, such as keys that the player chooses and a gamepad: that is SdlWindow.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "engine/card/card_renderer.hpp"

struct SDL_Window;
union SDL_Event;

namespace engine {

class ViewWindow {
public:
    struct Input {  // since it was last asked
        bool wants_to_close = false;
        float right = 0, down = 0;      // how far the mouse was dragged with a button held, in the desktop's units
        float nearer = 0;               // notches of the wheel, turned away from the hand
        std::vector<std::string> keys;  // pressed, one after another, as this keyboard calls them: "N", "Left", "Space". A key that is held comes again and again
    };

    // Width and height in the desktop's units. The card has to be open for a desktop. Throws std::runtime_error if there can be no window.
    ViewWindow(Card& card, const CardRenderer& renderer, const std::string& title, int width, int height);
    ~ViewWindow();
    ViewWindow(const ViewWindow&) = delete;
    ViewWindow& operator=(const ViewWindow&) = delete;

    int width() const;  // in true pixels, at least 1
    int height() const;
    bool visible() const;
    void call(const std::string& title);
    Input read();            // while nothing of it can be seen it waits a moment for something to happen
    void show(ViewId view);  // its last picture; waits for the screen's beat. std::invalid_argument if it has none

private:
    static void take(const SDL_Event& event, Input& into);
    Card& card_;
    const CardRenderer& renderer_;
    SDL_Window* window_;
};

}  // namespace engine
