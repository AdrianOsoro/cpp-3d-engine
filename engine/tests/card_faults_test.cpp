// A graphics card that is not there, runs out of memory or is lost in the middle of the game. Whatever happens, the program
// goes on or ends with a sentence; it never crashes and never waits for ever.
//
//   nowhere     true: this program starts itself where there is no driver, no Vulkan and no desktop
//   sizes       true: windows of all sizes, one after another
//   full        simulated: the card has room for a few large buffers and no more
//   once_1..3   simulated: every single thing that SDL is asked for is refused, each in a game of its own
//   for_ever    simulated: and everything after it, as when the card is lost
//   sky         simulated: the clouds and the glow are refused, and the picture stays as it was
//   shadows     simulated: the maps of the shadows are refused, or a picture in which some are drawn, and no shadow lies wrong
//   water       simulated: the water is refused, or a picture with it, and where none is in view nothing is asked for it
//   smooth      simulated: what smooths edges over time is refused, or a picture that it should mix in, and no picture is wrong afterwards
//   news        simulated: a picture is refused that takes news along: a mesh, a changed shape, light, letters. The next one has them
//   watch       simulated: the threads that measure how long the card takes never hear from it
//
// tests/refusing_card.hpp makes SDL refuse.
#include <SDL3/SDL.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <print>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/sdl_window.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/refusing_card.hpp"
#include "engine/tests/waves.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/lit_cells.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;

struct Played {
    int without_room = 0;          // meshes
    double seconds_until_done = 0;  // what the watch says at the end
};

// Opens everything, draws, writes, resizes, enlarges, reads back and closes.
Played short_game(bool with_lines = true) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        CHECK(why.size() > 10);
        throw std::runtime_error(why);
    }
    keep_driver_loaded();  // while it is open: afterwards nobody knows its name
    CardPainter painter(*card, 200, 120, 4);
    SdlWindow window(*card, painter, "faults", 200, 120);
    painter.use_materials(kMaterials);
    painter.draw_glow(true);
    painter.draw_shadows(ShadowQuality::normal);
    painter.use_waters(std::vector<Water>(2));
    static const Mesh large = a_mesh(32), small = a_mesh(3);
    std::vector<DrawItem> items;
    Played out;
    DebugLines lines;
    for (int frame = 0; frame < 6; ++frame) {
        window.read_actions(0.01);
        for (const Mesh* mesh : {&large, &small}) {
            try {
                items.push_back({painter.keep(*mesh), {frame * 40.0, 0, 0}});
            } catch (const NoRoom&) {
                ++out.without_room;  // the game goes on without it
            }
        }
        if (frame == 3 && !items.empty()) {
            painter.forget(items.front().mesh);
            items.erase(items.begin());
        }
        if (frame == 2) {
            painter.resize(160, 90);
        } else if (frame == 4) {
            painter.draw_share(0.67);
        }
        Flat flat;
        flat.text(4, 4, 1, frame % 2 == 0 ? "a line" : "a longer line", {240, 240, 240});
        painter.put_on_top(flat);
        painter.show_edges(BoxEdges{{0, 0, 0}, {1, 1, 1}});
        if (with_lines && (frame == 1 || frame == 4)) {  // the second time more than the memory of the first can hold
            for (int i = 0; i < (frame == 1 ? 10 : 2000); ++i) {
                lines.line({i * 0.01, 0, 0}, {i * 0.01, 5, 0}, {255, 0, 0});
            }
            painter.show_lines(lines);
        }
        painter.throw_shadows(items, items);
        painter.lay_waters(std::vector<WaterSurface>{{{-50, 1, -50}, {0, 0, 100}, {100, 0, 0}, 2}}, frame);
        painter.draw(Camera::looking({10, 20, -30}, {40, 0, 20}, 80, painter.width(), painter.height()), items);
        window.show();
    }
    CHECK(painter.rgb().size() == 160U * 90 * 3);
    card->wait();
    out.seconds_until_done = painter.seconds_until_done();
    return out;
}

