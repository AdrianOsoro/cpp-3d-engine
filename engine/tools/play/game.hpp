// The game itself: its worlds, its menu, its settings and what it draws. The program round it opens the window and calls these
// functions once in each frame: step(), look() and draw(), and close() at the end.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/base/frame_pace.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/change/world_save.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/draw/flat.hpp"
#include "engine/menu/game_menu.hpp"
#include "engine/menu/hud.hpp"
#include "engine/menu/settings.hpp"
#include "engine/platform/actions.hpp"
#include "engine/tools/play/frame_heap.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/tools/play/options.hpp"
#include "engine/tools/play/row_pictures.hpp"
#include "engine/tools/play/session.hpp"
#include "engine/tools/play/sharpness.hpp"
#include "engine/view/land_borders.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

// What a game is given by the program that runs it.
struct Host {
    engine::CardPainter& painter;
    engine::SdlWindow& window;
    engine::Errands& errands;
    engine::FramePace& pace;
    const engine::FrameTimer& timer;
    const FrameHeap& heap;  // for the numbers on the screen
};

class Game {
public:
    // `source`: where the land comes from. Both must outlive the game, and so must the options.
    Game(const Host& host, engine::WorldSource& source, const Options& options);

    // One frame of the player and the world. False if the program shall end now.
    bool step(engine::Actions actions, const engine::FramePace::Frame& frame, double seconds);
    void look();  // chooses what is seen, for draw()
    void draw(const engine::FramePace::Frame& frame, double seconds);
    void close();

    bool is_over() const { return over_; }  // someone has chosen to leave, and this is the last frame
    bool sees_land() const { return !items_.empty(); }
    bool menu_is_open() const { return menu_.is_open(); }
    const std::string& trouble() const { return trouble_; }  // why the last world could not be entered; empty if it could
    bool follows_beat() const { return follows_beat_; }  // each picture waits for the screen's next one
    Session& session() { return *session_; }
    // Whether something took long that has nothing to do with speed, such as opening a world. Tells it once.
    bool take_halt() { return std::exchange(halted_, false); }
    FrameParts take_parts() { return std::exchange(parts_, {}); }  // of the frame before

private:
    bool enter(const std::string& name);  // false, and a world without a save, if the one that was wanted cannot be used
    void start_playing(const std::string& name);
    bool save_world();  // true if it may be left now
    void follow_settings();  // makes everything follow the settings, after a change and at the start
    void follow_bindings();  // the same for the keys
    std::string keys_of(engine::Control control, bool all) const;  // as the player reads them; not all: the first of keyboard and mouse
    void save_settings_now();
    void press_keys(const engine::Actions& actions);  // those that work in the menu too
    void answer(const engine::MenuWish& wish);
    void draw_hud(int width, int height);

    Host host_;
    engine::WorldSource& source_;
    const Options& options_;
    std::filesystem::path settings_file_;
    engine::Settings kept_, settings_;  // the second with what the command line says instead
    bool teaches_;                      // shows the keys that were never used
    engine::LoadRules rules_;
    std::filesystem::path worlds_folder_;
    engine::SavedWorlds saved_;
    std::vector<std::string> worlds_;  // the one played last comes first
    std::optional<Session> session_;
    const SaveInTrouble save_in_trouble_{session_};
    std::string trouble_;  // why a world could not be entered
    bool halted_ = false;

    engine::GameMenu menu_;
    RowPictures pictures_;
    engine::Hud hud_;
    engine::Hints hints_{{}};
    engine::Messages messages_;
    engine::FreshPresses fresh_;
    engine::Flat flat_;
    engine::DebugLines debug_;
    engine::LandBorders borders_;
    bool shows_borders_ = false;
    engine::UnsavedWarning unsaved_;
    bool follows_beat_ = true, over_ = false;

    std::vector<engine::DrawItem> items_;
    std::optional<engine::Camera> camera_;
    Sharpness sharpness_;
    double share_ = 1;
    bool numbers_;
    double since_numbers_;
    std::string number_lines_;
    FrameParts parts_;
};

}  // namespace tools
