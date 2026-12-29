// A small game of its own is written down in the real main loop and played again, without a window: the same game ends every second
// alike, and any other is noticed or refused. The lab does the same with its scenes in lab_keys_test.cpp.
#include "engine/app/record.hpp"

#include <unistd.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <random>
#include <stdexcept>
#include <string>

#include "engine/tests/check.hpp"
#include "engine/tests/fake_stage.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

enum class Act : std::uint8_t { jump, brake, count };
constexpr std::array kRows{row(Act::jump, "jump", "Jump", {"key Space"}), row(Act::brake, "brake", "Brake", {"key B"})};
constexpr ActionTable kKeys(kRows, Act::count);
constexpr std::array kOtherKeyRows{row(Act::jump, "jump", "Hop", {"key J"}), row(Act::brake, "brake", "Brake", {"key N"})};
constexpr ActionTable kOtherKeys(kOtherKeyRows, Act::count);
enum class Other : std::uint8_t { brake, jump, count };
constexpr std::array kOtherRows{row(Other::brake, "brake", "Brake", {"key B"}), row(Other::jump, "jump", "Jump", {"key Space"})};
constexpr ActionTable kOther(kOtherRows, Other::count);

// The release build and the debug build both have to come to this state.
constexpr std::uint64_t kLastState = 0x7eccc200830c8943;

struct Slopes {  // what may be different from game to game
    double start = 0;
    int steps = 200, anew_at = 0, throws_at = 0, nudge_at = 0;
    bool other_reader = false;
    Leave leave = Leave::now;
};

// Someone slides about, faster or slower, where they look. The looking is done in frame(), as in every game.
class Sliding final : public Game, public Recordable {
public:
    Sliding(Host& host, const Slopes& slopes, std::uint64_t* last) : host_(host), slopes_(slopes), last_(last), x_(slopes.start) {}
    ~Sliding() override { *last_ = fingerprint(); }

    void frame(Actions& actions, const Frame&) override {
        look_ += actions.turn_right;
        ++frames_;
        if (slopes_.anew_at != 0 && steps_ >= slopes_.anew_at) {
            slopes_.anew_at = 0;
            x_ = 1000;
            speed_ = 0;
            host_.began_anew();
        }
    }
    bool ready() const override { return frames_ % 7 != 0; }  // as if it had to load now and then
    void step(const Actions& actions) override {
        ++steps_;
        if (steps_ == slopes_.throws_at) {
            throw std::runtime_error("fell off");
        }
        speed_ = actions.is_held(Act::brake) ? speed_ / 2 : speed_ + actions.forward * look_ / 60;
        x_ += speed_ / 60 + (actions.was_pressed(Act::jump) ? 1 : 0) + actions.slot + actions.scroll * 0.25 + (steps_ == slopes_.nudge_at ? 1e-9 : 0);
        if (steps_ == slopes_.steps) {
            host_.leave(0, slopes_.leave);
        }
    }
    void draw(Picture&, double) override {}

    void write_start(ByteWriter& out) const override {
        out.number(std::bit_cast<std::uint64_t>(x_));
        out.number(std::bit_cast<std::uint64_t>(speed_));
    }
    void begin_as(ByteReader& in) override {
        x_ = std::bit_cast<double>(in.number<std::uint64_t>());
        speed_ = std::bit_cast<double>(in.number<std::uint64_t>());
    }
    void write_step(ByteWriter& out) const override { out.number(std::bit_cast<std::uint64_t>(look_)); }
    void read_step(ByteReader& in) override {
        look_ = std::bit_cast<double>(in.number<std::uint64_t>());
        if (slopes_.other_reader) {
            in.number<std::uint8_t>();
        }
    }
    std::uint64_t fingerprint() const override {
        ByteWriter all;
        write_start(all);
        return checksum(all.view());
    }

private:
    Host& host_;
    Slopes slopes_;
    std::uint64_t* last_;
    double x_, speed_ = 0, look_ = 1;
    int steps_ = 0, frames_ = 0;
};

class Forgetful final : public Game {  // no Recordable
public:
    explicit Forgetful(Host& host) { host.leave(); }
    void step(const Actions&) override {}
    void draw(Picture&, double) override {}
};

const fs::path kFolder = fs::temp_directory_path() / ("record_test_" + std::to_string(getpid()));
const fs::path kFile = kFolder / "slide.game";

struct Machine {
    FakeStage stage;
    FakeClock clock;
    Jobs jobs{1};
    Errands errands{0};
};

LoopRules rules(const fs::path& record = {}, const ActionTable& keys = kKeys, std::string title = "Slide") { return {.title = std::move(title), .actions = keys, .record = record}; }

