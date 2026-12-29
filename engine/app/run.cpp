#include "engine/app/run.hpp"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <print>
#include <thread>
#include <vector>

#include "engine/app/loop.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"

namespace engine {

namespace {

class CardStage final : public Stage {
public:
    CardStage(Card& card, const AppRules& rules) : painter_(card, 64, 64, rules.samples), window_(card, painter_, rules.title.c_str(), rules.width, rules.height) {
        window_.use_bindings(Bindings(rules.actions));
    }

    Painter& painter() override { return painter_; }
    Window& window() override { return window_; }
    void show(const Picture& picture, double share, Enlarge enlarge) override {
        if (painter_.width() != picture.width || painter_.height() != picture.height) {
            painter_.resize(picture.width, picture.height);
        }
        painter_.draw_share(share, enlarge);
        painter_.show_lines(picture.lines);
        painter_.put_on_top(picture.flat);
        painter_.show_edges(picture.edges);
        painter_.draw(picture.camera, picture.items);
        window_.show();
    }
    PictureNumbers numbers() const override {
        const CardNumbers& drawn = painter_.numbers();
        return {.width = painter_.width(), .height = painter_.height(), .scene_width = painter_.scene_width(), .scene_height = painter_.scene_height(),
                .triangles = drawn.triangles, .sections = drawn.sections, .commands = drawn.commands, .calls = drawn.calls,
                .reserved_bytes = drawn.reserved_bytes, .seconds_until_done = painter_.seconds_until_done()};
    }
    void read(const Host::Take& take) override {
        const std::vector<std::uint8_t> rgb = painter_.rgb();
        take(painter_.width(), painter_.height(), rgb);
    }

private:
    CardPainter painter_;
    SdlWindow window_;
};

class RealClock final : public Clock {
public:
    double now() override { return since_start_.seconds(); }
    void wait(double seconds) override { sleep_exactly(seconds); }
    bool slept() override { return sleep_watch_.slept(); }

private:
    Stopwatch since_start_;
    SleepWatch sleep_watch_;
};

int play(const AppRules& rules, const Start& start) {
    if (!rules.traces.empty()) {
        std::filesystem::create_directories(rules.traces);
        profiler::write_when_crashing(rules.traces / "crash.json");
    }
    std::string why;
    const std::unique_ptr<Card> card = Card::open(rules.desktop, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return rules.desktop == Desktop::none ? kNoCard : kFailed;
    }
    std::println("{}", card->name());
    // They end in the reverse order: the game, which lives in loop.run(), then errands and jobs, then the window and the card.
    CardStage stage(*card, rules);
    RealClock clock;
    Jobs jobs(rules.threads);
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);  // one thread for the frames and one for the desktop; the rest may load
    Loop loop(stage, clock, jobs, errands, {.step = rules.step, .step_each_picture = rules.step_each_picture, .traces = rules.traces});
    return loop.run(start);
}

}  // namespace

int run(const AppRules& rules, const Start& start) {
    name_this_thread("frames");
    // Without a catch somewhere the system may end the program without calling a single destructor, and nothing would be saved.
    try {
        return play(rules, start);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
    } catch (...) {
        std::println(stderr, "the game ended by an error that says nothing about itself");
    }
    if (!rules.traces.empty()) {
        try {
            profiler::write_trace(rules.traces / "crash.json");
        } catch (const std::exception&) {  // the first trouble is the one to tell of
        }
    }
    return kFailed;
}

}  // namespace engine