// Refuses the calls first, first + step, ... of a short game, each in a game of its own: only that one, or all from there on.
int test_refusals(bool ever, int first, int step) {
    Stopwatch watch;
    try {
        CHECK(short_game().without_room == 0);
    } catch (const std::runtime_error& error) {
        std::println("skipped: {}", error.what());
        return kSkipped;
    }
    const int all = calls;
    calls = 0;
    short_game(false);
    std::println("without debug lines {} times", calls);
    CHECK(all >= calls + 4 + 4);  // two buffers for them, made twice, and in four pictures at least a way to the card
    std::println("a short game asks SDL {} times for something that can fail; it takes {:.0f} ms", all, watch.milliseconds());
    CHECK(all > 60);
#if defined(__SANITIZE_ADDRESS__)
    step *= 5;  // each game takes many times as long
#endif
    int went_on = 0, ended = 0;
    std::vector<std::string> sentences;
    for (int at = first; at < all; at += step) {
        fail_at = at;
        for_ever = ever;
        calls = 0;
        watch_refused = false;
        meshes_refused = false;
        watch.restart();
        std::string sentence;
        int without_room = 0;
        try {
            without_room = short_game().without_room;
        } catch (const std::exception& error) {
            sentence = error.what();
            CHECK(sentence.size() > 15);
            CHECK(sentence.contains("the test refuses") || sentence.contains(last_refused));  // the true reason, not a later one
            if (!std::ranges::contains(sentences, sentence)) {
                sentences.push_back(sentence);
            }
        }
        ++(sentence.empty() ? went_on : ended);
        if (meshes_refused && !ever) {
            CHECK(sentence.empty() && without_room == 1);  // room for meshes is the one thing a game can do without
        }
        CHECK(watch.seconds() < 60);
    }
    fail_at = -1;
    watch_refused = false;
    calls = 0;
    std::ranges::for_each(sentences, [](const std::string& sentence) { std::println("  {}", sentence); });
    std::println("{} games ended with a sentence, {} went on", ended, went_on);
    CHECK(ended > 5);
    CHECK(short_game().without_room == 0);  // nothing is left broken
    return 0;
}

// Only the numbers are missing then: nobody waits for them, and the game goes on.
int test_watch() {
    try {
        const double seconds = short_game().seconds_until_done;
        std::println("{} questions of the threads that watch; the last picture took {:.2f} ms", watch_calls.load(), seconds * 1000);
        CHECK(watch_calls > 0);
    } catch (const std::runtime_error& error) {
        std::println("skipped: {}", error.what());
        return kSkipped;
    }
    watch_calls = 0;
    watch_refused = true;
    const Played played = short_game();
    CHECK(watch_calls > 0 && played.without_room == 0 && played.seconds_until_done == 0);
    return 0;
}

// The card has room for two large buffers and no more. The meshes in them go on being drawn, the next one is refused, and once
// one has been given back there is room again.
int test_full() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 200, 120, 4);
    painter.use_materials(kMaterials);
    const Mesh mesh = a_mesh(32);
    const Camera camera = Camera::looking({10, 20, -30}, {10, 0, 10}, 80, 200, 120);
    const MeshHandle first = painter.keep(mesh);
    std::vector<DrawItem> items{{first, {0, 0, 0}}};
    painter.draw(camera, items);
    const std::vector<std::uint8_t> before = painter.rgb();

    large_left = 1;
    std::vector<MeshHandle> more;
    const auto is_full = [&] { return throws<NoRoom>([&] { more.push_back(painter.keep(mesh)); }); };
    while (!is_full()) {
        CHECK(more.size() < 1'000'000);
    }
    std::println("{} meshes, {} MB on the card, and then no room", more.size() + 1, painter.numbers().reserved_bytes >> 20);
    CHECK(more.size() > 1000 && painter.numbers().reserved_bytes == 2 * std::size_t{kLarge});
    const std::size_t bytes = painter.numbers().mesh_bytes, of_one = bytes / (more.size() + 1);
    CHECK(painter.numbers().reserved_bytes - bytes < 2 * of_one);  // so many as there is room for: in neither buffer another one fits
    for (int i = 0; i < 100; ++i) {
        CHECK(is_full());  // asking again costs no room and breaks nothing
    }
    CHECK(painter.numbers().mesh_bytes == bytes);
    painter.draw(camera, items);
    CHECK(painter.rgb() == before);

    painter.forget(more.back());
    more.pop_back();
    CHECK(!is_full() && is_full());
    items.front().mesh = more.back();  // the one that came last shows the same as the first
    painter.draw(camera, items);
    CHECK(painter.rgb() == before);
    large_left = -1;
    CHECK(!is_full());  // and a card with more room is asked again

    // Whatever was kept comes back whole.
    for (const MeshHandle one : more) {
        painter.forget(one);
    }
    painter.forget(first);
    CHECK(painter.numbers().mesh_bytes == 0 && painter.numbers().reserved_bytes == 0);
    return 0;
}

