#include "engine/tools/lab/lab.hpp"
#include "engine/view/daylight.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <charconv>
#include <format>
#include <print>
#include <stdexcept>
#include <string_view>

#include "engine/draw/probe_lines.hpp"
#include "engine/tools/lab/own_model.hpp"
#include "engine/tools/lab/real_cars.hpp"
#include "engine/tools/lab/small_picture.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kAngle = 70;  // of view, from left to right
constexpr double kSpeed = 8;  // metres a second

std::size_t number_of(std::string_view name) {
    const auto found = std::ranges::find(scenes(), name, [](const SceneEntry* entry) { return entry->name; });
    if (found == scenes().end()) {
        std::string all;
        for (const SceneEntry* entry : scenes()) {
            all += "\n  " + std::string(entry->name);
        }
        throw std::invalid_argument("there is no scene \"" + std::string(name) + "\", but:" + all);
    }
    return static_cast<std::size_t>(found - scenes().begin());
}

// The text with line ends where it would be wider than that.
std::string wrapped(std::string_view text, int size, int width) {
    std::string out;
    while (!text.empty()) {
        const std::string_view word = text.substr(0, std::min(text.find_first_of(" \n"), text.size() - 1) + 1);
        const std::size_t begins = out.rfind('\n') + 1;
        if (begins < out.size() && text_width(out.substr(begins) + std::string(word), size) > width) {
            out += '\n';
        }
        out += word;
        text.remove_prefix(word.size());
    }
    return out;
}

}  // namespace

Options read_options(int argc, char** argv) {
    Options out;
    for (int i = 1; i < argc; ++i) {
        const std::string_view word = argv[i];
        if (i + 1 >= argc) {
            throw std::invalid_argument(std::string(word) + " needs something after it, or is unknown");
        }
        const std::string_view value = argv[++i];
        if (word == "--scene") {
            out.scene = value;
        } else if (word == "--steps" || word == "--threads" || word == "--larger" || word == "--words" || word == "--panel" || word == "--probes") {
            int number = 0;
            if (std::from_chars(value.data(), value.data() + value.size(), number).ptr != value.data() + value.size() || number < 1) {
                throw std::invalid_argument(std::string(word) + " needs a number");
            }
            if (word == "--steps") {
                out.steps = number;
            } else if (word == "--larger") {
                out.larger = std::min(number, 6);
            } else if (word == "--panel") {
                out.panel = true;
            } else if (word == "--probes") {
                out.probes = true;
            } else if (word == "--words") {
                out.words = true;
            } else {
                out.threads = static_cast<unsigned>(number);
            }
        } else if (word == "--sky") {
            if (value != "clouds") {
                throw std::invalid_argument("--sky can only be clouds");
            }
            out.clouds = true;
        } else if (word == "--smooth") {
            if (value != "time") {
                throw std::invalid_argument("--smooth can only be time");
            }
            out.smooth_over_time = true;
        } else if (word == "--picture") {
            out.picture = value;
        } else if (word == "--record") {
            out.record = value;
        } else if (word == "--replay") {
            out.replay = value;
        } else if (word == "--sound") {
            out.sound = value;
        } else if (word == "--model") {
            out.model = value;
        } else if (word == "--cars") {
            out.cars = value;
        } else if (word == "--like") {
            out.like = value;
        } else if (word == "--approve") {
            out.approve = value;
        } else {
            throw std::invalid_argument("unknown: " + std::string(word));
        }
    }
    if (!out.model.empty() && out.scene.empty()) {
        out.scene = kOwnModel;
    }
    if (!out.cars.empty() && out.scene.empty()) {
        out.scene = kRealCars;
    }
    if (out.is_test() != (out.steps > 0)) {
        throw std::invalid_argument("--steps and --picture go together");
    }
    return out;
}

Lab::Lab(Host& host, const Options& options) : host_(host), options_(options), shows_probes_(options.probes) {
    if (!options.model.empty()) {
        offer_model(options.model);
    }
    if (!options.cars.empty()) {
        offer_cars(options.cars);
    }
    flight_.speed = kSpeed;
    set_loudness();
    open(options.scene.empty() ? 0 : number_of(options.scene));
}

