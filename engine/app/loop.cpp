#include "engine/app/loop.hpp"

#include <algorithm>
#include <utility>

#include "engine/app/explain.hpp"

namespace engine {

namespace {

// Adds what was pressed, but not what is held: that is always as it is now.
void add_presses(Actions& to, const Actions& from) {
    for (std::size_t i = 0; i < kMostControls; ++i) {
        to.pressed[i] = to.pressed[i] || from.pressed[i];
    }
    to.turn_right += from.turn_right;
    to.turn_up += from.turn_up;
    to.slot = from.slot >= 0 ? from.slot : to.slot;
    to.scroll += from.scroll;
}

}  // namespace

Loop::Loop(Stage& stage, Clock& clock, Jobs& jobs, Errands& errands, const LoopRules& rules)
    : stage_(stage), clock_(clock), jobs_(jobs), errands_(errands), rules_(rules), steps_(rules.step) {}

bool Loop::follow(const ScreenRules& rules) {
    const bool beat_before = screen_.follow_beat;
    screen_ = rules;
    pace_.limit_to(rules.most_frames);
    share_ = rules.share > 0 ? rules.share : share_;
    if (window().fills_screen() != rules.full_screen) {
        window().fill_screen(rules.full_screen);
    }
    if (rules.follow_beat != beat_before && !window().follow_beat(rules.follow_beat)) {
        screen_.follow_beat = beat_before;
        return false;
    }
    return true;
}

void Loop::leave(int code, Leave when) {
    code_ = code;
    if (leaves_ != Leave::now) {  // whoever wants to go at once has the last word
        leaves_ = when;
    }
}

int Loop::run(const Start& start) {
    const std::unique_ptr<Game> game = start(*this);
    while (!leaves_) {
        wait_for_limit();
        make_frame(*game);
    }
    hand_out_pictures();
    return code_;
}

// Before the keys are read, so that it makes no answer late.
void Loop::wait_for_limit() {
    waited_ = pace_.wait(clock_.now());
    if (waited_ > 0) {
        const Timed timed("wait for the player's limit");
        clock_.wait(waited_);
    }
}

void Loop::make_frame(Game& game) {
    const Timed timed("frame");
    const Frame frame = begin_frame();
    halted_ = !window().visible();  // reading waits then
    Actions actions = window().read_actions(frame.seconds);
    halted_ = halted_ || !window().visible();
    explain_if_slow(frame, actions);
    if (actions.wants_to_close && game.close()) {
        leave(code_, Leave::now);
        return;
    }
    game.frame(actions, frame);
    choose_share(frame);
    if (leaves_ != Leave::now) {
        make_steps(game, actions, frame.seconds);
    }
    // A press that made the game leave has done its work: this is the last picture.
    if (leaves_ != Leave::now && (window().visible() || !shown_)) {
        draw(game);
    }
}

Frame Loop::begin_frame() {
    const bool slept = clock_.slept(), halted = std::exchange(halted_, false);
    const FramePace::Frame frame = pace_.next(clock_.now(), halted || slept);
    if (!frame.halted) {
        timer_.add(frame.passed);
    }
    return {.seconds = rules_.step_each_picture ? rules_.step : frame.world, .passed = frame.passed, .halted = frame.halted, .painting = painting_};
}

void Loop::explain_if_slow(const Frame& frame, const Actions& actions) {
    const bool slow = slow_frames_.is_worth_a_file(frame.halted ? 0 : frame.passed - waited_, screen_.follow_beat ? window().beat() : 0);
    if (!rules_.traces.empty() && (slow || actions.was_pressed(Control::trace))) {
        explain(frame.passed, rules_.traces, errands_);
    }
}

void Loop::choose_share(const Frame& frame) {
    if (screen_.share > 0) {
        chooser_ = AutoShare(kGoal);
        share_ = screen_.share;
        return;
    }
    // No frame is shorter than the screen's beat, if it is followed, or than the player's limit allows.
    chooser_.set_goal(std::max({kGoal, screen_.follow_beat ? window().beat() : 0, screen_.most_frames > 0 ? 1 / screen_.most_frames : 0}));
    share_ = frame.halted ? chooser_.share() : chooser_.next(frame.passed);  // a halt is no fault of the graphics card
}

void Loop::make_steps(Game& game, const Actions& actions, double seconds) {
    if (!game.ready()) {
        waiting_ = {};
        return;
    }
    add_presses(waiting_, actions);
    for (int left = steps_.add(seconds); left > 0 && game.ready() && leaves_ != Leave::now; --left) {
        Actions now = std::exchange(waiting_, {});
        now.forward = actions.forward;
        now.right = actions.right;
        now.held = actions.held;
        for (std::size_t i = 0; i < kMostControls; ++i) {
            now.held[i] = now.held[i] || now.pressed[i];  // a button that went down and up in between is down for one step
        }
        game.step(now);
        ++steps_taken_;
    }
}

void Loop::draw(Game& game) {
    picture_.clear();
    picture_.width = window().width();
    picture_.height = window().height();
    picture_.seconds = std::max(0.0, static_cast<double>(steps_taken_) - 1 + steps_.share()) * rules_.step;
    stage_.prepare(screen_.shadows, picture_.casters);
    game.draw(picture_, steps_.share());
    const double before = clock_.now();
    stage_.show(picture_, share_, screen_.enlarge);
    painting_ = (clock_.now() - before) * 1000;
    shown_ = true;
    hand_out_pictures();
}

void Loop::hand_out_pictures() {
    if (shown_) {
        for (const Take& take : takes_) {
            stage_.read(take);
        }
    }
    takes_.clear();
}

}  // namespace engine
