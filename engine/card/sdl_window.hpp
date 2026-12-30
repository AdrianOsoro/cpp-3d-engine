// A window on the desktop with keyboard, mouse and gamepad, all through SDL. It shows what a CardPainter has drawn.
#pragma once

#include <array>
#include <memory>

#include "engine/card/card_painter.hpp"
#include "engine/platform/screen.hpp"

struct SDL_Window;
struct SDL_Gamepad;

namespace engine {

class SdlWindow : public Window {
public:
    // Width and height in the desktop's units. Throws std::runtime_error if there can be no window.
    SdlWindow(Card& card, CardPainter& painter, const char* title, int width, int height, const LookRules& look = {});
    ~SdlWindow() override;
    SdlWindow(const SdlWindow&) = delete;
    SdlWindow& operator=(const SdlWindow&) = delete;

    int width() const override;
    int height() const override;
    bool visible() const override;
    Actions read_actions(double seconds) override;
    std::vector<std::string> use_bindings(const Bindings& bindings) override;
    std::string label_of(std::string_view input) const override;
    void look_by(const LookRules& look) override { look_ = look; }
    void hold_mouse(bool hold) override;
    bool holds_mouse() const override;
    void take_text(bool take) override;
    void fill_screen(bool fill) override;
    bool fills_screen() const override;
    bool follow_beat(bool follow) override;
    double beat() const override;
    void show() override;

    SDL_Window* handle() const { return window_; }
    void ask_first(Overlay* overlay) { overlay_ = overlay; }  // whether an event is meant for it; nullptr: nobody

private:
    struct Events;
    void open_gamepad(unsigned id);

    CardPainter& painter_;
    Overlay* overlay_ = nullptr;
    LookRules look_;
    SDL_Window* window_ = nullptr;
    SDL_Gamepad* gamepad_ = nullptr;
    bool mouse_held_ = false;
    std::unique_ptr<Events> events_;
};

}  // namespace engine
