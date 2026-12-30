// What a game is to the engine: a few functions that the main loop calls. The game's constructor is its start; it gets a Host,
// which lends it what the engine has opened. Everything that a picture needs goes into a Picture, and the engine draws it.
//
//   class Mine : public engine::Game { ... };
//   int main() {
//       return engine::run({.title = "Mine", .actions = kKeys}, [](engine::Host& host) { return std::make_unique<Mine>(host); });
//   }
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/base/errands.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/draw/flat.hpp"
#include "engine/platform/action_table.hpp"
#include "engine/platform/knobs.hpp"
#include "engine/platform/screen.hpp"
#include "engine/sound/mixer.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/puff.hpp"
#include "engine/view/sun_view.hpp"
#include "engine/view/water.hpp"

namespace engine {

struct Frame {
    double seconds = 0;    // how far the world moves on, see FramePace
    double passed = 0;     // since the last frame, as they were
    bool halted = false;   // everything stood still for a reason of its own, which says nothing about how fast the computer is
    double painting = 0;   // milliseconds that drawing the last picture took
};

// What may throw a shadow of the sun: everything round the eye, seen or not, for a tower behind the player darkens the street before
// them. The land's lists stay from picture to picture, unlike the rest of a Picture, for they seldom change: fill them anew when they do.
struct Casters {
    bool wanted = false;          // says the engine. If not, they are not looked at
    std::vector<DrawItem> items;  // in the same detail in which they are drawn
    // The same land, but what lies wholly within `coarse_within` metres (which the engine says too) may have less detail. It serves for
    // shadows further away, and saves the card most of the work. Left empty, `items` serve for that as well.
    std::vector<DrawItem> coarser;
    double coarse_within = 0;
    std::vector<DrawItem> moving;  // people, loose boxes: whatever is in another place in each picture. Empty when draw() gets it
};

// What is to be seen. It is empty when draw() gets it, but keeps its memory from picture to picture.
struct Picture {
    int width = 0, height = 0;  // pixels of the window. `flat` counts in these
    Camera camera;
    std::vector<DrawItem> items;      // nearest first
    std::optional<BoxEdges> edges;
    Flat flat;
    DebugLines lines;
    Casters casters;
    std::vector<WaterSurface> waters;  // those that are no cells
    std::vector<Lamp> lamps;           // that light what is near them
    std::vector<Puff> puffs;           // of smoke, fire and dust, in any order
    // How old the world is: so long do its waves run. The engine puts in what the steps so far have taken; a game that keeps the age of
    // its world, or is played again from a record, may say another.
    double seconds = 0;
    double passed = 0;  // seconds since the last picture, for whoever looks on: also while the world stands still
    bool cut = false;  // nothing goes on from the last picture, as in a film: another place, another level. After began_anew() it is set already

    void clear() {
        cut = false;
        items.clear();
        edges.reset();
        flat.clear();
        lines.clear();
        casters.moving.clear();
        waters.clear();
        lamps.clear();
        puffs.clear();
    }
};

struct ScreenRules {
    double share = 1;         // of the pixels each way, 0.5 to 1; 0: as many as the computer can do in time
    Enlarge enlarge = Enlarge::fsr1;
    ShadowQuality shadows = ShadowQuality::normal;  // only for a game whose AppRules want any
    bool full_screen = false;
    bool follow_beat = true;  // see Window::follow_beat
    double most_frames = 0;   // a second; 0 is no limit
};

enum class Leave : bool {
    after_picture,  // the picture of this frame is still drawn
    now,
};

class Host {
public:
    virtual ~Host() = default;
    virtual Painter& painter() = 0;
    virtual Window& window() = 0;
    virtual Jobs& jobs() = 0;        // for the frame alone: never use them from an errand
    virtual Errands& errands() = 0;  // whoever sends one waits for it, or shares with it what it needs
    // All that is to be heard: tell it in draw() where the ears are, and in step() what begins. What was kept there is given back before the game ends.
    // Without loudspeakers, and in a replay, it plays nothing, so nothing in the world may depend on what it says.
    virtual Mixer& mixer() = 0;
    virtual FrameTimes times() const = 0;
    virtual PictureNumbers numbers() const = 0;
    virtual Panel* panel() { return nullptr; }  // only in a tool that asked for one, see AppRules::panel
    virtual std::size_t recent_frames(std::span<float> seconds) const = 0;  // the oldest first; returns how many there are
    virtual double share() const = 0;  // of the pixels each way, in the picture that comes next