// While the clouds are made the card is asked some two hundred times. Wherever it refuses, the sky that was there before must still be
// whole, and the next try may succeed. The same for the glow.
int test_sky() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 200, 120, 1);
    const auto picture = [&] {
        painter.draw(Camera::looking({}, {-0.5, 0.4, -0.6}, 80, 200, 120), {});
        return painter.rgb();
    };
    const std::vector<std::uint8_t> plain = picture();
    for (const bool clouds : {true, false}) {
        const auto use = [&](bool wanted) { clouds ? painter.draw_clouds(wanted) : painter.draw_glow(wanted); };
        calls = 0;
        use(true);
        const int all = calls;
        const std::vector<std::uint8_t> right = picture();
        CHECK(all > 5 && right != plain);
        use(false);
        CHECK(picture() == plain);
        int refused = 0;
        for (int at = 0; at < all; at += at < 20 || at > all - 10 ? 1 : 17) {  // in between lies one piece of the clouds like the other
            calls = 0;
            fail_at = at;
            CHECK(throws<std::runtime_error>([&] { use(true); }));
            fail_at = -1;
            CHECK(picture() == plain);
            ++refused;
        }
        use(true);
        CHECK(picture() == right);
        use(false);
        std::println("{}: {} of {} calls refused, and the sky stayed whole", clouds ? "clouds" : "glow", refused, all);
    }
    // Little by little the card may refuse a piece in the middle of the game. That picture fails; the next goes on with the same piece.
    painter.draw_clouds(true);
    const std::vector<std::uint8_t> right = picture();
    painter.draw_clouds(false);
    painter.draw_clouds(true, Clouds::little_by_little);
    int refused = 0;
    for (int i = 0; !painter.sky_ready(); ++i) {
        CHECK(i < 1000);
        if (i % 13 == 5) {
            calls = 0;
            fail_at = refused % 3;
            CHECK(throws<std::runtime_error>(picture));
            fail_at = -1;
            ++refused;
        }
        picture();
    }
    CHECK(refused > 10 && picture() == right);
    std::println("little by little: {} pictures refused, and the clouds are the same in the end", refused);
    return 0;
}

