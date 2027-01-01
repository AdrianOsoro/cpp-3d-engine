#include "engine/app/loop.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <print>
#include <stdexcept>
#include <utility>

#include "engine/app/explain.hpp"
#include "engine/base/files.hpp"
#include "engine/base/log.hpp"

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

Recordable& recordable(Game& game) {
    if (auto* const out = dynamic_cast<Recordable*>(&game)) {
        return *out;
    }
    throw std::runtime_error("this game cannot be written down or played again: it is no engine::Recordable");
}

}  // namespace

Loop::Loop(Stage& stage, Clock& clock, Jobs& jobs, Errands& errands, const LoopRules& rules)
    : stage_(stage), clock_(clock), jobs_(jobs), errands_(errands), rules_(rules), steps_(rules.step) { mixer_.somebody_listens(!rules.sound.empty()); }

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
    if (!rules_.record.empty()) {
        recorded_ = &recordable(*game);
        begin_recording();
    }
    try {
        while (!leaves_) {
            wait_for_limit();
            make_frame(*game);
        }
    } catch (...) {
        recorder_.reset();  // with the step that threw
        throw;
    }
    recorder_.reset();
    hand_out_pictures();
    write_sound();
    if (steps_.dropped() > steps_.step()) {  // less is only what rounding leaves
        log_warning("steps", "the world is {:.1f} s behind its time: some frames had more steps to make up for than are made at once", steps_.dropped());
    }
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
    since_picture_ += frame.seconds;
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
    let_sound_pass(frame.seconds);
}

void Loop::let_sound_pass(double seconds) {
    mixer_.tick();
    if (rules_.sound.empty()) {
        return;
    }
    constexpr std::size_t kPiece = 256;
    std::array<float, 2 * kPiece> piece;
    for (still_to_hear_ += seconds * kSoundRate; still_to_hear_ >= static_cast<double>(kPiece); still_to_hear_ -= static_cast<double>(kPiece)) {
        mixer_.fill(piece);
        for (std::size_t i = 0; i < kPiece; ++i) {
            heard_.left.push_back(piece[2 * i]), heard_.right.push_back(piece[2 * i + 1]);
        }
    }
}

void Loop::write_sound() const {
    if (!heard_.left.empty()) {
        write_file(rules_.sound, wav_from_sound(heard_));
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

void Loop::go_at(double pace) {
    constexpr double kFastest = 8;
    if (!(pace > 0 && pace <= kFastest)) {  // so that no number at all is refused too
        throw std::invalid_argument(std::format("the world's time cannot go at {}, only above 0 and up to {}", pace, kFastest));
    }
    world_pace_ = pace;
}

void Loop::make_steps(Game& game, const Actions& actions, double seconds) {
    if (!game.ready()) {
        waiting_ = {};
        return;
    }
    add_presses(waiting_, actions);
    for (int left = steps_.add(seconds * (rules_.step_each_picture ? 1 : world_pace_)); left > 0 && game.ready() && leaves_ != Leave::now; --left) {
        Actions now = std::exchange(waiting_, {});
        now.forward = actions.forward;
        now.right = actions.right;
        now.held = actions.held;
        for (std::size_t i = 0; i < kMostControls; ++i) {
            now.held[i] = now.held[i] || now.pressed[i];  // a button that went down and up in between is down for one step
        }
        make_step(game, now);
    }
}

void Loop::make_step(Game& game, const Actions& actions) {
    if (began_anew_ && recorded_ != nullptr) {
        record([&] { begin_recording(); });
    }
    record([&] { recorder_->before_step(actions); });
    game.step(actions);
    ++steps_taken_;
    record([&] { recorder_->after_step(); });
}

// The first goes into the file that was asked for, walk.game, and the next into walk_2.game.
void Loop::begin_recording() {
    recorder_.reset();
    began_anew_ = false;
    std::filesystem::path path = rules_.record;
    if (++recordings_ > 1) {
        path.replace_filename(std::format("{}_{}{}", path.stem().string(), recordings_, path.extension().string()));
    }
    recorder_ = std::make_unique<GameRecorder>(path, RecordRules{rules_.title, rules_.actions, rules_.step}, *recorded_);
}

// A full disk, say, is no reason to end the game.
void Loop::record(const std::function<void()>& deed) {
    if (!recorder_) {
        return;
    }
    try {
        deed();
    } catch (const std::exception& error) {
        log_warning("recording", "it has ended: {}", error.what());
        recorder_.reset();
    }
}

int Loop::replay(const Start& start, const std::filesystem::path& file) {
    const RecordedGame recorded = read_recorded_game(file, {rules_.title, rules_.actions, rules_.step});
    const std::vector<Bytes>& seconds = recorded.recording.pieces;
    if (const std::string& problem = recorded.recording.problem; !problem.empty()) {
        std::println("{}: {}. What is before that is played", file.string(), problem);
    }
    const std::unique_ptr<Game> game = start(*this);
    Recordable& again = recordable(*game);
    ByteReader beginning(recorded.start);
    again.begin_as(beginning);
    const double began = clock_.now();
    std::size_t steps = 0, compared = 0;
    for (const Bytes& second : seconds) {
        ByteReader in(second);
        const auto many = in.number<std::uint32_t>();
        for (std::uint32_t i = 0; i < many; ++i) {
            wait_until_ready(*game);
            const Actions actions = read_actions(in);
            again.read_step(in);
            game->step(actions);
            ++steps;
        }
        if (many == kStepsOfASecond) {
            if (in.number<std::uint64_t>() != again.fingerprint()) {
                std::println("differs: it began within the last {} steps before step {}", kStepsOfASecond, steps);
                return 1;
            }
            ++compared;
        }
        if (in.left() != 0) {
            throw std::runtime_error(std::format("{}: this version of the game reads its steps in another way than it was written", file.string()));
        }
    }
    std::println("the same after each of {} seconds, {} steps in all, played in {:.1f} s", compared, steps, clock_.now() - began);
    return 0;
}

// Frames without a key, one before each step at least, since that is where games load.
void Loop::wait_until_ready(Game& game) {
    for (const double since = clock_.now();; clock_.wait(0.001)) {
        Actions none;
        game.frame(none, {.seconds = rules_.step, .passed = rules_.step});
        if (game.ready()) {
            return;
        }
        if (clock_.now() - since > kLongestWait) {
            throw std::runtime_error(std::format("the game has not been ready for its next step for {} seconds", kLongestWait));
        }
    }
}

void Loop::draw(Game& game) {
    picture_.clear();
    picture_.cut = std::exchange(cut_, false);
    picture_.passed = std::exchange(since_picture_, 0);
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