void Lab::begin_as(ByteReader& in) { open(number_of(in.text())); }

void Lab::open(std::size_t scene) {
    host_.halt();
    host_.began_anew();
    scene_.reset();  // first, so that the card never holds two
    scene_ = scenes().at(scene)->make(host_);
    chosen_ = scene;
    light_as_usual();
    steps_ = steps_wanted_ = 0;
    takes_part_ = false;
    const View view = scene_->view();
    flight_.eye = view.from;
    flight_.gaze = Gaze::towards(view.from, view.to);
    flight_.velocity = {};
}

// The first digit opens its scene at once. A second one soon after it makes a number of two digits, if there is such a scene: 1, then 2, is 12.
void Lab::choose_by_number(const Actions& actions) {
    constexpr double kSoon = 1;  // seconds
    const int digit = actions.slot + 1;  // the zero has no slot, which is -1
    const int both = since_digit_ < kSoon && digit < 10 ? 10 * first_digit_ + digit : digit;
    const auto many = static_cast<int>(scenes().size());
    const int number = both <= many ? both : digit;
    first_digit_ = number == digit ? digit : 0;
    since_digit_ = 0;
    if (number > 0 && number <= many) {
        open(static_cast<std::size_t>(number - 1));
    }
}

void Lab::frame(Actions& actions, const Frame& frame) {
    Window& window = host_.window();
    const std::size_t many = scenes().size();
    if (options_.is_test()) {
        if (options_.panel) {
            show_knobs();
        }
        if (steps_ == options_.steps) {
            finish_test();
        }
        return;
    }
    if (actions.was_pressed(Control::menu)) {
        if (!window.holds_mouse()) {
            host_.leave(0, Leave::now);
            return;
        }
        window.hold_mouse(false);
    }
    if (actions.was_pressed(Action::look)) {
        window.hold_mouse(true);
    }
    since_digit_ += frame.seconds;
    live_.step(host_, frame.passed);
    if (actions.was_pressed(Control::next) || actions.was_pressed(Action::next_scene) || actions.scroll > 0) {
        open((chosen_ + 1) % many);
    } else if (actions.was_pressed(Control::previous) || actions.scroll < 0) {
        open((chosen_ + many - 1) % many);
    } else if (actions.slot >= 0 || actions.was_pressed(Action::zero)) {
        choose_by_number(actions);
    } else if (actions.was_pressed(Action::again)) {
        open(chosen_);
    }
    if (actions.was_pressed(Action::pause)) {
        paused_ = !paused_;
    }
    if (actions.was_pressed(Action::one_step)) {
        paused_ = true;
        ++steps_wanted_;
    }
    if (actions.was_pressed(Action::slower) || actions.was_pressed(Action::faster)) {
        pace_ = actions.was_pressed(Action::slower) ? std::max<std::size_t>(pace_, 1) - 1 : std::min(pace_ + 1, kPaces.size() - 1);
        host_.go_at(pace());
    }
    if (actions.was_pressed(Action::silent)) {
        silent_ = !silent_;
        set_loudness();
    }
    if (actions.was_pressed(Control::numbers)) {
        shows_words_ = !shows_words_;
    }
    if (actions.was_pressed(Action::knobs)) {
        shows_knobs_ = !shows_knobs_;
        if (shows_knobs_) {
            window.hold_mouse(false);
        }
    }
    if (shows_knobs_) {
        show_knobs();
    }
    if (actions.was_pressed(Action::help)) {
        shows_keys_ = !shows_keys_;
    }
    if (actions.was_pressed(Control::full_screen)) {
        host_.follow({.full_screen = !window.fills_screen()});
    }
    const float rise = (actions.is_held(Action::rise) ? 1.0F : 0.0F) - (actions.is_held(Action::sink) ? 1.0F : 0.0F);
    if (!takes_part_) {
        flight_.step(actions, rise, actions.is_held(Action::fast), frame.seconds);
    }
}

Lab::Light Lab::usual_light() {
    constexpr float kDegrees = 180 / std::numbers::pi_v<float>;
    return {.height = std::asin(kSun.y) * kDegrees, .round = std::atan2(kSun.x, kSun.z) * kDegrees};
}

