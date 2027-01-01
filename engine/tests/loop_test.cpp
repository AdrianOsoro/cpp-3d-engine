// The main loop with a window, a screen and a clock that this test plays itself: how many steps the world makes, what becomes of
// a short press, when nothing is drawn, and in which order all ends, also after an exception.
#include "engine/app/loop.hpp"

#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <print>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/log.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/fake_stage.hpp"

using namespace engine;

namespace {

enum class Act : std::uint8_t { jump, count };

std::vector<std::string> told;  // what happened, in its order

struct Machine {
    ~Machine() { told.emplace_back("machine"); }
    FakeStage stage;
    FakeClock clock;
    Jobs jobs{1};
    Errands errands{0};
};

// Each test says what happens in it.
struct Played final : Game {
    std::function<void(Played&, Actions&, const Frame&)> on_frame = [](Played&, Actions&, const Frame&) {};
    std::function<void(Played&, const Actions&)> on_step = [](Played&, const Actions&) {};
    std::function<void(Played&, Picture&, double)> on_draw = [](Played&, Picture&, double) {};
    Host& host;
    bool is_ready = true, may_close = true;
    int frames = 0, steps = 0, jumps = 0, asked_to_close = 0;

    explicit Played(Host& lent) : host(lent) {}
    ~Played() override { told.emplace_back("game"); }
    void frame(Actions& actions, const Frame& frame) override {
        ++frames;
        on_frame(*this, actions, frame);
    }
    bool ready() const override { return is_ready; }
    void step(const Actions& actions) override {
        ++steps;
        jumps += actions.was_pressed(Act::jump);
        CHECK(!actions.was_pressed(Act::jump) || actions.is_held(Act::jump));
        on_step(*this, actions);
    }
    void draw(Picture& picture, double share) override {
        CHECK(share >= 0 && share <= 1 && picture.items.empty() && picture.flat.boxes().empty() && !picture.edges);
        on_draw(*this, picture, share);
    }
    bool close() override {
        ++asked_to_close;
        return may_close;
    }
};

struct Result {
    int code = 0, frames = 0, steps = 0, jumps = 0, asked_to_close = 0, pictures = 0;
    double waited = 0, average = 0;
};
// `set` gets the game before it begins; the machine may be changed by what it keeps.
Result play(Machine& machine, const std::function<void(Played&)>& set, const LoopRules& rules = {}) {
    Result out;
    Loop loop(machine.stage, machine.clock, machine.jobs, machine.errands, rules);
    out.code = loop.run([&](Host& host) {
        auto game = std::make_unique<Played>(host);
        set(*game);
        game->on_frame = [&out, then = game->on_frame](Played& self, Actions& actions, const Frame& frame) {
            then(self, actions, frame);
            out.frames = self.frames;
        };
        game->on_step = [&out, then = game->on_step](Played& self, const Actions& actions) {
            out.steps = self.steps;
            out.jumps = self.jumps;
            then(self, actions);
        };
        return game;
    });
    out.pictures = machine.stage.pictures;
    out.waited = machine.clock.waited;
    out.average = loop.times().average;
    return out;
}

// The world goes as far on a slow computer as on a quick one, and every press counts once.
void test_steps() {
    for (const double rate : {20.0, 30.0, 59.0, 60.0, 144.0, 1000.0}) {
        Machine machine;
        machine.clock.frame = 1 / rate;
        const int frames = static_cast<int>(rate * 10) + 1;  // the first one takes no time
        const Result out = play(machine, [&](Played& game) {
            game.on_frame = [&](Played& self, Actions& actions, const Frame&) {
                if (self.frames % 20 == 3) {
                    actions.pressed[index_of(control_of(Act::jump))] = true;  // down and up again within the frame
                }
                if (self.frames == frames) {
                    self.host.leave();
                }
            };
        });
        CHECK(out.frames == frames && out.pictures == frames && out.steps >= 598 && out.steps <= 601);
        CHECK(out.jumps == (frames + 16) / 20 || out.jumps == (frames + 16) / 20 - 1);  // the last may have come too late for a step
    }
    // Far too slow: no more than eight steps at once, and the rest of the time is let go.
    Machine machine;
    machine.clock.frame = 0.5;
    const Result out = play(machine, [](Played& game) {
        game.on_frame = [](Played& self, Actions&, const Frame& frame) {
            CHECK(frame.seconds <= FramePace::kLongestStep);
            if (self.frames == 11) {
                self.host.leave();
            }
        };
    });
    CHECK(out.steps >= 50 && out.steps <= 80);
}

// Waves run with the steps and not with the computer's clock: a world that waits, or is played again, has the same waves. In between two
// steps they are as far as everything else, and they never run backwards.
void test_age_of_the_world() {
    for (const double rate : {30.0, 60.0, 144.0}) {
        Machine machine;
        machine.clock.frame = 1 / rate;
        double before = 0;
        play(machine, [&](Played& game) {
            game.on_draw = [&](Played& self, Picture& picture, double share) {
                CHECK(picture.seconds >= before && picture.waters.empty());
                CHECK(self.steps == 0 ? picture.seconds == 0 : std::abs(picture.seconds - (self.steps - 1 + share) / 60) < 1e-9);
                before = picture.seconds;
                picture.seconds = 1e6;  // a game may say another, but only for this picture
                picture.waters.resize(3);
                if (self.steps > 100) {
                    self.host.leave(0, Leave::now);
                }
            };
        });
        CHECK(before > 1.5);
    }
}

// Slow motion and the opposite: the steps come later or sooner, and between them the pictures go on evenly.
void test_pace() {
    for (const double pace : {0.05, 0.25, 1.0, 3.0}) {
        Machine machine;
        double before = -1;
        const Result out = play(machine, [&](Played& game) {
            game.host.go_at(pace);
            game.on_draw = [&](Played& self, Picture& picture, double) {
                if (self.steps > 1 && before > 0) {
                    CHECK(std::abs(picture.seconds - before - pace / 60) < 1e-9);
                }
                before = self.steps > 1 ? picture.seconds : -1;
                if (self.frames == 1201) {
                    self.host.leave(0, Leave::now);
                }
            };
        });
        CHECK(std::abs(out.steps - 1200 * pace) <= 1);
    }
    Machine machine;
    play(machine, [](Played& game) {
        for (const double wrong : {0.0, -1.0, 9.0, std::numeric_limits<double>::quiet_NaN()}) {
            CHECK(throws<std::invalid_argument>([&] { game.host.go_at(wrong); }));
        }
        game.host.leave(0, Leave::now);
    });
}

// A world that cannot keep up with its own time loses some of it, and the log says so at the end: once, and only then.
void test_lost_time() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("engine_loop_test_" + std::to_string(getpid()));
    for (const auto& [pace, lost] : {std::pair{1.0, false}, {8.0, true}}) {  // eight times 0.05 s in each frame are 24 steps, and no more than eight are made
        std::filesystem::remove_all(folder);
        {
            const LogFile log(folder, "loop");
            Machine machine;
            machine.clock.frame = 0.05;
            play(machine, [pace](Played& game) {
                game.host.go_at(pace);
                game.on_frame = [](Played& self, Actions&, const Frame&) {
                    if (self.frames == 11) {  // the first takes no time
                        self.host.leave();
                    }
                };
            });
        }
        int warnings = 0;
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            std::ifstream file(entry.path());
            for (std::string line; std::getline(file, line);) {
                warnings += line.contains(" WARNING ") ? 1 : 0;
                CHECK(!line.contains(" WARNING ") || line.contains("2.7 s"));
            }
        }
        CHECK(warnings == (lost ? 1 : 0));
    }
    std::filesystem::remove_all(folder);
}