// Plays at random, with frames of any length. Returns the last state.
std::uint64_t write_down(const Slopes& slopes, const fs::path& file = kFile) {
    Machine m;
    std::mt19937 dice(3);
    const auto part = [&](int low, int high) { return static_cast<float>(low + static_cast<int>(dice() % static_cast<unsigned>(high - low + 1))) / 8; };
    m.stage.on_show = [&] {
        Actions& next = m.stage.opened.next;
        next.forward = part(-8, 8);
        next.turn_right = part(-2, 2);
        if (dice() % 9 == 0) {
            next.press(Act::jump);
        }
        if (dice() % 5 == 0) {
            next.hold(Act::brake);
        }
        next.slot = dice() % 20 == 0 ? static_cast<int>(dice() % 3) : -1;
        next.scroll = dice() % 20 == 0 ? -1 : 0;
        m.clock.frame = part(0, 4) / 10;
    };
    std::uint64_t last = 0;
    Loop loop(m.stage, m.clock, m.jobs, m.errands, rules(file));
    const auto play = [&] { return loop.run([&](Host& host) { return std::make_unique<Sliding>(host, slopes, &last); }); };
    if (slopes.throws_at != 0) {
        CHECK(throws<std::runtime_error>(play));
    } else {
        CHECK(play() == 0);
    }
    return last;
}

// What replay() returns, and the last state.
struct Again {
    int code = 0;
    std::uint64_t last = 0;
};
Again play_again(const Slopes& slopes, const LoopRules& how = rules(), const fs::path& file = kFile) {
    Machine m;
    Again out;
    Loop loop(m.stage, m.clock, m.jobs, m.errands, how);
    out.code = loop.replay([&](Host& host) { return std::make_unique<Sliding>(host, slopes, &out.last); }, file);
    CHECK(m.stage.pictures == 0);
    return out;
}

std::string sentence_of(const std::function<void()>& deed) {
    try {
        deed();
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return {};
}

void test_same() {
    const std::uint64_t last = write_down({.start = 5});
    // 200 steps are three seconds and a part of one. All are played, and the game begins where that one began, not where this one would.
    const Again again = play_again({.start = 77, .steps = 0});
    CHECK(again.code == 0 && again.last == last);
    CHECK(read_recorded_game(kFile, {.title = "Slide", .actions = kKeys}).recording.pieces.size() == 4);
    std::println("the last state is {:#x}", last);
    CHECK(last == kLastState);
    // Whoever has other keys and other words for the same actions can play it.
    CHECK(play_again({.steps = 0}, rules({}, kOtherKeys)).last == last);
}

// Whoever leaves after the picture still makes the other steps of that frame. They are written down, so they are played.
void test_leaving() {
    const fs::path file = kFolder / "leaving.game";
    const Slopes slopes{.leave = Leave::after_picture};
    const std::uint64_t last = write_down(slopes, file);
    CHECK(last != write_down({}));
    const Again again = play_again(slopes, rules(), file);
    CHECK(again.code == 0 && again.last == last);
}

void test_noticed() {
    CHECK(play_again({.steps = 0, .nudge_at = 70}).code == 1);   // a thousand-millionth of a metre
    CHECK(play_again({.steps = 0, .nudge_at = 190}).code == 0);  // after the last whole second there is nothing to compare
    CHECK(sentence_of([] { play_again({.other_reader = true}); }).contains("cut short"));
}

void test_refused() {
    CHECK(sentence_of([] { play_again({}, rules({}, kOther)); }).contains("had other actions"));
    CHECK(sentence_of([] { play_again({}, rules({}, ActionTable{})); }).contains("had other actions"));
    CHECK(sentence_of([] { play_again({}, rules({}, kKeys, "Fly")); }).contains("is a recording of \"Slide\", not of \"Fly\""));
    LoopRules slow = rules();
    slow.step = 1.0 / 30;
    CHECK(sentence_of([&] { play_again({}, slow); }).contains("another length"));
    RecordingWriter(kFolder / "strange.game", Bytes{3, 0, 0, 0, 1, 2, 3});
    CHECK(sentence_of([] { play_again({}, rules(), kFolder / "strange.game"); }).contains("strange.game"));
    for (const fs::path& record : {kFile, fs::path()}) {
        Machine m;
        Loop loop(m.stage, m.clock, m.jobs, m.errands, rules(record));
        const Start start = [](Host& host) { return std::make_unique<Forgetful>(host); };
        CHECK(sentence_of([&] { record.empty() ? loop.replay(start, kFile) : loop.run(start); }).contains("Recordable"));
    }
    // Where nothing can be written the player is told at once, not after an hour.
    CHECK(sentence_of([] { write_down({}, kFolder / "no_folder/slide.game"); }).contains("cannot write"));
}

void test_anew() {
    const fs::path second = kFolder / "slide_2.game";
    const std::uint64_t last = write_down({.anew_at = 100});
    CHECK(play_again({.steps = 0}).code == 0);
    CHECK(play_again({.steps = 0}, rules(), second).last == last);
    CHECK(read_recorded_game(second, {.title = "Slide", .actions = kKeys}).recording.pieces.size() == 2 && !fs::exists(kFolder / "slide_3.game"));
}

void test_crash() {
    write_down({.throws_at = 77});
    CHECK(play_again({.steps = 0}).code == 0);  // 77 steps are there, also the one that threw
    CHECK(sentence_of([] { play_again({.steps = 0, .throws_at = 77}); }) == "fell off");
    CHECK(play_again({.steps = 0, .throws_at = 78}).code == 0);
}

}  // namespace

int main() {
    fs::create_directories(kFolder);
    test_same();
    test_leaving();
    test_noticed();
    test_refused();
    test_anew();
    test_crash();
    fs::remove_all(kFolder);
    std::println("a game of any kind, written down and played again: all good");
}