// The shadow maps are drawn once and used for many pictures. So one that the card never drew must not count as drawn, and while it has no
// room for finer ones the old ones stay.
int test_shadows() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 200, 120, 1);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> land{{painter.keep(a_mesh(32)), {0, 0, 0}}, {painter.keep(a_mesh(32)), {32, 0, 0}}};
    std::vector<DrawItem> casters = land;
    for (int i = 0; i < 4; ++i) {  // they hang in the air and are not seen themselves
        casters.push_back({painter.keep(a_mesh(4)), {i * 9.0, 12, i * 7.0}});
    }
    const std::vector<DrawItem> moving{{casters.back().mesh, {4, 9, 6}}, {casters.back().mesh, {38, 9, 9}}};
    const auto picture_from = [&](double x) {
        painter.throw_shadows(casters, casters);
        painter.throw_moving_shadows(moving);
        painter.draw(Camera::looking({x, 15, -8}, {x + 6, 0, 14}, 80, 200, 120), land);
        return painter.rgb();
    };
    const std::vector<std::uint8_t> plain = picture_from(2);

    // Switching them on, and to finer ones.
    std::vector<std::uint8_t> normal;
    for (const ShadowQuality quality : {ShadowQuality::normal, ShadowQuality::fine}) {
        const std::vector<std::uint8_t> before = picture_from(2);
        const std::size_t bytes = painter.numbers().shadow_bytes;
        for (int at = 0; at < 2; ++at) {  // the maps of the land, and those of what moves
            calls = 0;
            fail_at = at;
            CHECK(throws<std::runtime_error>([&] { painter.draw_shadows(quality); }));
            fail_at = -1;
            CHECK(picture_from(2) == before && painter.numbers().shadow_bytes == bytes && painter.numbers().shadow_maps == 0);  // not even drawn anew
        }
        painter.draw_shadows(quality);
        CHECK(picture_from(2) != plain && painter.numbers().shadow_bytes > bytes && painter.numbers().shadow_maps == 4);
        normal = quality == ShadowQuality::normal ? picture_from(2) : normal;
    }
    painter.draw_shadows(ShadowQuality::normal);
    CHECK(picture_from(2) == normal);

    // From a place so far away that all maps must move. That picture is refused at each call in turn, and may have been drawn all the
    // same: the card says no after the work is handed in. Whoever looks next, from there or from the old place, sees the right shadows.
    const auto anew = [&](double x) {
        painter.draw_shadows(ShadowQuality::off);
        painter.draw_shadows(ShadowQuality::normal);
        return picture_from(x);
    };
    const std::vector<std::uint8_t> there = anew(30), here = anew(2);
    CHECK(there != here);
    calls = 0;
    painter.throw_shadows(casters, casters);
    painter.draw(Camera::looking({30, 15, -8}, {36, 0, 14}, 80, 200, 120), land);
    const int all = calls;
    CHECK(painter.numbers().shadow_maps > 0 && all > 4);
    for (const double next : {30.0, 2.0}) {
        for (int at = 0; at < all; ++at) {
            CHECK(anew(2) == here);
            calls = 0;
            fail_at = at;
            CHECK(throws<std::runtime_error>([&] { painter.draw(Camera::looking({30, 15, -8}, {36, 0, 14}, 80, 200, 120), land); }));
            fail_at = -1;
            CHECK(picture_from(next) == (next == 30 ? there : here));
        }
    }
    std::println("shadows: a picture asks the card {} times; refused at any of them, no shadow lies wrong afterwards", all);

    painter.throw_moving_shadows({});  // from here on a picture without any triangles for shadows means that all maps are ready

    // More land than the lists have held so far, at the moment when there is no room for longer ones.
    std::vector<DrawItem> many = casters;
    for (int i = 0; i < 6000; ++i) {
        many.push_back({casters.back().mesh, {i % 80 * 5.0, 12, i / 80 * 5.0}});
    }
    painter.throw_shadows(many, many);
    const auto draw = [&] { painter.draw(Camera::looking({2, 15, -8}, {8, 0, 14}, 80, 200, 120), land); };
    for (int i = 0; i < 40; ++i) {  // until each map had its turn
        draw();
    }
    const std::vector<std::uint8_t> right = painter.rgb();
    int refused = 0;
    for (int at = 0; at < all + 3; ++at) {
        CardPainter other(*card, 200, 120, 1);
        other.use_materials(kMaterials);
        std::vector<DrawItem> own = many;
        const MeshHandle large = other.keep(a_mesh(32)), small = other.keep(a_mesh(4));
        for (std::size_t i = 0; i < own.size(); ++i) {
            own[i].mesh = i < 2 ? large : small;
        }
        const auto look = [&] { other.draw(Camera::looking({2, 15, -8}, {8, 0, 14}, 80, 200, 120), std::span(own).first(2)); };
        look();
        other.draw_shadows(ShadowQuality::normal);
        other.throw_shadows(own, own);
        calls = 0;
        fail_at = at;
        refused += throws<std::runtime_error>(look) ? 1 : 0;
        fail_at = -1;
        look();
        CHECK(other.rgb() == right);
    }
    std::println("with {} casters {} pictures refused, and the next one was right", many.size(), refused);
    CHECK(refused > 5);

    // In the middle of a map that is drawn in portions: the picture that begins it, one of the next, and one so late that others follow.
    std::vector<DrawItem> wide = many;
    for (int i = 0; i < 1500; ++i) {
        wide.push_back({land[0].mesh, {i % 40 * 32.0 - 640, 40, i / 40 * 32.0 - 600}});
    }
    const auto to_the_end = [&] {
        for (int i = 0; i < 60; ++i) {
            draw();
        }
        CHECK(painter.numbers().shadow_triangles == 0);
        return painter.rgb();
    };
    painter.throw_shadows(wide, wide);
    const std::vector<std::uint8_t> under_them = to_the_end();
    CHECK(under_them != right);
    for (const int portions : {0, 1, 4}) {
        for (int at = 0; at < all; ++at) {
            painter.throw_shadows(many, many);
            to_the_end();
            painter.throw_shadows(wide, wide);
            for (int i = 0; i < portions; ++i) {
                draw();
            }
            calls = 0;
            fail_at = at;
            CHECK(throws<std::runtime_error>(draw) || calls <= at);  // or it asked less often than that
            fail_at = -1;
            CHECK(to_the_end() == under_them);
        }
    }
    return 0;
}