// In a test every picture is one step, however long it took to make.
void test_step_each_picture() {
    Machine machine;
    machine.clock.frame = 0.3;
    const Result out = play(machine, [](Played& game) {
        game.on_draw = [](Played& self, Picture&, double) {
            CHECK(self.steps == self.frames);
            if (self.steps == 1000) {
                self.host.leave(5, Leave::now);
            }
        };
    }, {.step_each_picture = true});
    CHECK(out.steps == 1000 && out.pictures == 1000 && out.code == 5);
}

// The world waits for something, and then goes on as if that time had not been: without a jump from before, and without all
// that the mouse has moved meanwhile in one turn of the head.
void test_standing_still() {
    Machine machine;
    float turned = 0;
    const Result out = play(machine, [&](Played& game) {
        game.is_ready = false;
        game.on_frame = [](Played& self, Actions& actions, const Frame&) {
            CHECK(self.steps == 0 || self.frames > 100);
            self.is_ready = self.frames >= 100;
            if (!self.is_ready) {
                actions.turn_right = 0.1F;
                actions.scroll = 1;
                actions.slot = 3;
                if (self.frames % 10 == 5) {
                    actions.press(Act::jump);
                }
            }
            if (self.frames == 110) {
                self.host.leave();
            }
        };
        game.on_step = [&](Played&, const Actions& actions) {
            turned += actions.turn_right;
            CHECK(actions.scroll == 0 && actions.slot < 0);
        };
    });
    CHECK(out.steps >= 10 && out.steps <= 11 && out.pictures == 110);  // nothing is made up for; the last may just not be due
    CHECK(out.jumps == 0 && turned == 0);

    // A press in a frame that is only too short for a step is another matter: it is kept.
    Machine quick;
    quick.clock.frame = 0.001;
    const Result pressed = play(quick, [](Played& game) {
        game.on_frame = [](Played& self, Actions& actions, const Frame&) {
            if (self.frames == 3) {
                actions.press(Act::jump);
            }
            if (self.frames == 40) {
                self.host.leave();
            }
        };
    });
    CHECK(pressed.jumps == 1);

    // It stops within a frame of many steps.
    Machine slow;
    slow.clock.frame = 0.1;
    const Result stopped = play(slow, [](Played& game) {
        game.on_step = [](Played& self, const Actions&) { self.is_ready = false; };
        game.on_frame = [](Played& self, Actions&, const Frame&) {
            if (self.frames == 20) {
                self.host.leave();
            }
        };
    });
    CHECK(stopped.steps == 1);
}

