// One world being played, from the moment it is chosen. Another world gets another one of these.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/change/world_save.hpp"
#include "engine/creatures/creatures.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/hands/hands.hpp"
#include "engine/hands/played_game.hpp"
#include "engine/hands/player_state.hpp"
#include "engine/physics/walker.hpp"
#include "engine/platform/actions.hpp"
#include "engine/things/things.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/view/figures.hpp"
#include "engine/view/flight.hpp"
#include "engine/view/land_changes.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/land_light.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

class Session {
public:
    // Without a folder nothing is saved. Throws std::runtime_error if there is a save that cannot be used.
    Session(std::string name, const std::filesystem::path& folder, engine::WorldSource& source, engine::Painter& painter, engine::Errands& errands, engine::Jobs& jobs, const engine::LoadRules& rules, std::span<const double> from, bool through_walls, std::size_t creatures,
            const engine::PlayerState* begin = nullptr);  // begin: how the player starts, instead of as the save or `from` says

    // From now on every step is written down, and none is made until all land that it could need is there: then it does not matter
    // how quickly land loads. Only for a new world that is thrown away afterwards. Throws std::runtime_error if there is no save.
    void record(const std::filesystem::path& file, std::vector<engine::LandFile> land);
    // Makes the next step of a recording. False if its land is not there yet: then try again a little later.
    bool repeat(const engine::PlayedStep& step);
    std::uint64_t hash();  // of all that the next step depends on

    // Once for each picture, before the steps: saves now and then, loads the land, turns the head. While it is paused the land still
    // loads, but nobody moves.
    void frame(const engine::Actions& actions, double seconds, bool paused);
    bool ready() const { return !writer_ || knows_land(); }  // to be asked before each step
    void step(const engine::Actions& actions);
    void look_from(double share) { share_ = share; }  // the picture lies there between the last two steps

    // Everything to the disk, now. Returns what went wrong, or nothing.
    std::string save();
    // What the player should be told, each thing once.
    std::vector<std::string> take_problems();
    bool is_saved() const { return save_ != nullptr && !thrown_away_; }  // the world is there again next time

    // The names; empty where nothing lies. They are looked up only when something else lies there: a number never gets another name.
    const std::array<std::string, engine::kRow>& row();
    std::size_t chosen() const { return hands_.slot; }
    std::optional<engine::BoxEdges> looked_at() const;
    // The player's body, what it touches, and what the hands would take.
    void draw_body(engine::DebugLines& lines);
    std::string name_of_cell(engine::Int3 cell);

    // The creatures in view, for the picture that comes now. `throwing`: all of them near by, for their shadows.
    void show_creatures(const engine::Camera& camera, std::vector<engine::DrawItem>& items, std::vector<engine::DrawItem>& throwing);
    std::size_t creatures() const { return creatures_.size(); }
    StepTimes& creature_steps() { return creature_steps_; }

    const std::string& name() const { return name_; }
    engine::WorldLoader& loader() { return loader_; }
    bool all_there() const { return loader_.state().all_there() && light_.settled(); }  // the picture will not get better than this
    engine::Place eye() const { return through_walls_ ? flight_.eye : player_.eye(share_).at; }
    engine::Place feet() const { return engine::place_of(player_.walker().body.at); }
    engine::Gaze gaze() const;

private:
    static constexpr std::string_view kPlayer = "player";
    static constexpr double kArm = 6;  // metres: nothing is built further away
    static constexpr int kNewInAStep = 8;
    static constexpr double kLongestWait = 30;  // seconds by the clock that a recording waits for land

    void after_step(const engine::Wishes& now);  // hands, land and creatures, once the player has moved
    bool knows_land() const;  // all that a step could need
    void end_recording(const std::string& why);
    void keep_player();
    void save_now_and_then(double seconds);

    std::string name_;
    // In this order: loading reads from the save, so the loader has to go first.
    std::unique_ptr<engine::WorldSave> save_;
    engine::Errands& errands_;
    engine::Jobs& jobs_;
    engine::WorldLoader loader_;
    engine::LandLight light_;
    engine::LoadedLand land_;
    engine::LandChanges changes_;
    engine::Painter& painter_;
    engine::Things things_;  // all that lives here
    engine::Creatures creatures_;
    std::size_t wanted_creatures_;
    std::vector<engine::Body> near_;
    std::optional<engine::Figures> figures_;
    StepTimes creature_steps_;
    bool through_walls_, flying_ = false;
    double share_ = 0;
    engine::Flight flight_;  // the eye of someone who goes through walls
    engine::Player player_;
    engine::Hands hands_;
    std::array<engine::CellId, engine::kRow> named_ = engine::Hands::empty_row();  // what names_ was made for
    std::array<std::string, engine::kRow> names_;
    engine::Deed deed_;
    engine::PlayerState start_;
    std::unique_ptr<engine::GameWriter> writer_;
    bool thrown_away_ = false;
    engine::Stopwatch since_step_;  // how long the next recorded step has waited for its land
    std::vector<std::string> problems_;
    std::vector<engine::Span3> touched_;
    double since_kept_ = 0;
    std::size_t misfits_ = 0, told_misfits_ = 0, seen_regions_ = 0, told_ = 0;  // told_: problems of the loader
};

// When something goes wrong in the middle of the game, such as a lost graphics card, the world is all right and can still be saved.
// What went wrong goes on its way, whatever comes of the saving.
class SaveInTrouble {
public:
    explicit SaveInTrouble(std::optional<Session>& session) : session_(session) {}
    SaveInTrouble(const SaveInTrouble&) = delete;
    SaveInTrouble& operator=(const SaveInTrouble&) = delete;
    ~SaveInTrouble();

private:
    std::optional<Session>& session_;
    int before_ = std::uncaught_exceptions();
};

}  // namespace tools
