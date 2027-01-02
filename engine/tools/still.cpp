// Makes a true picture of a scene of the lab or of a model, slowly and without a graphics card: see engine/still.
//   engine_still --scene "Dark house" --steps 350 --picture out.png        what engine_lab shows after so many steps, from the same eye
//   engine_still --model chair.glb --picture out.png [--hour 14] [--yaw -35] [--pitch 12] [--distance METRES] [--bare 1]      as engine_view_model
// and for both
//   --size 1920x1080      pixels
//   --paths 256           for each pixel; best 2, 4, 8 ... many. Four times as many, half the grain
//   --seed 1              another one, other grain. The same: the same picture to the last byte, with any number of threads
//   --threads 0           0: all
//   --exposure 1.8        instead of what the day and the eye say
//   --lamps end           they end at their reach, as on the card, and not as in nature
//   --light out.pfm       writes the light itself as well, in floats, for comparing
// It says how long it took and what is not in the picture, or otherwise than in nature.
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/app/blind_stage.hpp"
#include "engine/app/loop.hpp"
#include "engine/base/errands.hpp"
#include "engine/base/jobs.hpp"
#include "engine/still/cells/still_painter.hpp"
#include "engine/still/still_renderer.hpp"
#include "engine/tools/lab/lab.hpp"
#include "engine/tools/view_model/viewed.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

struct Wanted {
    std::string scene;
    std::filesystem::path model, picture, light;
    int steps = 1, width = 1920, height = 1080;
    unsigned threads = 0;
    std::optional<double> exposure;
    viewer::From from;
    double hour = 14;
    bool bare = false;
    still::Rules rules{.paths = 64};
};

template <typename Number>
Number number_in(std::string_view word, std::string_view text) {
    Number out{};
    if (std::from_chars(text.data(), text.data() + text.size(), out).ptr != text.data() + text.size() || text.empty()) {
        throw std::invalid_argument(std::format("{} needs a number, and not {}", word, text));
    }
    return out;
}

Wanted read(int argc, char** argv) {
    Wanted out;
    for (int i = 1; i < argc; i += 2) {
        const std::string_view word = argv[i];
        if (i + 1 >= argc) {
            throw std::invalid_argument(std::format("{} needs something after it, or is unknown", word));
        }
        const std::string_view value = argv[i + 1];
        if (word == "--scene") {
            out.scene = value;
        } else if (word == "--model") {
            out.model = value;
        } else if (word == "--picture") {
            out.picture = value;
        } else if (word == "--light") {
            out.light = value;
        } else if (word == "--steps") {
            out.steps = number_in<int>(word, value);
        } else if (word == "--size") {
            const std::size_t cross = std::min(value.find('x'), value.size());
            out.width = number_in<int>(word, value.substr(0, cross)), out.height = number_in<int>(word, value.substr(std::min(cross + 1, value.size())));
        } else if (word == "--paths") {
            out.rules.paths = number_in<int>(word, value);
        } else if (word == "--seed") {
            out.rules.seed = number_in<std::uint32_t>(word, value);
        } else if (word == "--threads") {
            out.threads = number_in<unsigned>(word, value);
        } else if (word == "--exposure") {
            out.exposure = number_in<double>(word, value);
        } else if (word == "--lamps" && value == "end") {
            out.rules.lamps_end = true;
        } else if (word == "--hour") {
            out.hour = number_in<double>(word, value);
        } else if (word == "--yaw") {
            out.from.yaw = number_in<double>(word, value);
        } else if (word == "--pitch") {
            out.from.pitch = number_in<double>(word, value);
        } else if (word == "--distance") {
            out.from.distance = number_in<double>(word, value);
        } else if (word == "--bare") {
            out.bare = value != "0";
        } else {
            throw std::invalid_argument(std::format("what is {} {}? See the head of engine/tools/still.cpp", word, value));
        }
    }
    if (out.picture.empty() || out.scene.empty() == out.model.empty() || out.steps < 1 || out.width < 1 || out.height < 1 || out.rules.paths < 1) {
        throw std::invalid_argument("engine_still --scene NAME --steps N --picture FILE.png, or --model FILE --picture FILE.png. See the head of engine/tools/still.cpp for the rest");
    }
    return out;
}