void test_hidden() {
    Machine machine;
    FakeWindow& window = machine.stage.opened;
    window.shows = false;
    const Result out = play(machine, [&](Played& game) {
        game.on_frame = [&](Played& self, Actions&, const Frame& frame) {
            window.shows = self.frames >= 20;
            if (self.frames > 1 && self.frames <= 20) {
                CHECK(frame.halted);
            }
            if (self.frames == 30) {
                CHECK(!frame.halted);
                self.host.leave();
            }
        };
    });
    CHECK(out.pictures == 1 + 11 && out.steps > 20);  // the first in any case, and the world goes on
}

void test_halts_and_limits() {
    Machine machine;
    std::vector<bool> halted;
    play(machine, [&](Played& game) {
        game.host.halt();  // the constructor opened something
        game.on_frame = [&](Played& self, Actions&, const Frame& frame) {
            halted.push_back(frame.halted);
            if (self.frames == 3) {
                self.host.halt();
            }
            machine.clock.nap = self.frames == 5;
            if (self.frames == 8) {
                self.host.leave();
            }
        };
    });
    CHECK((halted == std::vector<bool>{true, false, false, true, false, true, false, false}));

    Machine quick;
    quick.clock.frame = 0.001;
    const Result out = play(quick, [](Played& game) {
        game.host.follow({.share = 0.5, .most_frames = 50});
        game.on_frame = [](Played& self, Actions&, const Frame&) {
            CHECK(self.host.share() == 0.5);
            if (self.frames == 101) {
                self.host.leave();
            }
        };
    });
    CHECK(quick.stage.shared == 0.5 && out.waited > 1.7 && quick.clock.time > 1.95 && quick.clock.time < 2.1);

    // Fewer pixels when the computer is too slow, and all of them again for the asking.
    Machine slow;
    slow.clock.frame = 0.04;
    play(slow, [&](Played& game) {
        game.host.follow({.share = 0});
        game.on_frame = [&](Played& self, Actions&, const Frame&) {
            slow.clock.frame = 0.01 + 0.03 * self.host.share() * self.host.share();  // the card has less to do then
            if (self.frames == 500) {
                CHECK(self.host.share() < 1);
                self.host.follow({.share = 1});
            }
            if (self.frames == 502) {
                CHECK(self.host.share() == 1);
                self.host.leave();
            }
        };
    });
}

