// Opens the graphics card and a window, plays one game in it, and closes everything again. This is all that a game's main() needs:
//
//   int main() {
//       return engine::run({.title = "Mine", .actions = kKeys}, [](engine::Host& host) { return std::make_unique<Mine>(host); });
//   }
//
// Whatever an errand still uses must outlive the errands, which end after the game: make it in main(), before run().
#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "engine/app/game.hpp"
#include "engine/card/card_panel.hpp"
#include "engine/card/card.hpp"
#include "engine/platform/action_table.hpp"
#include "engine/view/daylight.hpp"

namespace engine {

class Card;
class CardPainter;
class SdlWindow;

struct AppRules {
    std::string title = "Game";
    ActionTable actions{};           // the usual keys; a game with settings tells the window of others by itself
    int width = 1280, height = 720;  // of the window at the start, in the desktop's units
    std::optional<int> samples{};    // 1, 2, 4 or 8: how many points of each pixel are looked at along edges. None: 4, or as smooth_over_time has it
    Vec3 to_sun = kAfternoonSun;     // from where the light comes: the sky, its colours and the shade follow from it (view/daylight.hpp)
    bool clouds = false;             // in the sky. They come a few seconds after the start, see CardPainter::draw_clouds() and PictureNumbers::sky_ready
    bool glow = false;               // a faint one round what is very bright, such as the sun. If the card refuses it there is none, and the log says so
    bool smooth_over_time = false;   // edges, by mixing each picture with those before (CardPainter::smooth_over_time()). Then `samples` does not count. What is asked for here and not there, the log tells: app/effects.hpp
    bool occlusion = false;           // soft shade where things stand close together; only with smooth_over_time, see CardPainter::draw_occlusion()
    bool mirrors = false;             // smooth things and water mirror what is around them; only with occlusion, see CardPainter::draw_mirrors()
    bool shadows = false;            // of the sun, thrown by what the game puts into Picture::casters. ScreenRules::shadows says how fine
    double step = 1.0 / 60;          // seconds that the world moves on by
    std::filesystem::path traces{};  // see LoopRules. It also gets crash.json, what all threads did before an error
    unsigned threads = 0;            // for Host::jobs(); 0 is one for each of the processor's. A world must come out the same on any number
    std::filesystem::path logs{};    // a folder: each start writes a file there, named after the title (base/log.hpp). Empty: only the terminal is told
    // Files for a game that is Recordable (game.hpp): one to write it down in, and one to play again without a card and a window.
    std::filesystem::path record{}, replay{};
    // For tests: nothing appears on the desktop, and each picture is exactly one step.
    Desktop desktop = Desktop::yes;
    bool step_each_picture = false;
    std::filesystem::path sound{};  // for tests: a WAV file for all that was to be heard, see LoopRules. Nothing sounds on the desktop then
    // Knobs for a developers' tool: open_panel from engine/panel/panel.hpp. A finished game leaves it empty.
    std::function<std::unique_ptr<CardPanel>(Card&, CardPainter&, SdlWindow&)> panel{};
};

inline constexpr int kFailed = 1, kNoCard = 77;  // a test that cannot be done on this computer returns 77

// Returns what main() should return: what the game said when it left, or kFailed after an error, or kNoCard if there is no card
// for a test. A replay returns 0 if every whole second ends as it did then, or else 1. The error is written to the log and the terminal once the game has ended, so its destructor may still save something.
// An error on a thread that is not the engine's own, or a second one while the game ends, ends the program at once.
int run(const AppRules& rules, const Start& start);

// The same without a card, a window and a loop, for a tool that works with a game: its log, its traces and what becomes of an error
// are those of a game, and it returns what `work` returned. Of the rules it needs only the title, the traces and the logs.
int run_without_window(const AppRules& rules, const std::function<int()>& work);

}  // namespace engine
