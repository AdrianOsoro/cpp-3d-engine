#include "engine/app/run.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

#include "engine/app/blind_stage.hpp"
#include "engine/app/effects.hpp"
#include "engine/app/loop.hpp"
#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/card_panel.hpp"
#include "engine/card/loudspeaker.hpp"
#include "engine/card/sdl_window.hpp"

namespace engine {

namespace {

class CardStage final : public Stage {
public:
    CardStage(Card& card, const AppRules& rules) : painter_(card, 64, 64, samples_near(rules.samples.value_or(kUsualSamples)), rules.to_sun), window_(card, painter_, rules.title.c_str(), rules.width, rules.height), has_shadows_(rules.shadows) {
        window_.use_bindings(Bindings(rules.actions));
        painter_.draw_clouds(rules.clouds, Clouds::little_by_little);
        painter_.draw_glow(rules.glow);
        begin_effects({.samples = rules.samples, .smooth_over_time = rules.smooth_over_time, .occlusion = rules.occlusion, .mirrors = rules.mirrors});
        if (rules.panel) {
            panel_ = rules.panel(card, painter_, window_);
        }
    }

    Painter& painter() override { return painter_; }
    Panel* panel() override { return panel_.get(); }
    Window& window() override { return window_; }
    void prepare(ShadowQuality wanted, Casters& casters) override {
        if (!has_shadows_) {
            return;
        }
        if (wanted != shadows_asked_for_) {
            shadows_asked_for_ = wanted;  // once, and not again for each picture if the card has no room
            try {
                painter_.draw_shadows(wanted);
            } catch (const std::runtime_error& error) {
                log_warning("shadows", "they stay as they are: {}", error.what());
            }
        }
        casters.wanted = painter_.shadows() != ShadowQuality::off;
        casters.coarse_within = painter_.coarse_casters_within();
    }
    void show(const Picture& picture, double share, Enlarge enlarge) override {
        if (painter_.width() != picture.width || painter_.height() != picture.height) {
            painter_.resize(picture.width, picture.height);
        }
        painter_.draw_share(share, enlarge);
        painter_.show_lines(picture.lines);
        painter_.put_on_top(picture.flat);
        painter_.show_edges(picture.edges);
        if (const Casters& casters = picture.casters; casters.wanted) {
            painter_.throw_shadows(casters.items, casters.coarser.empty() ? casters.items : casters.coarser);
            painter_.throw_moving_shadows(casters.moving);
        }
        painter_.lay_waters(picture.waters, picture.seconds);
        painter_.place_lamps(picture.lamps);
        painter_.place_puffs(picture.puffs);
        painter_.let_pass(picture.passed);
        if (picture.cut) {
            painter_.forget_pictures();
        }
        painter_.draw(picture.camera, picture.items);
        window_.show();
    }
    PictureNumbers numbers() const override {
        const CardNumbers& drawn = painter_.numbers();
        return {.width = painter_.width(), .height = painter_.height(), .scene_width = painter_.scene_width(), .scene_height = painter_.scene_height(),
                .triangles = drawn.triangles, .sections = drawn.sections, .commands = drawn.commands, .calls = drawn.calls,
                .reserved_bytes = drawn.reserved_bytes, .shadow_maps = drawn.shadow_maps, .shadow_bytes = drawn.shadow_bytes, .seconds_until_done = painter_.seconds_until_done(), .sky_ready = painter_.sky_ready()};
    }
    void read(const Host::Take& take) override {
        const std::vector<std::uint8_t> rgb = painter_.rgb();
        take(painter_.width(), painter_.height(), rgb);
    }

private:
    // Each of them needs the one before. What the game does not get is told here, once for the whole game.
    void begin_effects(const Effects& asked) {
        std::string refused;
        const auto granted = [&refused](bool wanted, const auto& begin) {
            try {
                if (wanted) {
                    begin();
                }
                return wanted;
            } catch (const std::runtime_error& error) {
                refused = error.what();
                return false;
            }
        };
        Effects done{.samples = samples_near(asked.samples.value_or(kUsualSamples))};
        done.smooth_over_time = granted(asked.smooth_over_time, [&] { painter_.smooth_over_time(true); });
        done.occlusion = granted(asked.occlusion && done.smooth_over_time, [&] { painter_.draw_occlusion(true); });
        done.mirrors = asked.mirrors && done.occlusion;
        painter_.draw_mirrors(done.mirrors);
        for (const std::string& sentence : not_done(asked, done, refused)) {
            log_warning("card", "{}", sentence);
        }
    }