// The first picture after a game began anew has nothing to do with those before. A game may say so itself as well.
void test_cuts() {
    Machine machine;
    std::vector<bool> cuts;
    machine.stage.on_show = [&] { cuts.push_back(machine.stage.cut); };
    play(machine, [&](Played& game) {
        game.host.began_anew();  // the constructor opened something
        game.on_frame = [](Played& self, Actions&, const Frame&) {
            if (self.frames == 3) {
                self.host.began_anew();
            } else if (self.frames == 7) {
                self.host.leave();
            }
        };
        game.on_draw = [](Played& self, Picture& picture, double) {
            CHECK(picture.cut == (self.frames == 1 || self.frames == 3));
            picture.cut = picture.cut || self.frames == 5;
        };
    });
    CHECK((cuts == std::vector<bool>{true, false, true, false, true, false, false}));
}

void test_leaving() {
    // The window's cross: at once, if the game agrees.
    Machine machine;
    const Result out = play(machine, [&](Played& game) {
        game.may_close = false;
        game.on_frame = [&](Played& self, Actions&, const Frame&) {
            machine.stage.opened.next.wants_to_close = self.frames == 3 || self.frames == 6;
            self.may_close = self.frames == 6;
            CHECK(self.frames <= 6 && self.asked_to_close == (self.frames >= 4 ? 1 : 0));
        };
    });
    CHECK(out.code == 0 && out.frames == 6 && out.pictures == 6);

    for (const Leave when : {Leave::after_picture, Leave::now}) {
        Machine other;
        const Result left = play(other, [&](Played& game) {
            game.on_frame = [when](Played& self, Actions&, const Frame&) {
                if (self.frames == 3) {
                    self.host.leave(7, when);
                }
            };
        });
        CHECK(left.code == 7 && left.frames == 3 && left.pictures == (when == Leave::now ? 2 : 3));
    }
    // In the constructor: nothing begins.
    Machine never;
    CHECK(play(never, [](Played& game) { game.host.leave(3); }).code == 3 && never.stage.pictures == 0);
}

void test_pictures() {
    Machine machine;
    int taken = 0;
    play(machine, [&](Played& game) {
        game.on_frame = [&](Played& self, Actions&, const Frame&) {
            if (self.frames == 2) {
                self.host.take_picture([&](int, int, std::span<const std::uint8_t> rgb) {
                    ++taken;
                    CHECK(rgb.size() == 3 && machine.stage.pictures == 2 && machine.stage.boxes == 2);
                });
            }
            if (self.frames == 4) {
                self.host.leave();
            }
        };
        game.on_draw = [](Played& self, Picture& picture, double) {
            for (int i = 0; i < self.frames; ++i) {
                picture.flat.box(i, 0, 1, 1, {});
            }
        };
    });
    CHECK(taken == 1 && machine.stage.boxes == 4);
}

