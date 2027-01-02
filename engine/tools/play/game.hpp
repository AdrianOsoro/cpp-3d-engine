// The game itself: its worlds, its menu, its settings and what it draws. The engine opens the window and calls these functions, see
// engine/app/game.hpp.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/app/live_numbers.hpp"
#include "engine/base/timing.hpp"
#include "engine/change/world_save.hpp"
#include "engine/menu/game_menu.hpp"
#include "engine/menu/hud.hpp"
#include "engine/menu/settings.hpp"
#include "engine/platform/actions.hpp"
#include "engine/tools/play/frame_heap.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/tools/play/options.hpp"
#include "engine/tools/play/recorded.hpp"
#include "engine/tools/play/row_pictures.hpp"
#include "engine/tools/play/session.hpp"
#include "engine/tools/play/test_run.hpp"
#include "engine/view/land_borders.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

class CityGame final : public engine::Game {
public:
    // `source`: where the land comes from. Errands read from it, so it must outlive them; `options` must outlive the game.
    // `since_start` began with the program.
    CityGame(engine::Host& host, engine::WorldSource& source, const Options& options, const engine::Stopwatch& since_start);

    void frame(engine::Actions& actions, const engine::Frame& frame) override;
    bool ready() const override { return !menu_.is_open() && session_->ready(); }
    void step(const engine::Actions& actions) override;
    void draw(engine::Picture& picture, double share) override;
    bool close() override;

private:
    bool enter(const std::string& name);  // false, and a world without a save, if the one that was wanted cannot be used
    void start_playing(const std::string& name);
    bool save_world();  // true if it may be left now
    void follow_settings();  // makes everything follow the settings, after a change and at the start
    void follow_bindings();  // the same for the keys
    std::string keys_of(engine::Control control, bool all) const;  // as the player reads them; not all: the first of keyboard and mouse
    void save_settings_now();
    void press_keys(const engine::Actions& actions);  // those that work in the menu too
    void use_menu(engine::Actions& actions);  // takes out of the actions what is not meant for the game
    void note_loading();
    void note_start(const engine::Frame& frame);  // says when the land is there
    void leave(int code, engine::Leave when);
    void answer(const engine::MenuWish& wish);
    void draw_hud(engine::Picture& picture);

    engine::Host& host_;
    engine::WorldSource& source_;
    const Options& options_;
    engine::Stopwatch since_start_;
    TestRun test_run_;
    std::filesystem::path settings_file_;
    engine::Settings kept_, settings_;  // the second with what the command line says instead
    bool teaches_;                      // shows the keys that were never used
    engine::LoadRules rules_;
    std::filesystem::path worlds_folder_;
    engine::SavedWorlds saved_;
    std::vector<std::string> worlds_;  // the one played last comes first
    std::optional<ThrownAway> thrown_away_;  // with --record, the world that is written down
    std::optional<Session> session_;
    const SaveInTrouble save_in_trouble_{session_};
    std::string trouble_;  // why a world could not be entered

    engine::GameMenu menu_;
    RowPictures pictures_;
    engine::Hud hud_;
    engine::Hints hints_{{}};
    engine::Messages messages_;
    engine::FreshPresses fresh_;
    engine::LandBorders borders_;
    bool shows_borders_ = false;
    engine::UnsavedWarning unsaved_;

    engine::Frame frame_;
    bool sees_land_ = false, saw_land_ = false, all_there_ = false;  // in the last picture; in any; all in full detail
    std::optional<double> land_since_, light_since_, sky_since_;  // milliseconds after the start: all of it there
    bool numbers_;
    double since_numbers_;
    engine::LiveNumbers live_;
    std::string number_lines_;
    FrameHeap heap_;
    FrameParts parts_;  // of the frame before, until the next begins
    double worked_before_ = 0;
    bool start_told_ = false;
    int start_frames_ = 0;
    double longest_at_start_ = 0, longest_on_card_ = 0;  // seconds
};

}  // namespace tools