// Water may be refused when a game first says what it is, and in each picture. And a painter that knows of water, but has none in view,
// asks the card for exactly as much as one that does not.
int test_water() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 200, 120, 4);
    painter.use_materials(kMaterials);
    painter.draw_clouds(true);  // so that there is something to mirror
    const std::vector<DrawItem> land{{painter.keep(a_mesh(32)), {0, 0, 0}}};
    const std::vector<WaterSurface> lake{{{-60, 33, -60}, {0, 0, 120}, {120, 0, 0}, 1}}, behind{{{-60, 33, -160}, {0, 0, 60}, {120, 0, 0}, 1}};
    const std::vector<Water> waters{{.sees = 3}};
    const auto draw = [&](const std::vector<WaterSurface>& surfaces) {
        painter.lay_waters(surfaces, 7);
        painter.draw(Camera::looking({2, 42, -8}, {8, 30, 14}, 80, painter.width(), painter.height()), land);
    };
    const auto picture = [&](const std::vector<WaterSurface>& surfaces) {
        draw(surfaces);
        return painter.rgb();
    };
    const auto calls_for = [&](const std::vector<WaterSurface>& surfaces) {
        draw(surfaces);
        calls = 0;
        draw(surfaces);
        return calls;
    };
    const std::vector<std::uint8_t> plain = picture(lake);
    const int without = calls_for({});
    const std::size_t draws = painter.numbers().calls, commands = painter.numbers().commands;

    calls = 0;
    painter.use_waters(waters);
    const int to_use = calls;
    const std::vector<std::uint8_t> right = picture(lake);
    CHECK(to_use > 10 && right != plain);
    painter.use_waters({});
    for (int at = 0; at < to_use; ++at) {
        calls = 0;
        fail_at = at;
        CHECK(throws<std::runtime_error>([&] { painter.use_waters(waters); }));
        fail_at = -1;
        CHECK(picture(lake) == plain);
    }
    painter.use_waters(waters);
    CHECK(picture(lake) == right);

    CHECK(calls_for(behind) == without && painter.numbers().calls == draws && painter.numbers().commands == commands);
    CHECK(picture(behind) == picture({}));
    const int with = calls_for(lake);
    std::println("water: {} calls to begin with it, then {} for a picture with it in view and {} without", to_use, with, without);
    CHECK(with > without && with <= without + 3);

    // In the first picture with water the clouds are copied as well. Refused at any call, the next one is right.
    for (int at = 0; at <= with; ++at) {
        painter.use_waters({});
        painter.use_waters(waters);
        calls = 0;
        fail_at = at;
        const bool refused = throws<std::runtime_error>([&] { draw(lake); });
        fail_at = -1;
        CHECK(refused || calls <= at);
        CHECK(picture(lake) == right);
    }

    // Another size, and no room for it.
    calls = 0;
    painter.resize(160, 90);
    const int to_resize = calls;
    const std::vector<std::uint8_t> smaller = picture(lake);
    for (int at = 0; at < to_resize; ++at) {
        calls = 0;
        fail_at = at;
        CHECK(throws<std::runtime_error>([&] { painter.resize(200, 120); }));
        fail_at = -1;
        CHECK(throws<std::logic_error>([&] { draw(lake); }));  // says so, and does not crash
        painter.resize(160, 90);
        CHECK(picture(lake) == smaller);
    }
    return 0;
}

