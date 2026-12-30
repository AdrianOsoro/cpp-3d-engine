// The main loop of every game: when a frame begins, how many steps the world makes in it, and in which order the game's functions
// are called. It knows neither SDL nor a graphics card nor a clock, only what stands for them, so a test can play a year in a second.
#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/app/record.hpp"
#include "engine/base/fixed_steps.hpp"
#include "engine/base/frame_pace.hpp"
#include "engine/base/profiler.hpp"
#include "engine/view/auto_share.hpp"

namespace engine {

// Shows whole pictures: a graphics card with its window (run.cpp), or a test.
class Stage {
public:
    virtual ~Stage() = default;
    virtual Painter& painter() = 0;
    virtual Window& window() = 0;
    // Before the game fills in a picture: how fine its shadows should be, and what `casters` should know of that.
    virtual void prepare(ShadowQuality, Casters&) {}
    // Draws it with this share of the pixels each way, and puts it on the screen.
    virtual void show(const Picture& picture, double share, Enlarge enlarge) = 0;
    virtual PictureNumbers numbers() const = 0;
    virtual Panel* panel() { return nullptr; }
    virtual void read(const Host::Take& take) = 0;  // the picture shown last
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual double now() = 0;             // seconds, never back
    virtual void wait(double seconds) = 0;
    virtual bool slept() = 0;             // the computer, since the last call
};

struct LoopRules {
    double step = 1.0 / 60;          // seconds that the world moves on by
    bool step_each_picture = false;  // for tests: every frame is exactly one step, whatever the clock says
    std::string title{};             // of the game, and its actions: only for recordings
    ActionTable actions{};
    std::filesystem::path record{};  // write the game down in this file, see Recordable. Empty: do not
    std::filesystem::path sound{};   // for tests: writes all that was to be heard in this WAV file, instead of the loudspeakers
    std::filesystem::path traces{};  // a folder for what all threads did in a frame that was too slow, or on the key for it. Empty: none
};

class Loop final : public Host {
public:
    // All of these must outlive the loop.
    Loop(Stage& stage, Clock& clock, Jobs& jobs, Errands& errands, const LoopRules& rules = {});

    // Plays one game from its start to its end, and returns what the program should return. The game ends before this returns, also
    // when something throws: the error goes on to the caller, who has to catch it.
    int run(const Start& start);
    // Plays a recording again as fast as it goes, and says on the terminal how it went. Returns 0 if every whole second ends as it did
    // then, or else 1. The file says how many steps there are, whatever the game says about leaving. What a step throws goes on to the
    // caller, as in run().
    int replay(const Start& start, const std::filesystem::path& file);

    Painter& painter() override { return stage_.painter(); }
    Window& window() override { return stage_.window(); }
    Jobs& jobs() override { return jobs_; }
    Errands& errands() override { return errands_; }
    Mixer& mixer() override { return mixer_; }  // nobody listens to it until the caller says so
    FrameTimes times() const override { return timer_.times(); }
    std::size_t recent_frames(std::span<float> seconds) const override { return timer_.recent(seconds); }
    PictureNumbers numbers() const override { return stage_.numbers(); }
    Panel* panel() override { return stage_.panel(); }
    double share() const override { return share_; }
    bool follow(const ScreenRules& rules) override;
    void halt() override { halted_ = true; }
    void go_at(double pace) override;
    void take_picture(Take take) override { takes_.push_back(std::move(take)); }
    void began_anew() override { began_anew_ = cut_ = true; }
    void leave(int code, Leave when) override;

private:
    static constexpr double kLongestWait = 60;  // seconds for one step of a recording
    static constexpr double kGoal = 1.0 / 60;  // seconds a frame may take before fewer pixels are drawn

    void wait_for_limit();
    void make_frame(Game& game);
    Frame begin_frame();
    void explain_if_slow(const Frame& frame, const Actions& actions);
    void hand_out_pictures();
    void choose_share(const Frame& frame);
    void make_steps(Game& game, const Actions& actions, double seconds);
    void make_step(Game& game, const Actions& actions);
    void begin_recording();
    void wait_until_ready(Game& game);
    void record(const std::function<void()>& deed);
    void draw(Game& game);
    void let_sound_pass(double seconds);
    void write_sound() const;

    Stage& stage_;
    Clock& clock_;
    Jobs& jobs_;
    Errands& errands_;
    LoopRules rules_;
    Mixer mixer_;
    Sound heard_;             // for LoopRules::sound
    double still_to_hear_ = 0;  // numbers
    ScreenRules screen_;
    FramePace pace_;
    FixedSteps steps_;
    double world_pace_ = 1;  // see go_at()
    std::uint64_t steps_taken_ = 0;
    FrameTimer timer_;
    profiler::SlowFrames slow_frames_;
    AutoShare chooser_{kGoal};
    double share_ = 1, painting_ = 0, waited_ = 0;  // waited_: for the player's limit, before this frame
    bool halted_ = false;  // since the last frame began, by the game or because the window was hidden
    bool shown_ = false;   // some desktops call a window covered until it has shown something
    const Recordable* recorded_ = nullptr;  // the game, if it is written down
    std::unique_ptr<GameRecorder> recorder_;
    int recordings_ = 0;
    double since_picture_ = 0;  // seconds
    bool began_anew_ = false;
    bool cut_ = false;  // the next picture has nothing to do with the last
    Actions waiting_;      // what was pressed in frames too short for a step
    Picture picture_;
    std::vector<Take> takes_;
    std::optional<Leave> leaves_;
    int code_ = 0;
};

}  // namespace engine