void Lab::light_as_usual() {
    light_ = usual_light();
    const std::optional<Daylight> own = scene_->daylight();
    beside_ = std::make_unique<LightBeside>(host_.errands());  // another scene, another box
    if (own || light_changed_ || thrown_light() != nullptr) {
        use_light(own ? *own : daylight_at(kSun), true);
    } else {
        day_ = daylight_at(kSun), ++day_number_;
    }
    if (thrown_light() == nullptr) {
        throw_light({});
    }
    light_changed_ = own.has_value();
}

void Lab::use_light(const Daylight& day, bool waits) {
    host_.painter().use_daylight(day);
    day_ = day, ++day_number_;
    BouncedLight* const thrown = thrown_light();
    throws_ = thrown != nullptr;
    if (thrown != nullptr && waits) {
        throw_light(thrown->under(day, host_.jobs()));
        lit_ = thrown->revision();
        beside_->is_known(*thrown, day_number_);
    }
}

void Lab::throw_light(const LightProbes& light) {
    host_.painter().throw_light(light);
    probe_lines_.clear();
    if (shows_probes_ && light.count() > 0) {
        draw_probes(probe_lines_, light, {.bright = day_.exposure});
    }
}

// A test waits, or its pictures would depend on how fast the computer is. Someone who looks on sees the old light a moment longer.
void Lab::follow_light() {
    BouncedLight* const thrown = thrown_light();
    if (thrown == nullptr) {
        if (throws_) {
            throw_light({});
        }
    } else if (!options_.is_test()) {
        if (beside_->update(*thrown, day_, day_number_)) {
            throw_light(beside_->last());
        }
    } else if (!throws_ || lit_ != thrown->revision()) {
        throw_light(thrown->under(day_, host_.jobs()));
        lit_ = thrown->revision();
    }
    throws_ = thrown != nullptr;
}

void Lab::show_knobs() {
    Panel* const panel = host_.panel();
    if (panel == nullptr) {
        return;
    }
    panel->show("Knobs", [&](Knobs& knobs) {
        knobs.heading("Light");
        bool changed = knobs.slide("sun: height", light_.height, 2, 90);
        changed |= knobs.slide("sun: from", light_.round, -180, 180);
        changed |= knobs.slide("sun: strength", light_.sun, 0, 3);
        changed |= knobs.slide("eye lets in", light_.eye, 0.1F, 5);
        const bool switched = knobs.tick("surfaces light each other", light_goes_on_), shown = knobs.tick("show its probes and walls", shows_probes_);
        if ((switched || shown) && scene_->thrown_light() != nullptr) {
            beside_ = std::make_unique<LightBeside>(host_.errands()), lit_ = 0, throws_ = true;  // all of it once more
            if (!light_goes_on_) {
                throw_light({});
            }
        }
        if (knobs.tick("lamps are mirrored", lamps_mirrored_)) {
            host_.painter().mirror_lamps(lamps_mirrored_);
        }
        if (knobs.press("usual light")) {
            light_as_usual();
            changed = false;
        }
        if (changed) {
            constexpr float kRadians = std::numbers::pi_v<float> / 180;
            const float flat = std::cos(light_.height * kRadians);
            Daylight day = daylight_at(unit({flat * std::sin(light_.round * kRadians), std::sin(light_.height * kRadians), flat * std::cos(light_.round * kRadians)}));
            day.sun_light = day.sun_light * light_.sun;
            day.exposure *= light_.eye;
            use_light(day, options_.is_test());
            light_changed_ = true;
        }
        knobs.heading("Sound");
        if (knobs.slide("loudness", loudness_, 0, 1.5F)) {
            set_loudness();
        }
        scene_->knobs(knobs);
        if (!options_.is_test()) {  // they are never the same twice
            knobs.heading("This computer");
            knobs.tick("show its numbers", shows_live_);
            if (shows_live_) {
                live_.fill(knobs, host_);
            }
        }
    });
}