// What was seen before is mixed into each picture, so one that the card never drew must not count as seen.
int test_smooth() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    const std::vector<Mesh> meshes{a_mesh(32), a_mesh(4)};
    std::vector<DrawItem> items;
    const auto fill = [&](CardPainter& painter) {
        painter.use_materials(kMaterials);
        items = {{painter.keep(meshes[0]), {0, 0, 0}}, {painter.keep(meshes[1]), {12, 9, 4}}};
    };
    CardPainter painter(*card, 200, 120, 4);
    fill(painter);
    const auto draw = [&](CardPainter& with, double x) { with.draw(Camera::looking({x, 15, -8}, {x + 6, 0, 14}, 80, 200, 120), items); };
    const auto picture_from = [&](double x) {
        draw(painter, x);
        return painter.rgb();
    };
    const std::vector<std::uint8_t> with_samples = picture_from(2);

    // Switched on and off, each time with every call refused in turn: then all is as before.
    for (const bool wanted : {true, false}) {
        painter.smooth_over_time(!wanted);
        const std::vector<std::uint8_t> before = picture_from(2);
        painter.smooth_over_time(wanted);
        calls = 0;
        painter.smooth_over_time(!wanted);
        painter.smooth_over_time(wanted);
        const int all = calls;
        painter.smooth_over_time(!wanted);
        int refused = 0;
        for (int at = 0; at < all; ++at) {
            calls = 0;
            fail_at = at;
            const bool said_no = throws<std::runtime_error>([&] { painter.smooth_over_time(wanted); });
            fail_at = -1;
            CHECK(painter.smooths_over_time() == (said_no ? !wanted : wanted));
            refused += said_no ? 1 : 0;
            painter.smooth_over_time(!wanted);
            painter.forget_pictures();
            CHECK(picture_from(2) == before);
        }
        std::println("smoothing over time switched {}: refused at {} calls, and all stayed as it was", wanted ? "on" : "off", refused);
        CHECK(refused > 10);
    }
    painter.smooth_over_time(false);
    CHECK(picture_from(2) == with_samples);

    // A picture that is refused, at each call in turn. The one after it begins anew: nobody knows what the card has done of the last one.
    painter.smooth_over_time(true);
    const std::vector<std::uint8_t> first = picture_from(3);
    for (int i = 0; i < 5; ++i) {
        picture_from(3);
    }
    CHECK(picture_from(3) != first);
    calls = 0;
    draw(painter, 3);
    const int all = calls;
    CHECK(all > 4);
    for (int at = 0; at < all; ++at) {
        picture_from(2.8);
        picture_from(2.9);
        calls = 0;
        fail_at = at;
        CHECK(throws<std::runtime_error>([&] { draw(painter, 3); }));
        fail_at = -1;
        CHECK(picture_from(3) == first);
    }
    std::println("a picture asks the card {} times; refused at any of them, the next one is right", all);

    // The first picture with things that move needs room for where they were. That is refused as well, in a painter that has none yet.
    const auto with_things = [&](CardPainter& with, double x) {
        std::vector<DrawItem> all_items = items;
        all_items.back().thing = 1;
        all_items.back().corner.x += x;
        with.draw(Camera::looking({2, 15, -8}, {8, 0, 14}, 80, 200, 120), all_items);
    };
    std::vector<std::uint8_t> right;
    int asked = 1, refused = 0;
    for (int at = -1; at < asked; ++at) {
        CardPainter fresh(*card, 200, 120, 4);
        fill(fresh);
        draw(fresh, 2);  // so that the meshes are there, and the pictures below ask for nothing but what the things need
        fresh.smooth_over_time(true);
        if (at < 0) {
            calls = 0;
            with_things(fresh, 0);
            asked = calls;
            right = fresh.rgb();
            continue;
        }
        calls = 0;
        fail_at = at;
        refused += throws<std::runtime_error>([&] { with_things(fresh, 0); }) ? 1 : 0;
        fail_at = -1;
        with_things(fresh, 0);
        CHECK(fresh.rgb() == right && fresh.numbers().things_begun_anew == 1);
        with_things(fresh, 0.1);
        CHECK(fresh.numbers().things_seen_before == 1);
    }
    std::println("a first picture with things asks {} times, {} of them can be refused", asked, refused);
    CHECK(refused > all);

    // Refused while the card is still at work on the picture before: only then would SDL give a painter a second set of pictures to draw
    // into, and one that is not ready if the work is cancelled. Nothing is wrong to see then, but Vulkan's checks tell.
    for (int at = 0; at < all; ++at) {
        CardPainter busy(*card, 1600, 1000, 1);
        fill(busy);
        busy.smooth_over_time(true);
        draw(busy, 3);
        calls = 0;
        fail_at = at;
        throws<std::runtime_error>([&] { draw(busy, 3); });
        fail_at = -1;
        for (int i = 0; i < 3; ++i) {
            draw(busy, 3);
        }
        busy.rgb();
    }
    return 0;
}