// What throws shadows is told once and stays, for it seldom changes. How fine they are may change at any time.
void test_casters() {
    Machine machine;
    int pictures = 0;
    play(machine, [&](Played& game) {
        game.on_frame = [&](Played& self, Actions&, const Frame&) {
            if (self.frames == 3) {
                self.host.follow({.shadows = ShadowQuality::off});
            } else if (self.frames == 5) {
                self.host.follow({.shadows = ShadowQuality::fine});
            } else if (self.frames == 6) {
                self.host.leave();
            }
        };
        game.on_draw = [&](Played& self, Picture& picture, double) {
            ++pictures;
            CHECK(machine.stage.shadows == (self.frames < 3 ? ShadowQuality::normal : self.frames < 5 ? ShadowQuality::off : ShadowQuality::fine));
            CHECK(picture.casters.wanted == (self.frames < 3 || self.frames >= 5));
            CHECK(picture.casters.items.size() == (self.frames == 1 ? 0 : 7));
            picture.casters.items.resize(7);
            CHECK(picture.casters.moving.empty());  // unlike the land, whatever moves is said anew each time
            picture.casters.moving.push_back({.corner = {static_cast<double>(pictures), 0, 0}});
        };
        machine.stage.on_show = [&] {  // where they are now, not where they were
            CHECK(machine.stage.moving.size() == 1 && machine.stage.moving[0].corner.x == static_cast<double>(pictures));
        };
    });
    machine.stage.on_show = [] {};
    CHECK(pictures == 6 && machine.stage.casters == 7);
}

// Whatever throws, and wherever: the game ends while the machine is still there, knows that something is wrong, and can save.
struct Saves final : Game {
    Saves(Host& host, std::string throws_in) : where_(std::move(throws_in)) {
        host.halt();
        fail("constructor");
    }
    ~Saves() override {
        told.emplace_back(std::uncaught_exceptions() > before_ ? "saved in trouble" : "saved");
    }
    void frame(Actions&, const Frame&) override { fail("frame"); }
    void step(const Actions&) override { fail("step"); }
    void draw(Picture&, double) override { fail("draw"); }

private:
    void fail(std::string_view here) const {
        if (where_ == here) {
            throw std::runtime_error("lost in " + where_);
        }
    }
    std::string where_;
    int before_ = std::uncaught_exceptions();
};

void test_trouble() {
    for (const std::string where : {"constructor", "frame", "step", "draw"}) {
        told.clear();
        std::string heard;
        try {
            Machine machine;
            Loop loop(machine.stage, machine.clock, machine.jobs, machine.errands);
            loop.run([&](Host& host) { return std::make_unique<Saves>(host, where); });
            CHECK(false);
        } catch (const std::exception& error) {
            heard = error.what();
        }
        CHECK(heard == "lost in " + where);
        // A constructor that throws has made no game, so there is nothing to end.
        CHECK((told == (where == "constructor" ? std::vector<std::string>{"machine"} : std::vector<std::string>{"saved in trouble", "machine"})));
    }
}

// A frame that is like the one before asks the heap for nothing.
void test_heap() {
    Machine machine;
    std::uint64_t asked = 0;
    heap::Meter meter;
    play(machine, [&](Played& game) {
        game.on_draw = [&](Played& self, Picture& picture, double) {
            for (int i = 0; i < 500; ++i) {
                picture.flat.box(i, 0, 1, 1, {});
                picture.items.push_back({});
                picture.lines.line({}, {}, {});
            }
            const heap::Count count = meter.next_frame();
            asked = self.frames <= 3 ? 0 : asked + count.asked;
            if (self.frames == 100) {
                self.host.leave();
            }
        };
    });
    CHECK(asked == 0);
}

}  // namespace

int main() {
    test_steps();
    test_age_of_the_world();
    test_pace();
    test_lost_time();
    test_step_each_picture();
    test_standing_still();
    test_hidden();
    test_halts_and_limits();
    test_cuts();
    test_leaving();
    test_pictures();
    test_casters();
    test_trouble();
    test_heap();
    std::println("the main loop: all good");
}