    // False if this screen always waits for whole pictures; then only that stays as it was.
    virtual bool follow(const ScreenRules& rules) = 0;
    // Something takes long that has nothing to do with speed, such as opening a world: the next frame is not counted as a slow one.
    virtual void halt() = 0;
    // How fast the world's time goes: 0.1 is slow motion, 2 twice as fast. Every step stays as long as it was and only comes later or sooner,
    // so the world goes the very same way, and pictures between two steps keep slow motion smooth. Above 0 and up to 8, or
    // std::invalid_argument is thrown; for a world that stands still there is Game::ready().
    virtual void go_at(double pace) = 0;
    // Gets the picture of this frame once it is drawn, or the last one if the game leaves before that: three bytes a pixel from
    // the upper left. Waits for the card.
    using Take = std::function<void(int width, int height, std::span<const std::uint8_t> rgb)>;
    virtual void take_picture(Take take) = 0;
    // The game began anew by itself: another level, or the same from its start. A recording of it ends here and the next one begins.
    virtual void began_anew() = 0;
    virtual void leave(int code = 0, Leave when = Leave::after_picture) = 0;  // `code`: what the program returns
};

class Game {
public:
    virtual ~Game() = default;  // Runs after an exception too, so it can save. That must not throw: see quietly() in base/quietly.hpp

    // Once for each picture, before the steps: turning the head, menus, loading, saving. What it takes out of `actions` never
    // reaches a step.
    virtual void frame([[maybe_unused]] Actions& actions, [[maybe_unused]] const Frame& frame) {}
    // Asked before each step. While it is false the world stands still, and that time is not made up for: what the player does in
    // it reaches frame() but never a step. A press in a frame that is only too short for a step waits for the next one.
    virtual bool ready() const { return true; }
    // Moves the world on by AppRules::step. Each press is given to exactly one step.
    virtual void step(const Actions& actions) = 0;
    // `share`: where the picture lies, from the last step but one (0) to the last one (1).
    virtual void draw(Picture& picture, double share) = 0;
    // Someone closes the window. False: not yet, for example because the world could not be saved.
    virtual bool close() { return true; }
};

// What a game adds to be written down and played again (AppRules::record and replay): class Mine : public Game, public Recordable.
// The engine writes down what each step gets, and compares the fingerprints when the same steps are made again without a window.
//
// It works for a game whose steps depend on nothing but what is written here: not on the clock, frames, threads or the disk. Then the
// states are the same on this computer, in a debug build as well as in a release build. For another computer or another compiler
// nothing is promised: their sine, for one, may differ in its last digit.
class Recordable {
public:
    virtual ~Recordable() = default;
    // How the world is just before its first step, so that begin_as() can make it again. That throws std::runtime_error, with a
    // sentence for the player, if it cannot; it is called once, before the first frame.
    virtual void write_start(ByteWriter& out) const = 0;
    virtual void begin_as(ByteReader& in) = 0;
    // What a step depends on beside its actions because frame() did it, such as where the player looks. Called before each step.
    virtual void write_step([[maybe_unused]] ByteWriter& out) const {}
    virtual void read_step([[maybe_unused]] ByteReader& in) {}
    // One number for all that the next step depends on. What is missing in it can differ without anybody noticing.
    virtual std::uint64_t fingerprint() const = 0;
};

using Start = std::function<std::unique_ptr<Game>(Host& host)>;

}  // namespace engine
