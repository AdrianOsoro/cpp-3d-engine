// What the player has set, kept in a small text file that a person can read and change: "view = 2048", one to a line.
#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <string_view>

#include "engine/platform/bindings.hpp"

namespace engine {

struct Settings {
    double view = 2048;         // metres
    double share = 1;           // of the pixels each way, see CardPainter::draw_share; 0 is automatic
    std::string shadows = "normal";  // of the sun: "off", "normal" or "fine"
    double mouse = 1;           // times the usual speed
    bool mouse_turned = false;  // pushing the mouse away looks down
    bool full_screen = false;
    bool follow_beat = true;    // see Window::follow_beat
    double most_frames = 0;     // a second; 0 is no limit
    Bindings bindings{};        // what each key does, of the game that these settings are for
    std::set<std::string> known_keys = {};  // hints that are not needed any more, see hud.hpp
    friend bool operator==(const Settings&, const Settings&) = default;
};

std::string to_text(const Settings& settings);
// Lines that make no sense are passed over, numbers are brought into their limits, and what is missing keeps its usual value: a
// damaged file must never keep anyone from playing.
// `usual`: what the game begins with. Its bindings have to know the game's actions, or their lines are passed over.
Settings settings_from(std::string_view text, const Settings& usual = {});

// The folder for settings on this computer: $XDG_CONFIG_HOME/GAME, or ~/.config/GAME. Empty if there is neither.
std::filesystem::path settings_folder(std::string_view game);
Settings load_settings(const std::filesystem::path& file, const Settings& usual = {});
// The old file stays until the new one is whole. False if it could not be written.
bool save_settings(const std::filesystem::path& file, const Settings& settings);

}  // namespace engine