void Lab::step(const Actions& actions) {
    // Here and not in frame(), so that a recording of the steps knows it.
    if (actions.was_pressed(Action::seat) && scene_->seat(1)) {
        takes_part_ = !takes_part_;
    }
    if (takes_part_) {
        scene_->steer(actions, actions.is_held(Action::rise), actions.is_held(Action::sink));
    }
    scene_->step();
    ++steps_;
    steps_wanted_ = std::max(steps_wanted_ - 1, 0);
    if (options_.is_test()) {
        if (const std::string wrong = scene_->wrong(); !wrong.empty()) {
            throw std::runtime_error(std::format("{}, step {}: {}", scenes()[chosen_]->name, steps_, wrong));
        }
    }
}

void Lab::draw(Picture& picture, double share) {
    if (const std::optional<View> seat = takes_part_ ? scene_->seat(share) : std::nullopt) {  // it stays there when one gets out
        flight_.eye = seat->from, flight_.gaze = Gaze::towards(seat->from, seat->to), flight_.velocity = {};
    }
    picture.camera = flight_.gaze.camera(flight_.eye, kAngle, picture.width, picture.height);
    host_.mixer().listen({.at = flight_.eye, .right = picture.camera.right, .ahead = picture.camera.forward, .velocity = {}});
    picture.casters.items.clear();  // a scene is so small that all of it can be listed anew for each picture
    scene_->draw(picture, share);
    follow_light();
    for (const DebugLine& line : probe_lines_.lines()) {
        picture.lines.line(line.from, line.to, line.colour, line.through_walls);
    }
    if (options_.is_test() ? options_.words : shows_words_) {
        write(picture.flat, picture.width, picture.height);
    }
}

void Lab::write(Flat& flat, int width, int height) const {
    constexpr Colour kPlain{235, 235, 235}, kFaint{170, 175, 180}, kChosen{255, 220, 0}, kPanel{20, 26, 32, 170};
    const int size = std::max(1, (height + 360) / 540), line = kLineStep * size, edge = 5 * size;  // 2 at 720 and 1080 lines
    // Above, only the names. What to look at stands below, and both leave the middle free.
    int widest = 0, y = edge;
    for (const SceneEntry* scene : scenes()) {
        widest = std::max(widest, text_width("0 " + std::string(scene->name), size));
    }
    flat.box(0, 0, widest + 2 * edge, static_cast<int>(scenes().size()) * line + edge, kPanel);
    for (std::size_t i = 0; i < scenes().size(); ++i) {
        flat.text(edge, y, size, std::format("{} {}", i + 1, scenes()[i]->name), i == chosen_ ? kChosen : kFaint);
        y += line;
    }
    std::string words(scenes()[chosen_]->look_at);
    words += shows_keys_ ? "\nNumber, N or wheel: scene   R: from the start   P: stand still   O: one step   , and .: slower, faster   M: sound   F3: no words   Tab: knobs\nW A S D, Space, Ctrl: fly   Click: look round   Esc: mouse free, then leave   " : "\nF1: keys   Tab: knobs   ";
    words = wrapped(words + std::format("{} steps{}{}", steps_, pace_ == kUsualPace ? "" : std::format(", {} times as fast as usual", pace()), paused_ ? ", standing still" : ""), size, width - 2 * edge);
    const int top = height - edge - text_height(words, size);
    flat.box(0, top - edge, text_width(words, size) + 2 * edge, height - top + edge, kPanel);
    flat.text(edge, top, size, words, kPlain);
}

void Lab::finish_test() {
    std::println("{} after {} steps: {:016x}", scenes()[chosen_]->name, steps_, scene_->state());
    host_.take_picture([this](int width, int height, std::span<const std::uint8_t> rgb) {
        save_ppm(options_.picture, {width, height, {rgb.begin(), rgb.end()}});
        const PlainPicture small = made_small({width, height, {rgb.begin(), rgb.end()}});
        if (!options_.approve.empty()) {
            save_ppm(options_.approve, small);
        }
        if (!options_.like.empty()) {
            if (const std::string why = differences(small, load_ppm(options_.like)); !why.empty()) {
                throw std::runtime_error(std::format("{} is not like {}: {}", options_.picture.string(), options_.like.string(), why));
            }
            std::println("like {}", options_.like.string());
        }
    });
    host_.leave(0, Leave::now);
}

}  // namespace lab