// What a game says once goes to the card with the next picture. If that one is called off, it goes with the one after it.
int test_news() {
    setenv("ACO_DEBUG", "force-waitcnt", 1);  // as in card_views_test.cpp: without it mirrors change from run to run on AMD cards
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    enum News : std::uint8_t { mesh, another_mesh, shape, thrown_light, light_of_cells, letters, surroundings, all_of_them };
    constexpr std::array<const char*, all_of_them> kNames{"a mesh", "a mesh, and another one after that", "a changed shape", "thrown light", "light of cells", "letters", "surroundings"};
    // Two of each, which take turns: whenever a picture is refused there has just been the other one.
    const Shape round = ball(16);
    std::array<std::vector<ShapeCorner>, 2> corners{round.corners, round.corners};
    std::ranges::for_each(corners[1], [](ShapeCorner& corner) { corner.at.y *= 0.3F; });
    std::vector<LitTexels> lit(2);
    for (std::size_t i = 0; i < lit[0].size(); ++i) {  // see LitTexels: the sky's level, what glows, and that it is open
        lit[0][i] = static_cast<std::uint8_t>(i % 4 == 2 ? 255 : i % 4 == 1 ? 200 : 30);
        lit[1][i] = static_cast<std::uint8_t>(i % 4 == 2 ? 255 : 90);
    }
    std::array<std::vector<Probe>, 2> probes{std::vector<Probe>(8), std::vector<Probe>(8)};
    for (const std::size_t which : {0U, 1U}) {
        std::ranges::for_each(probes[which], [&](Probe& one) { one.light.fill(which == 0 ? Vec3{0.5F, 0.1F, 0.1F} : Vec3{0.1F, 0.1F, 0.5F}), one.counts = 1; });
    }

    int wrong = 0;
    for (std::size_t news = 0; news < all_of_them; ++news) {
        CardPainter painter(*card, 200, 120, 1);
        painter.use_materials(kMaterials);
        std::vector<DrawItem> items{{painter.keep(a_mesh(16)), {0, 0, 0}}};
        const ShapeHandle kept = painter.keep_shape(round);
        const std::array<ShapeThing, 2> things{ShapeThing{.at = placement(Local{{-1, -3, 9}, {}}), .surface = {}}, ShapeThing{.at = placement(Local{{2, -3, 9}, {}}), .surface = {.rough = 0.05F, .metal = 1}}};
        const std::array<ShapeGroup, 2> groups{ShapeGroup{.shape = kept, .things = std::span(things).first(1), .surrounds = true}, ShapeGroup{.shape = kept, .things = std::span(things).last(1)}};
        const auto draw = [&] {
            painter.place_shapes(groups);
            painter.draw(Camera::looking({8, 12, -12}, {8, 8, 0}, 80, 200, 120), items);
        };
        const auto tell = [&](std::size_t which) {
            switch (static_cast<News>(news)) {
                case mesh:
                case another_mesh:
                    for (; items.size() > 1; items.pop_back()) {
                        painter.forget(items.back().mesh);
                    }
                    items.push_back({painter.keep(a_mesh(which == 0 ? 9 : 6)), {0, 6, 0}});
                    break;
                case shape: painter.change_shape(kept, corners.at(which)); break;
                case thrown_light: painter.throw_light({{.low = {-20, -20, -20}, .counts = {2, 2, 2}, .apart = 60}, probes.at(which)}); break;
                case light_of_cells: {
                    std::vector<LitSection> changed;  // all round the mesh: near its edges a box gives no light, see LitCells
                    for (int i = 0; i < 8; ++i) {
                        changed.push_back({{(i & 1) - 1, (i >> 1 & 1) - 1, (i >> 2) - 1}, &lit.at(which)});
                    }
                    painter.light_cells({.low = {-1, -1, -1}, .sections = {2, 2, 2}, .glow = {2, 1, 0.5F}, .changed = changed});
                    break;
                }
                case letters: {
                    Flat text;
                    text.text(4, 4, 2, which == 0 ? "news" : "olds", {240, 240, 240});
                    painter.put_on_top(text);
                    break;
                }
                default: painter.mirror_around(MirrorBox{.from = {9, which == 0 ? 9.0 : 7.0, -6}, .low = {-20, -20, -20}, .high = {30, 30, 30}}); break;
            }
        };
        const auto last_news = [&](std::size_t which) {
            if (news == another_mesh) {
                items.push_back({painter.keep(a_mesh(which == 0 ? 5 : 3)), {9, 9, 0}});
            }
        };
        std::array<std::vector<std::uint8_t>, 2> right;
        int asked = 0, lost = 0;
        for (const std::size_t which : {0U, 1U}) {
            tell(which);
            calls = 0;
            draw();
            asked = calls;
            last_news(which);
            draw();
            right[which] = painter.rgb();
        }
        CHECK(right[0] != right[1]);
        for (int at = 0; at < asked; ++at) {
            const auto which = static_cast<std::size_t>(at % 2);
            tell(which);
            calls = 0, fail_at = at;
            CHECK(throws<std::runtime_error>(draw) || calls <= at);
            fail_at = -1;
            last_news(which);
            draw();
            lost += painter.rgb() == right[which] ? 0 : 1;
        }
        std::println("{}: not there after {} of {} pictures that were refused", kNames.at(news), lost, asked);
        wrong += lost;
    }
    CHECK(wrong == 0);
    return 0;
}

std::size_t memory_in_use() {
    std::ifstream file("/proc/self/statm");
    std::size_t all = 0, here = 0;
    file >> all >> here;
    return here * static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
}

int test_sizes() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    CardPainter painter(*card, 64, 64, 4);
    SdlWindow window(*card, painter, "sizes", 640, 360);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items{{painter.keep(a_mesh(32)), {0, 0, 0}}};
    int count = 0;
    SDL_Window** const windows = SDL_GetWindows(&count);
    CHECK(count == 1);
    SDL_Window* const own = windows[0];
    SDL_free(windows);
    std::mt19937 dice(11);
    std::size_t early = 0;
    for (int frame = 0; frame < 900; ++frame) {
        // A size of its own for each frame, now and then the smallest there is, and sometimes no window at all.
        const int wide = frame % 50 == 7 ? 1 : 1 + static_cast<int>(dice() % 1900), high = frame % 70 == 9 ? 1 : 1 + static_cast<int>(dice() % 1000);
        SDL_SetWindowSize(own, wide, high);
        if (frame % 90 == 20) {
            SDL_HideWindow(own);
        } else if (frame % 90 == 25) {
            SDL_ShowWindow(own);
        } else if (frame % 90 == 40) {
            SDL_MinimizeWindow(own);
        } else if (frame % 90 == 45) {
            SDL_RestoreWindow(own);
        }
        window.read_actions(0.01);
        if (painter.width() != window.width() || painter.height() != window.height()) {
            painter.resize(window.width(), window.height());
        }
        painter.draw_share(frame % 3 == 0 ? 0.5 : 1);
        painter.draw(Camera::looking({10, 20, -30}, {10, 0, 10}, 80, painter.width(), painter.height()), items);
        window.show();
        if (frame == 300) {
            card->wait();
            early = memory_in_use();
        }
    }
    card->wait();
    const std::size_t late = memory_in_use();
    std::println("900 sizes: {} MB in use after 300, {} MB at the end", early >> 20, late >> 20);