// Plays a scene without drawing, until somebody wants to have the picture.
class StillStage final : public Stage {
public:
    explicit StillStage(const Wanted& wanted, Jobs& jobs) : wanted_(wanted), jobs_(jobs), window_(wanted) { painter_.use_daylight(daylight_at(lab::kSun)); }
    Painter& painter() override { return painter_; }
    Window& window() override { return window_; }
    void prepare(ShadowQuality, Casters& casters) override { casters.wanted = true; }  // what is out of view throws shadows and light into it
    void show(const Picture& picture, double, Enlarge) override { last_ = &picture; }
    PictureNumbers numbers() const override { return {}; }
    void read(const Host::Take&) override {
        painter_.place_lamps(last_->lamps);
        painter_.place_puffs(last_->puffs);
        made = painter_.still(last_->camera, last_->items, last_->casters.items, wanted_.width, wanted_.height, wanted_.rules, jobs_);
        if (!last_->waters.empty()) {
            made->left_out.insert("water: where it is, one sees the ground under it");
        }
        if (!last_->lines.lines().empty()) {
            made->left_out.insert("lines drawn for finding mistakes");
        }
    }
    std::optional<still::Still> made;

private:
    class Sized final : public BlindWindow {
    public:
        explicit Sized(const Wanted& wanted) : wanted_(wanted) {}
        int width() const override { return wanted_.width; }
        int height() const override { return wanted_.height; }
        bool visible() const override { return true; }

    private:
        const Wanted& wanted_;
    };
    const Wanted& wanted_;
    Jobs& jobs_;
    still::StillPainter painter_;
    Sized window_;
    const Picture* last_ = nullptr;
};

struct NoClock final : Clock {  // each picture is one step, whatever it says
    double time = 0;
    double now() override { return time += 1.0 / 60; }
    void wait(double seconds) override { time += seconds; }
    bool slept() override { return false; }
};

still::Still of_scene(const Wanted& wanted, Jobs& jobs) {
    lab::Options options;
    options.scene = wanted.scene, options.steps = wanted.steps;
    options.picture = wanted.picture;  // that makes it a test; but it is not the scene that writes it
    StillStage stage(wanted, jobs);
    NoClock clock;
    Errands errands(1);
    Loop loop(stage, clock, jobs, errands, {.step_each_picture = true});
    if (const int code = loop.run([&](Host& host) { return std::make_unique<lab::Lab>(host, options); }); code != 0 || !stage.made) {
        throw std::runtime_error(std::format("the scene ended with {} and without a picture", code));
    }
    return *std::move(stage.made);
}

template <typename Any>
constexpr bool kKeepsNumbers = requires(Any& renderer, const NumberImage& numbers) { renderer.keep(numbers); };

still::Still of_model(const Wanted& wanted, Jobs& jobs) {
    still::StillRenderer renderer(jobs, wanted.rules);
    viewer::Viewed viewed(renderer, wanted.model, wanted.bare, [](const std::string& what) { std::println(stderr, "engine_still: {}", what); });
    viewed.set_hour(wanted.hour);
    Snapshot snapshot;
    viewed.fill(snapshot);
    const View view{.camera = viewed.camera(wanted.from, wanted.width, wanted.height), .width = wanted.width, .height = wanted.height};
    if (!can_draw(view)) {
        throw std::runtime_error(std::format("{}: no picture can be made of it from there", wanted.model.string()));
    }
    renderer.draw(snapshot, {&view, 1});
    still::Still out = renderer.picture(view.id);
    if constexpr (!kKeepsNumbers<Renderer>) {
        out.left_out.insert("bumps and roughness of a model that change from point to point: the viewer does not hand on pictures of numbers yet");
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Wanted wanted = read(argc, argv);
        Jobs jobs(wanted.threads);
        const still::Still made = wanted.model.empty() ? of_scene(wanted, jobs) : of_model(wanted, jobs);
        const float exposure = wanted.exposure ? static_cast<float>(*wanted.exposure) : made.exposure;
        write_png(wanted.picture, wanted.width, wanted.height, still::shown(made.light, exposure));
        if (!wanted.light.empty()) {
            still::write_light(wanted.light, made.light);
        }
        std::println("{}: {} x {} pixels, {} paths each, seed {}: {:.1f} s with {} threads. {} triangles, {} lamps and triangles that shine, exposure {:.3f}", wanted.picture.string(), wanted.width, wanted.height, wanted.rules.paths,
                     wanted.rules.seed, made.seconds, jobs.threads(), made.triangles, made.lamps, exposure);
        std::println("Not in it, or otherwise than in nature:");
        for (const std::string& one : made.left_out) {
            std::println("  {}", one);
        }
    } catch (const std::exception& error) {
        std::println(stderr, "engine_still: {}", error.what());
        return 1;
    }
    return 0;
}
