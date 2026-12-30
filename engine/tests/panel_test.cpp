// The panel for developers' tools: a mouse played by the test turns its knobs, what is meant for it never reaches the game, and without it
// a picture is what it always was. And another sun, which its knobs can ask for, is as if it had been there from the start.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <print>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/card/card_panel.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/panel/panel.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/shape.hpp"

using namespace engine;

namespace {

constexpr int kWidth = 640, kHeight = 360;
using Rgb = std::vector<std::uint8_t>;

struct Table {  // three balls on a slab
    Table(Card& card, const Daylight& day) : painter(card, kWidth, kHeight, 1, day), one(painter.keep_shape(ball(32))) {
        painter.draw_shadows(ShadowQuality::normal);
        for (int i = 0; i < 3; ++i) {
            things.push_back({placement(Transform{{-2.5 + 2.5 * i, 1, 0}, {}}, eye), {.red = 0.6F, .green = 0.2F, .blue = 0.1F, .rough = 0.5F * static_cast<float>(i), .metal = 0}});
        }
        things.push_back({sized(placement(Transform{{0, -0.3, 0}, {}}, eye), {8, 0.3F, 8}), {.red = 0.5F, .green = 0.5F, .blue = 0.5F, .rough = 1, .metal = 0}});
    }
    Rgb picture() {
        const std::array<ShapeGroup, 1> groups{{{.shape = one, .things = things}}};
        painter.place_shapes(groups);
        painter.draw(Camera::looking(eye, {0, 0.5, 0}, 60, kWidth, kHeight), {});
        return painter.rgb();
    }
    Place eye{0, 6, 9};
    CardPainter painter;
    ShapeHandle one;
    std::vector<ShapeThing> things;
};

void mouse(Uint32 type, float x, float y) {
    int count = 0;
    SDL_Window** const all = SDL_GetWindows(&count);
    SDL_Event event{};
    event.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.windowID = SDL_GetWindowID(all[0]);
        event.motion.x = x;
        event.motion.y = y;
    } else {
        event.button.windowID = SDL_GetWindowID(all[0]);
        event.button.button = SDL_BUTTON_LEFT;
        event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.x = x;
        event.button.y = y;
    }
    SDL_free(all);
    CHECK(SDL_PushEvent(&event));
}

void test_knobs(Card& card) {
    Table table(card, afternoon());
    SdlWindow window(card, table.painter, "test", kWidth, kHeight);
    const Rgb plain = table.picture();
    const std::unique_ptr<CardPanel> panel = open_panel(card, table.painter, window);
    CHECK(throws<std::logic_error>([&] { (void)open_panel(card, table.painter, window); }));
    CHECK(table.picture() == plain);  // there, but nobody shows it

    float turned = 0.5F;
    int changes = 0;
    const auto show = [&] {
        panel->show("Test", [&](Knobs& knobs) { changes += knobs.slide("knob", turned, 0, 1) ? 1 : 0; });
        return table.picture();
    };
    // One frame of a game: what the mouse did, then the picture. True if the game heard of a click.
    const auto frame = [&] {
        const bool heard = window.read_actions(0.016).menu.clicked;
        show();
        return heard;
    };
    show();
    const Rgb with = show();
    std::size_t covered = 0;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        covered += plain[i] != with[i] ? 1 : 0;
    }
    CHECK(covered > 5000 && covered < plain.size() / 4);
    // What is only to be looked at is seen as well: a line of words, and a curve of which the higher one covers more.
    const auto bright = [&](float value) {
        const std::array<float, 3> values{value, value, value};
        const auto fill = [&](Knobs& knobs) { knobs.say("frames", "60 a second"), knobs.graph("a frame", values, 1); };
        panel->show("Seen", fill), table.picture();  // the first time it does not know its size yet
        panel->show("Seen", fill);
        const Rgb seen = table.picture();
        return std::ranges::count_if(seen, [](std::uint8_t light) { return light > 170; });
    };
    CHECK(bright(0.9F) > bright(0.1F) + 3000);

    // Somewhere down there lies the knob; its left end is 0 and its right end 1.
    const float left = kWidth - 170;
    bool found = false;
    for (float y = 34; y < 120 && !found; y += 5) {  // below the title: two clicks there would fold the panel up
        mouse(SDL_EVENT_MOUSE_MOTION, left, y);
        frame();
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, left, y);
        const bool heard = frame();
        frame();
        found = changes > 0;
        if (found) {
            CHECK(!heard);
            const float before = turned;
            mouse(SDL_EVENT_MOUSE_MOTION, left + 40, y);
            frame();
            CHECK(turned > before + 0.1F);
        }
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, left + 40, y);
        frame();
    }
    std::println("the knob was turned {} times, to {:.2f}", changes, turned);
    CHECK(found);

    // Beside the panel the game hears everything, and so it does once the panel is gone.
    mouse(SDL_EVENT_MOUSE_MOTION, 50, 300);
    frame();
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, 50, 300);
    CHECK(frame());
    mouse(SDL_EVENT_MOUSE_BUTTON_UP, 50, 300);
    frame();
    mouse(SDL_EVENT_MOUSE_MOTION, left, 40);
    frame();
    CHECK(table.picture() == plain);
    mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, left, 40);
    CHECK(window.read_actions(0.016).menu.clicked);
    CHECK(!std::filesystem::exists("imgui.ini"));
}

void test_another_sun(Card& card) {
    const Stopwatch watch;
    const Daylight evening = daylight_at(unit({-0.9F, 0.35F, 0.3F}));
    const double seconds = watch.seconds();
    Table from_the_start(card, evening), changed(card, afternoon());
    const Rgb before = changed.picture(), wanted = from_the_start.picture();
    changed.painter.use_daylight(evening);
    const Rgb now = changed.picture();
    CHECK(before != wanted && now == wanted);
    std::println("another sun: {:.1f} ms to work it out, and the same picture as if it had always been there", seconds * 1000);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return 77;
    }
    keep_driver_loaded();
    test_another_sun(*card);
    test_knobs(*card);
}
