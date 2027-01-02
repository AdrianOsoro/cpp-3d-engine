// The game round the scenes: the list, the keys, the free camera.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include "engine/app/game.hpp"
#include "engine/app/live_numbers.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/platform/action_table.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/view/flight.hpp"
#include "engine/view/light_beside.hpp"

namespace lab {

enum class Action : std::uint8_t { again, pause, one_step, rise, sink, fast, look, help, knobs, next_scene, zero, seat, slower, faster, silent, count };
inline constexpr std::array kKeyRows{
    engine::row(Action::again, "again", "From the start", {"key R", "pad y"}),
    engine::row(Action::pause, "pause", "Stand still, go on", {"key P", "pad x"}),
    engine::row(Action::one_step, "one_step", "One step", {"key O", "pad b"}),
    engine::row(Action::rise, "rise", "Up", {"key Space", "pad righttrigger"}),
    engine::row(Action::sink, "sink", "Down", {"key Left Ctrl", "pad lefttrigger"}),
    engine::row(Action::fast, "fast", "Fast", {"key Left Shift", "pad leftstick"}),
    engine::row(Action::look, "look", "Look round", {"mouse left"}),
    engine::row(Action::help, "help", "Show the keys", {"key F1", "pad back"}),
    engine::row(Action::knobs, "knobs", "Knobs", {"key Tab"}),
    engine::row(Action::next_scene, "next_scene", "Next scene", {"key N"}),
    engine::row(Action::zero, "zero", "The 0 of scene 10", {"key 0"}),
    engine::row(Action::seat, "seat", "Take part, look on", {"key C", "pad a"}),
    engine::row(Action::slower, "slower", "Slow motion", {"key ,"}),
    engine::row(Action::faster, "faster", "Faster again", {"key ."}),
    engine::row(Action::silent, "silent", "Sound off, on", {"key M"}),
};
// Every scene is first seen from the south and from above, most of them a little from the east. The sun stands high behind the eye there, so
// that the sides one looks at are in its light, one more than the other.
inline const engine::Vec3 kSun = engine::unit({0.2F, 1, 0.8F});

inline constexpr engine::ActionTable kKeys(kKeyRows, Action::count);

struct Options {
    std::string scene;  // empty: the first
    int steps = 0;
    unsigned threads = 0;  // all
    int larger = 1;
    bool smooth_over_time = false;  // edges, see AppRules
    bool clouds = false;
    bool panel = false;  // in a test: with the knobs in the picture
    bool probes = false;  // the light that surfaces throw on each other as lines, see engine/draw/probe_lines.hpp
    bool words = false;  // in a test: a changed word would make every approved picture wrong
    std::filesystem::path picture, like, approve;
    std::filesystem::path record, replay;
    std::filesystem::path sound;  // a WAV file for what was to be heard
    std::filesystem::path model;  // a file from engine_convert, shown as a scene of its own
    std::filesystem::path cars;   // a folder from scripts/prepare-cars.sh, driven as a scene of its own
    bool is_test() const { return !picture.empty(); }
};
Options read_options(int argc, char** argv);  // throws std::invalid_argument

class Lab : public engine::Game, public engine::Recordable {
public:
    Lab(engine::Host& host, const Options& options);  // `options` must outlive it. Throws std::invalid_argument if there is no such scene

    void frame(engine::Actions& actions, const engine::Frame& frame) override;
    bool ready() const override { return !paused_ || steps_wanted_ > 0; }
    void step(const engine::Actions& actions) override;
    void draw(engine::Picture& picture, double share) override;

    // The scenes hang on no key, so their names and their states are all that a recording needs.
    void write_start(engine::ByteWriter& out) const override { out.text(scene()); }
    void begin_as(engine::ByteReader& in) override;
    std::uint64_t fingerprint() const override { return state(); }

    std::string_view scene() const { return scenes()[chosen_]->name; }
    int steps() const { return steps_; }
    double pace() const { return kPaces[pace_]; }
    std::uint64_t state() const { return scene_->state(); }

private:
    static constexpr std::array kPaces{0.05, 0.1, 0.25, 0.5, 1.0, 2.0};  // how fast the world goes, see Host::go_at()
    static constexpr std::size_t kUsualPace = 4;
    void choose_by_number(const engine::Actions& actions);
    void open(std::size_t scene);  // made anew, so it is as at the first time
    void finish_test();
    void show_knobs();
    void set_loudness() { host_.mixer().set_volume(silent_ ? 0 : loudness_); }
    void write(engine::Flat& flat, int width, int height) const;

    engine::Host& host_;
    const Options& options_;
    std::size_t chosen_ = 0;
    std::unique_ptr<Scene> scene_;
    engine::Flight flight_;
    bool paused_ = false, shows_words_ = true, shows_keys_ = false, shows_knobs_ = false, silent_ = false;
    // The sun, in degrees and as many times as bright as usual.
    struct Light {
        float height = 0, round = 0, sun = 1, eye = 1;
    };
    engine::LiveNumbers live_;
    bool shows_live_ = false, lamps_mirrored_ = true;
    static Light usual_light();
    void light_as_usual();
    void use_light(const engine::Daylight& day, bool waits);  // for this scene. `waits`: until the thrown light is worked out as well
    engine::BouncedLight* thrown_light() { return light_goes_on_ ? scene_->thrown_light() : nullptr; }
    void throw_light(const engine::LightProbes& light);
    void follow_light();  // when something in the scene stands elsewhere now or a lamp goes on, or the sun has moved
    bool light_changed_ = false;
    Light light_ = usual_light();
    engine::Daylight day_;
    std::uint64_t day_number_ = 0, lit_ = 0;  // another one for each day; and the revision of the thrown light that is shown
    bool throws_ = false, light_goes_on_ = true;  // the second: a knob, for with and without
    bool shows_probes_;
    engine::DebugLines probe_lines_;
    std::unique_ptr<engine::LightBeside> beside_;
    bool takes_part_ = false;  // sits in what the scene lets one drive
    int steps_ = 0, steps_wanted_ = 0;
    std::size_t pace_ = kUsualPace;
    int first_digit_ = 0;  // 0: none was typed just now
    double since_digit_ = 0;  // seconds
    float loudness_ = 0.8F;
};

}  // namespace lab