#if !defined(__SANITIZE_ADDRESS__)
    CHECK(late < early + (60U << 20));
#endif
    const auto refused = [&](int wide, int high) { return throws<std::invalid_argument>([&] { painter.resize(wide, high); }); };
    CHECK(refused(0, 10) && refused(10, -1) && refused(200'000, 200'000));
    painter.draw(Camera::looking({10, 20, -30}, {10, 0, 10}, 80, painter.width(), painter.height()), items);  // the old size is still there
    return 0;
}

// Runs this program again as "open", with other surroundings. It must end by itself, with a sentence if there is no card.
void open_elsewhere(const char* what, const std::vector<std::pair<const char*, const char*>>& surroundings, bool desktop, bool can_work) {
    std::array<int, 2> pipe_ends{};
    CHECK(pipe(pipe_ends.data()) == 0);
    std::fflush(stdout);
    const Stopwatch watch;
    const pid_t child = fork();
    CHECK(child >= 0);
    if (child == 0) {
        for (const auto& [name, value] : surroundings) {
            if (value != nullptr) {
                setenv(name, value, 1);
            } else {
                unsetenv(name);
            }
        }
        dup2(pipe_ends[1], 1);
        close(pipe_ends[0]);
        alarm(30);  // ends it, if it waits for ever
        execl("/proc/self/exe", "card_faults", desktop ? "open_desktop" : "open", nullptr);
        _exit(99);
    }
    close(pipe_ends[1]);
    std::string said;
    std::array<char, 512> buffer{};
    for (ssize_t n = 0; (n = read(pipe_ends[0], buffer.data(), buffer.size())) > 0;) {
        said.append(buffer.data(), static_cast<std::size_t>(n));
    }
    close(pipe_ends[0]);
    int status = 0;
    CHECK(waitpid(child, &status, 0) == child);
    while (said.ends_with('\n')) {
        said.pop_back();
    }
    std::println("{}: \"{}\" after {:.1f} s", what, said, watch.seconds());
    CHECK(WIFEXITED(status) && (WEXITSTATUS(status) == 3 || (can_work && WEXITSTATUS(status) == 0)));
    CHECK(said.size() > 15 && !said.contains('\n'));
}

int open_here(Desktop desktop) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(desktop, why);
    std::println("{}", card ? "it works: " + card->name() : why);
    return card ? 0 : 3;
}

int test_nowhere() {
    using Surroundings = std::vector<std::pair<const char*, const char*>>;
    open_elsewhere("no driver of a card", Surroundings{{"VK_DRIVER_FILES", "/nowhere.json"}, {"VK_ICD_FILENAMES", "/nowhere.json"}}, false, false);
    open_elsewhere("no Vulkan", Surroundings{{"SDL_VULKAN_LIBRARY", "/nowhere.so"}}, false, false);
    open_elsewhere("no desktop", Surroundings{{"DISPLAY", nullptr}, {"WAYLAND_DISPLAY", nullptr}, {"XDG_RUNTIME_DIR", "/nowhere"}, {"SDL_VIDEO_DRIVER", "wayland"}}, true, false);
    open_elsewhere("a desktop that SDL does not know", Surroundings{{"SDL_VIDEO_DRIVER", "slate"}}, true, false);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view part = argc > 1 ? argv[1] : "";
    if (part == "open" || part == "open_desktop") {
        return open_here(part == "open" ? Desktop::none : Desktop::yes);
    }
    if (part == "nowhere") {
        return test_nowhere();
    } else if (part == "sizes") {
        return test_sizes();
    } else if (part == "full") {
        return test_full();
    } else if (part == "for_ever") {
        return test_refusals(true, 0, 3);
    } else if (part == "sky") {
        return test_sky();
    } else if (part == "shadows") {
        return test_shadows();
    } else if (part == "water") {
        return test_water();
    } else if (part == "smooth") {
        return test_smooth();
    } else if (part == "news") {
        return test_news();
    } else if (part == "watch") {
        return test_watch();
    }
    CHECK(part == "once_1" || part == "once_2" || part == "once_3");
    return test_refusals(false, part.back() - '1', 3);
}