    CardPainter painter_;
    SdlWindow window_;
    std::unique_ptr<CardPanel> panel_;  // ends before the two above
    bool has_shadows_;
    ShadowQuality shadows_asked_for_ = ShadowQuality::off;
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

// "My game" writes my_game_... .log
std::string name_for_files(std::string_view title) {
    std::string out;
    for (const char c : title) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'), large = c >= 'A' && c <= 'Z';
        out += letter ? c : large ? static_cast<char>(c - 'A' + 'a') : '_';
    }
    return out.empty() ? "game" : out;
}

// Neither a missing trace nor a missing log keeps anybody from playing.
void open_records(const AppRules& rules, std::optional<LogFile>& log) {
    std::error_code no_folder;
    if (!rules.traces.empty()) {
        std::filesystem::create_directories(rules.traces, no_folder);
        profiler::write_when_crashing(rules.traces / "crash.json");
    }
    // After the profiler: whoever comes last has the first turn when the program ends badly, and a trace takes longer than a line.
    if (!rules.logs.empty()) {
        log.emplace(rules.logs, name_for_files(rules.title));
    }
    if (no_folder) {
        log_warning("traces", "there will be none: no folder {}: {}", rules.traces.string(), no_folder.message());
    }
}

// Opens what a loop needs beside its stage. They end in the reverse order: the game, which lives in `work`, then errands and jobs.
int with_loop(Stage& stage, const AppRules& rules, const std::function<int(Loop&)>& work) {
    RealClock clock;
    Jobs jobs(rules.threads);
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);  // one thread for the frames and one for the desktop; the rest may load
    Loop loop(stage, clock, jobs, errands, {.step = rules.step, .step_each_picture = rules.step_each_picture, .title = rules.title, .actions = rules.actions, .record = rules.record, .sound = rules.sound, .traces = rules.traces});
    return work(loop);
}

// Without one the game is only silent.
std::unique_ptr<Loudspeaker> open_loudspeaker(Mixer& mixer) {
    std::string why;
    mixer.somebody_listens(true);
    std::unique_ptr<Loudspeaker> out = Loudspeaker::open(mixer, why);
    if (!out) {
        mixer.somebody_listens(false);
        log_warning("sound", "there is none: {}", why);
    }
    return out;
}

int play(const AppRules& rules, const Start& start) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(rules.desktop, why, std::getenv("SDL_VULKAN_LIBRARY") != nullptr);  // so that tools/card_clock.cpp can time any game
    if (!card) {
        log_error("card", "{}", why);  // the terminal shows it too
        return rules.desktop == Desktop::none ? kNoCard : kFailed;
    }
    std::println("{}", card->name());
    log_note("card", "{}", card->name());
    CardStage stage(*card, rules);  // ends last, after all that may still draw
    return with_loop(stage, rules, [&](Loop& loop) {
        const std::unique_ptr<Loudspeaker> loudspeaker = rules.desktop == Desktop::yes && rules.sound.empty() ? open_loudspeaker(loop.mixer()) : nullptr;
        return loop.run(start);
    });
}

int play_again(const AppRules& rules, const Start& start) {
    BlindStage stage;
    return with_loop(stage, rules, [&](Loop& loop) { return loop.replay(start, rules.replay); });
}

}  // namespace

int run(const AppRules& rules, const Start& start) {
    return run_without_window(rules, [&] { return rules.replay.empty() ? play(rules, start) : play_again(rules, start); });
}

int run_without_window(const AppRules& rules, const std::function<int()>& work) {
    name_this_thread("frames");
    std::optional<LogFile> log;  // out here, so that it hears of what ends the game
    // Without a catch somewhere the system may end the program without calling a single destructor, and nothing would be saved.
    try {
        open_records(rules, log);
        return work();
    } catch (const std::exception& error) {
        log_error("program", "{}", error.what());
    } catch (...) {
        log_error("program", "the game ended by an error that says nothing about itself");
    }
    if (!rules.traces.empty()) {
        try {
            profiler::write_trace(rules.traces / "crash.json");
        } catch (const std::exception&) {  // NOLINT(bugprone-empty-catch): the first trouble is the one to tell of
        }
    }
    return kFailed;
}

}  // namespace engine
