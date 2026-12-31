// Edges smoothed over time: each picture is shifted by another part of a pixel and mixed with those before. The measure is a picture with
// 16 pixels for each one, mixed as the eye would. Samples are no measure, since they do nothing for the holes in leaves.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/own_requests.hpp"
#include "engine/things/motion.hpp"
#include "engine/view/figures.hpp"
#include "engine/view/model.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/water.hpp"
#include "engine/voxel/mesh.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
using Picture = std::vector<std::uint8_t>;

enum : CellId { nothing, stone, brick, leaves, bar, glass, yellow, kinds };

const std::vector<Material> kMaterials{{}, {0.35F, 0.35F, 0.33F}, {0.45F, 0.16F, 0.1F}, {0.06F, 0.25F, 0.04F}, {0.02F, 0.02F, 0.03F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.8F, 0.6F, 0.05F}};

std::vector<Look> looks() {
    std::vector<Look> all(kinds);
    for (std::size_t id = 0; id < all.size(); ++id) {
        all[id].material.fill(static_cast<std::uint16_t>(id));
    }
    all[nothing].empty = true;
    all[leaves].layer = Layer::cut_out;
    all[glass].layer = Layer::see_through;
    all[bar].boxes = {{{7, 0, 7}, {9, 16, 9}}, {{0, 12, 7}, {16, 13, 9}}};  // an upright bar of an eighth of a block and a thinner rail
    return all;
}

constexpr Place kFar{204800, 0, -102400};  // from the middle of the world, where floats would shake
Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

// A floor, a wall with a pane, a tree and a fence, all in one section, and more floor round it.
Mesh street(CellId wall = brick) {
    const auto cells = std::make_unique<Cells>();
    for (int i = 0; i < static_cast<int>(kSectionCells); ++i) {
        const Int3 p{i % 32, i / 1024, i / 32 % 32};
        CellId id = p.y == 1 ? CellId{stone} : CellId{nothing};
        if (p.z == 6 && p.y > 1 && p.y < 12) {
            id = p.x > 20 && p.x < 25 && p.y > 4 && p.y < 9 ? CellId{glass} : wall;
        } else if (std::hypot(p.x - 7, p.y - 9, p.z - 13) < 3.5) {
            id = leaves;
        } else if (p.x == 7 && p.z == 13 && p.y > 1 && p.y < 7) {
            id = brick;
        } else if (p.z == 12 && p.y == 2 && p.x > 11) {
            id = bar;
        }
        (*cells)[cell_index(p.x, p.y, p.z)] = id;
    }
    return std::make_unique<Mesher>()->build(LookTable(looks()), *cells, {});
}
Mesh floor() {
    const auto cells = std::make_unique<Cells>();
    for (int i = 0; i < 1024; ++i) {
        (*cells)[cell_index(i % 32, 1, i / 32)] = stone;
    }
    return std::make_unique<Mesher>()->build(LookTable(looks()), *cells, {});
}

struct Scene {
    Scene(Card& card, int wide, int high, int samples) : painter(card, wide, high, samples) {
        painter.draw_film(false);  // what is measured here is light, and not how film shows it
        painter.use_materials(kMaterials);
        items.push_back({painter.keep(street()), at(0, 0, 0)});
        const MeshHandle more = painter.keep(floor());
        for (int i = 0; i < 25; ++i) {
            if (i != 12) {
                items.push_back({more, at((i % 5 - 2) * 32.0, 0, (i / 5 - 2) * 32.0)});
            }
        }
    }
    Picture after(const Camera& camera, int pictures = 1) { return after(camera, items, pictures); }
    Picture after(const Camera& camera, std::span<const DrawItem> what, int pictures = 1) {
        for (int i = 0; i < pictures; ++i) {
            painter.draw(camera, what);
        }
        return painter.rgb();
    }
    CardPainter painter;
    std::vector<DrawItem> items;
};

Camera looking(Place from, Place to) { return Camera::looking(from, to, 75, kWidth, kHeight); }
const Camera kStreet = looking(at(15, 4, 24), at(13, 5, 6));

double apart(const Picture& a, const Picture& b) {
    CHECK(a.size() == b.size());
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}

constexpr int kTimes = 4;
Picture made_small(const Picture& large) {
    std::vector<int> sums(static_cast<std::size_t>(kWidth) * kHeight * 3);
    for (std::size_t y = 0; y < std::size_t{kHeight} * kTimes; ++y) {
        for (std::size_t x = 0; x < std::size_t{kWidth} * kTimes * 3; ++x) {
            sums[y / kTimes * kWidth * 3 + x / 3 / kTimes * 3 + x % 3] += large[y * kWidth * kTimes * 3 + x];
        }
    }
    Picture out;
    std::ranges::transform(sums, std::back_inserter(out), [](int sum) { return static_cast<std::uint8_t>(sum / (kTimes * kTimes)); });
    return out;
}

// Everything in the scene is shifted, and by just as much: a picture shifted by whole pixels is the old one, moved.
void test_shifted(Card& card) {
    Scene scene(card, kWidth, kHeight, 1);
    scene.painter.draw_clouds(true);
    DebugLines lines;
    lines.line(at(4, 3, 14), at(26, 9, 9), {255, 0, 0});
    lines.line(at(4, 9, 14), at(26, 3, 2), {0, 255, 0}, true);
    scene.painter.show_lines(lines);
    scene.painter.show_edges(BoxEdges{at(15, 2, 14), at(16, 3, 15)});
    const Vec3 to_sun = kAfternoonSun;
    const Place eye = at(15, 4, 24);
    const Camera sun = looking(eye, {eye.x + static_cast<double>(to_sun.x), eye.y + static_cast<double>(to_sun.y), eye.z + static_cast<double>(to_sun.z)});
    for (const Camera& camera : {kStreet, sun}) {
        scene.painter.shift_scene(0, 0);
        const Picture straight = scene.after(camera);
        for (const auto [right, down] : {std::array{3, 0}, std::array{0, 2}, std::array{-1, -4}}) {
            scene.painter.shift_scene(static_cast<float>(right), static_cast<float>(down));
            const Picture shifted = scene.after(camera);
            int wrong = 0, moved = 0;
            for (int y = 5; y < kHeight - 5; ++y) {
                for (int x = 5; x < kWidth - 5; ++x) {
                    const auto pixel = [&](const Picture& picture, int px, int py) { return &picture[static_cast<std::size_t>(3 * (py * kWidth + px))]; };
                    const auto differ = [](const std::uint8_t* a, const std::uint8_t* b) { return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])}) > 3; };
                    wrong += differ(pixel(shifted, x + right, y + down), pixel(straight, x, y)) ? 1 : 0;
                    moved += differ(pixel(shifted, x, y), pixel(straight, x, y)) ? 1 : 0;
                }
            }
            std::println("shifted by {} and {} pixels: {} pixels are not where they belong, {} have changed", right, down, wrong, moved);
            CHECK(moved > 500);
            CHECK(wrong < 20);  // edges that run just through the middle of a pixel
        }
    }
}

// So sixteen pictures, each shifted by another part of a pixel, make one with 16 pixels for each.
void test_mean_of_shifted(Card& card, const std::filesystem::path& folder) {
    Scene scene(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4), large(card, kWidth * kTimes, kHeight * kTimes, 1);
    const Picture wanted = made_small(large.after(kStreet)), rough = scene.after(kStreet);
    std::vector<int> sums(wanted.size());
    for (int i = 0; i < kTimes * kTimes; ++i) {
        scene.painter.shift_scene((static_cast<float>(i % kTimes) + 0.5F) / kTimes - 0.5F, (static_cast<float>(i / kTimes) + 0.5F) / kTimes - 0.5F);
        std::ranges::transform(sums, scene.after(kStreet), sums.begin(), std::plus());
    }
    Picture mean;
    std::ranges::transform(sums, std::back_inserter(mean), [](int sum) { return static_cast<std::uint8_t>(sum / (kTimes * kTimes)); });
    write_png(folder / "smooth_test_mean.png", kWidth, kHeight, mean);
    write_png(folder / "smooth_test_wanted.png", kWidth, kHeight, wanted);
    const double one = apart(rough, wanted), of_four = apart(four.after(kStreet), wanted), of_mean = apart(mean, wanted);
    std::println("from 16 pixels for each: 1 sample {:.2f} of 255, 4 samples {:.2f}, the mean of 16 shifted pictures {:.2f}", one, of_four, of_mean);
    CHECK(of_mean < 0.6 && of_mean < of_four / 2);  // finish.frag's grain, which is the same in all sixteen, is 0.25 of it
}

constexpr int kSettled = 80;  // pictures, after which one that stands still has to be ready
const Camera kLeaves = looking(at(12, 5, 21), at(7, 8.5, 13)), kAbove = looking(at(34, 60, 60), at(12, 0, 10));

Picture best(Card& card, const Camera& camera) {
    Scene large(card, kWidth * kTimes, kHeight * kTimes, 1);
    return made_small(large.after(camera));
}

// Better than four samples where all stands still, and while one walks at least better than one.
void test_smooth(Card& card, const std::filesystem::path& folder) {
    Scene over_time(card, kWidth, kHeight, 4), rough(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4);
    CHECK(over_time.after(kStreet) == four.after(kStreet));  // not before it is asked for
    over_time.painter.smooth_over_time(true);
    CHECK(over_time.painter.smooths_over_time());
    const auto compare = [&](const char* what, const Camera& camera, const Picture& mixed) {
        const Picture wanted = best(card, camera);
        const double one = apart(rough.after(camera), wanted), of_four = apart(four.after(camera), wanted), over = apart(mixed, wanted);
        std::println("{}: 1 sample is {:.2f} of 255 from 16 pixels for each, 4 samples {:.2f}, over time {:.2f}", what, one, of_four, over);
        write_png(folder / (std::string("smooth_test_") + what + ".png"), kWidth, kHeight, mixed);
        return std::array{over / one, over / of_four};
    };
    for (const auto& [what, camera] : {std::pair{"street", kStreet}, std::pair{"leaves", kLeaves}, std::pair{"above", kAbove}}) {
        const auto [of_one, of_four] = compare(what, camera, over_time.after(camera, kSettled));
        CHECK(of_one < 0.6 && of_four < 0.75);
    }
    const auto walk = [&](const char* what, auto&& camera_of) {
        for (int i = 0; i < 40; ++i) {
            over_time.painter.draw(camera_of(i), over_time.items);
        }
        CHECK(compare(what, camera_of(39), over_time.painter.rgb())[0] < 0.95);
    };
    walk("walking", [](int i) { return looking(at(13 + 0.02 * i, 4 + 0.02 * std::sin(i * 0.5), 26 - 0.07 * i), at(13, 5, 6)); });
    walk("turning", [](int i) { return looking(at(15, 4, 24), at(8 + 0.05 * i, 5, 6)); });
    over_time.painter.smooth_over_time(false);
    CHECK(over_time.after(kStreet) == four.after(kStreet));  // nothing of it is left
}

// Where something was that is gone there is the land again, at once. The land stands still for the painter, whoever takes it away.
void test_gone(Card& card) {
    Scene over_time(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4);
    over_time.painter.smooth_over_time(true);
    std::vector<DrawItem> with = over_time.items;
    with.push_back({with[0].mesh, at(14, 2, 16), 1.0F / 16});
    const Picture there = four.after(kStreet, with), gone = four.after(kStreet);
    const auto still_show_it = [&](const Picture& now) {
        std::size_t was = 0, ghosts = 0;
        for (std::size_t i = 0; i < now.size(); i += 3) {
            const auto between = [&](const Picture& a, const Picture& b) { return std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]); };
            if (between(there, gone) > 90) {
                ++was;
                ghosts += between(now, there) < between(now, gone) ? 1 : 0;
            }
        }
        CHECK(was > 500);
        std::println("{} of {} pixels show what is not there", ghosts, was);
        return static_cast<double>(ghosts) / static_cast<double>(was);
    };
    CHECK(still_show_it(over_time.after(kStreet, 30)) < 0.02);  // so many edges are nearer to its colour by chance
    CHECK(still_show_it(over_time.after(kStreet, with, 30)) > 0.9);
    CHECK(still_show_it(over_time.after(kStreet)) < 0.02);
}

// Whoever stops sees the picture settle and then stand still to the last bit, and yet whatever changes is there at once.
void test_settles(Card& card) {
    Scene scene(card, kWidth, kHeight, 1);
    CardPainter& painter = scene.painter;
    painter.smooth_over_time(true);
    painter.draw_shadows(ShadowQuality::normal);
    const DrawItem person{painter.keep(street()), at(14, 2, 16), 1.0F / 16};
    std::vector<DrawItem> items = scene.items;
    std::vector<DrawItem> casters = items, moving;
    const auto draw = [&](int pictures) {
        for (int i = 0; i < pictures; ++i) {
            painter.throw_shadows(casters, casters);
            painter.throw_moving_shadows(moving);
            painter.draw(kStreet, items);
        }
        return painter.rgb();
    };
    const auto settle = [&](const char* what) {
        const Picture before = draw(kSettled + 40);  // the shadow maps have their turn first
        for (int i = 0; i < 9; ++i) {
            if (draw(1) != before) {
                std::println("{}: the picture does not stand still", what);
                CHECK(false);
            }
        }
        return before;
    };
    const auto changes = [&](const char* what, auto&& change) {
        const Picture before = settle(what);
        change();
        const double seen = apart(draw(1), before);
        std::println("{}: {:.3f} of 255 has changed", what, seen);
        CHECK(seen > 0.002);
    };
    changes("something more", [&] { items.push_back(person); });
    changes("it moves", [&] { items.back().corner.x += 0.5; });
    changes("its shadow", [&] { moving.push_back(items.back()); });
    changes("the shadow moves", [&] { moving.back().corner.x += 0.5; });
    changes("shadows of the land", [&] { casters.push_back({person.mesh, at(12, 12, 20), 0.25F}); draw(20); });
    changes("no shadows", [&] { painter.draw_shadows(ShadowQuality::off); });
    changes("another mesh in the same place", [&] {
        painter.forget(person.mesh);
        items.back().mesh = painter.keep(street(yellow));  // as many faces, so it lies where the old one lay
    });
    changes("other colours", [&] {
        std::vector<Material> other = kMaterials;
        std::swap(other[brick], other[bar]);
        painter.use_materials(other);
    });
    changes("a line", [&] {
        DebugLines lines;
        lines.line(at(4, 3, 14), at(26, 9, 9), {255, 0, 0});
        painter.show_lines(lines);
    });
    changes("a frame", [&] { painter.show_edges(BoxEdges{at(15, 2, 14), at(16, 3, 15)}); });
    changes("clouds", [&] {
        painter.draw_clouds(true, Clouds::little_by_little);
        while (!painter.sky_ready()) {
            draw(1);
        }
        draw(60);  // they fade in
    });
    settle("at the end");
}

// After a cut the picture is just as if the painter had only begun: another place, another size, or because it was told so.
void test_cuts(Card& card) {
    Scene old(card, kWidth, kHeight, 1);
    old.painter.smooth_over_time(true);
    const auto first = [&](const Camera& camera, int wide, int high, double share) {
        Scene fresh(card, wide, high, 1);
        fresh.painter.smooth_over_time(true);
        fresh.painter.draw_share(share);
        return fresh.after(camera);
    };
    const Camera far = looking(at(15, 40, 80), at(13, 5, 6)), near = looking(at(18, 5, 23), at(13, 5, 6));
    old.after(kStreet, 20);
    CHECK(old.after(far) == first(far, kWidth, kHeight, 1));
    old.after(kStreet, 20);
    CHECK(old.after(near) != first(near, kWidth, kHeight, 1));  // a few metres away much can still be used
    old.after(kStreet, 20);
    old.painter.forget_pictures();
    CHECK(old.after(near) == first(near, kWidth, kHeight, 1));
    old.after(kStreet, 20);
    old.painter.resize(kWidth / 2, kHeight / 2);
    CHECK(old.after(kStreet) == first(kStreet, kWidth / 2, kHeight / 2, 1));
    old.after(kStreet, 20);
    old.painter.resize(kWidth, kHeight);
    CHECK(old.after(kStreet) == first(kStreet, kWidth, kHeight, 1));
    old.after(kStreet, 20);
    old.painter.draw_share(0.67);
    CHECK(old.after(kStreet) == first(kStreet, kWidth, kHeight, 0.67));
}

// Smoothed first and enlarged then, a picture is as large as it should be and has not moved by even a pixel.
void test_with_fewer_pixels(Card& card, const std::filesystem::path& folder) {
    Scene scene(card, kWidth, kHeight, 1), rough(card, kWidth, kHeight, 1);
    scene.painter.smooth_over_time(true);
    scene.painter.draw_share(0.67);
    rough.painter.draw_share(0.67);
    const Picture wanted = best(card, kStreet), over_time = scene.after(kStreet, kSettled), one = rough.after(kStreet);
    CHECK(scene.painter.width() == kWidth && scene.painter.scene_width() == std::lround(kWidth * 0.67) && over_time.size() == wanted.size());
    write_png(folder / "smooth_test_fewer.png", kWidth, kHeight, over_time);
    const auto moved = [&](int right, int down) {
        double sum = 0;
        for (int y = 2; y < kHeight - 2; ++y) {
            for (int x = 6; x < kWidth * 3 - 6; ++x) {
                sum += std::abs(over_time[static_cast<std::size_t>(y * kWidth * 3 + x)] - wanted[static_cast<std::size_t>((y + down) * kWidth * 3 + x + right * 3)]);
            }
        }
        return sum;
    };
    const double here = moved(0, 0);
    CHECK(here < moved(1, 0) && here < moved(-1, 0) && here < moved(0, 1) && here < moved(0, -1));
    // As far to one side as to the other: half a pixel of a shift would show here.
    std::println("67 % of the pixels: over time {:.2f} of 255, 1 sample {:.2f}; a pixel to the left {:.3f}, right {:.3f}, up {:.3f}, down {:.3f} times as far", apart(over_time, wanted), apart(one, wanted), moved(-1, 0) / here,
                 moved(1, 0) / here, moved(0, -1) / here, moved(0, 1) / here);
    CHECK(apart(over_time, wanted) < apart(one, wanted));
}

// Mean distance only where the two pictures `with` and `without` differ, and up to 2 pixels beside that. Not where `without` is far from
// `finer`, if that is given: there the land has an edge of its own.
double apart_near(const Picture& a, const Picture& b, const Picture& with, const Picture& without, const Picture* finer = nullptr) {
    constexpr int around = 2;
    double sum = 0;
    std::size_t count = 0;
    for (int y = around; y < kHeight - around; ++y) {
        for (int x = around; x < kWidth - around; ++x) {
            bool near = false;
            for (int j = y - around; j <= y + around && !near; ++j) {
                for (int i = x - around; i <= x + around && !near; ++i) {
                    const auto at_pixel = static_cast<std::size_t>(3 * (j * kWidth + i));
                    near = std::abs(with[at_pixel] - without[at_pixel]) + std::abs(with[at_pixel + 1] - without[at_pixel + 1]) > 10;
                }
            }
            for (std::size_t c = 0; near && finer != nullptr && c < 3; ++c) {
                const std::size_t i = static_cast<std::size_t>(3 * (y * kWidth + x)) + c;
                near = std::abs(without[i] - (*finer)[i]) < 6;
            }
            for (std::size_t c = 0; near && c < 3; ++c) {
                const std::size_t i = static_cast<std::size_t>(3 * (y * kWidth + x)) + c;
                sum += std::abs(a[i] - b[i]);
                ++count;
            }
        }
    }
    CHECK(count > 1000);
    return sum / static_cast<double>(count);
}

// A person before a wall. The painter remembers where they were in the picture before, so their edges are smooth while they walk, and
// nothing of them stays behind.
struct Walk {
    Walk(Card& card, int wide, int high, int samples) : scene(card, wide, high, samples), figures(scene.painter, LookTable(looks()), yellow, standing_figure()) {}
    Picture picture(const Camera& camera, double x, std::uint64_t thing) {
        std::vector<DrawItem> items = scene.items;
        figures.add(posed(at(x, 2, 8.2), 0), camera, 200, items, nullptr, thing);  // 30 cm before it with the nose
        scene.painter.draw(camera, items);
        return scene.painter.rgb();
    }
    Scene scene;
    Figures figures;
};
void test_walking_person(Card& card, const std::filesystem::path& folder) {
    Walk large(card, kWidth * kTimes, kHeight * kTimes, 1), rough(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4);
    const Camera standing = looking(at(14, 4, 13), at(14, 3, 7));
    const auto along = [](int i) { return 12.5 + 0.05 * i; };                                                  // 3 m a second
    const auto beside = [&](int i) { return looking(at(along(i) + 1, 4, 13), at(along(i) + 1, 3, 7)); };  // whoever walks along with them sees the wall go by
    constexpr int kSteps = 30;
    for (const bool follows : {false, true}) {
        const auto seen = [&](int i) { return follows ? beside(i) : standing; };
        const auto walked = [&](std::uint64_t thing) {
            Walk one(card, kWidth, kHeight, 1);
            one.scene.painter.smooth_over_time(true);
            Picture last;
            for (int i = 0; i <= kSteps; ++i) {
                last = one.picture(seen(i), along(i), thing);
            }
            return last;
        };
        const Picture wanted = made_small(large.picture(seen(kSteps), along(kSteps), 0)), bare_land = made_small(large.picture(seen(kSteps), 1000, 0)), nobody = rough.picture(seen(kSteps), 1000, 0), with = rough.picture(seen(kSteps), along(kSteps), 0);
        const Picture known = walked(7), unknown = walked(0), with_four = four.picture(seen(kSteps), along(kSteps), 0);
        write_png(folder / (follows ? "smooth_test_beside.png" : "smooth_test_person.png"), kWidth, kHeight, known);
        const auto off = [&](const Picture& picture) { return apart_near(picture, wanted, with, nobody, &bare_land); };
        const auto with_land = [&](const Picture& picture) { return apart_near(picture, wanted, with, nobody); };
        const char* const how = follows ? "walking beside them" : "standing";
        std::println("{}: the person's edges are {:.2f} of 255 off with 1 sample, {:.2f} with 4, {:.2f} over time, and {:.2f} if they are taken for land", how, off(with), off(with_four), off(known), off(unknown));
        // What they have just uncovered begins with one sample.
        std::println("{}: with the edges of the land behind them {:.2f}, {:.2f}, {:.2f} and {:.2f}", how, with_land(with), with_land(with_four), with_land(known), with_land(unknown));
        // Whoever crosses the picture loses what the land loses while the eye walks: each picture is taken from the one before, between its pixels.
        CHECK(off(known) < (follows ? 0.8 : 0.95) * off(with) && off(known) < 0.9 * off(unknown) && with_land(known) < with_land(with));
        // What they have left behind them is the wall as it is without them.
        const Picture before = rough.picture(seen(kSteps), along(kSteps) - 0.9, 0);
        double ghost = 0, bare = 0;
        for (std::size_t i = 0; i < known.size(); i += 3) {
            const auto between = [&](const Picture& a, const Picture& b) { return std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]); };
            if (between(before, nobody) > 60 && between(with, nobody) == 0) {
                ++bare;
                ghost += between(known, before) < between(known, nobody) ? 1 : 0;
            }
        }
        std::println("{} of {} pixels where they were still show them", ghost, bare);
        CHECK(bare > 500 && ghost < 0.01 * bare);
    }
}

// The shadow of someone who walks, on land that stands still in the sun: what it has left is bright again two pictures later.
void test_moving_shadow(Card& card, const std::filesystem::path& folder) {
    Walk one(card, kWidth, kHeight, 1), rough(card, kWidth, kHeight, 1);
    const Camera camera = looking(at(15, 6, 21.5), at(15, 2, 18));
    enum class Person : std::uint8_t { away, without_shadow, with_shadow };
    const auto draw = [&](Walk& with, int i, Person person) {
        std::vector<DrawItem> items = with.scene.items, moving;
        with.scene.painter.draw_shadows(ShadowQuality::normal);
        if (person != Person::away) {
            with.figures.add(posed(at(12.5 + 0.05 * i, 2, 18), 0), camera, 200, items, &moving, 7);
        }
        with.scene.painter.throw_moving_shadows(person == Person::with_shadow ? std::span<const DrawItem>(moving) : std::span<const DrawItem>());
        with.scene.painter.draw(camera, items);
        return with.scene.painter.rgb();
    };
    constexpr int kSteps = 40;
    one.scene.painter.smooth_over_time(true);
    Picture known;
    for (int i = 0; i <= kSteps; ++i) {
        known = draw(one, i, Person::with_shadow);
    }
    write_png(folder / "smooth_test_shadow.png", kWidth, kHeight, known);
    const Picture nobody = draw(rough, 0, Person::away), now = draw(rough, kSteps, Person::with_shadow);
    const auto between = [](const Picture& a, const Picture& b, std::size_t i) { return std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]); };
    for (const int ago : {1, 2, 3, 6}) {
        const Picture then = draw(rough, kSteps - ago, Person::with_shadow), bare = draw(rough, kSteps - ago, Person::without_shadow);
        std::size_t left = 0, dark = 0;
        for (std::size_t i = 0; i < known.size(); i += 3) {
            if (between(then, bare, i) > 60 && between(now, nobody, i) == 0) {
                ++left;
                dark += between(known, then, i) < between(known, nobody, i) ? 1U : 0U;
            }
        }
        std::println("{} of {} pixels that the person's shadow left within {} pictures are still dark", dark, left, ago);
        CHECK(left > 20 && (ago < 2 || static_cast<double>(dark) < 0.02 * static_cast<double>(left)));
    }
}

// The painter remembers a thing from the last picture that was drawn, and only from that.
void test_what_is_remembered(Card& card) {
    Walk walk(card, kWidth, kHeight, 1);
    CardPainter& painter = walk.scene.painter;
    const Camera camera = looking(at(14, 4, 13), at(14, 3, 7));
    const auto draw = [&](std::span<const std::pair<std::uint64_t, Pose>> people, const Camera& from) {
        std::vector<DrawItem> items = walk.scene.items;
        for (const auto& [thing, pose] : people) {
            walk.figures.add(pose, from, 200, items, nullptr, thing);
        }
        painter.draw(from, items);
        return std::pair{painter.numbers().things_seen_before, painter.numbers().things_begun_anew};
    };
    using Counts = std::pair<std::size_t, std::size_t>;
    const auto one = [&](std::uint64_t thing, double x, float turn = 0) { return draw(std::vector<std::pair<std::uint64_t, Pose>>{{thing, posed(at(x, 2, 8.2), turn)}}, camera); };
    CHECK(one(1, 13) == Counts(0, 0));  // as long as nobody asks for it
    painter.smooth_over_time(true);
    CHECK(one(1, 13) == Counts(0, 1));
    CHECK(one(1, 13.05) == Counts(1, 0));
    CHECK(one(1, 13.05) == Counts(1, 0));
    CHECK(one(0, 13.05) == Counts(0, 0));     // land
    CHECK(one(1, 13.05) == Counts(0, 1));     // it was not in the picture before
    CHECK(one(2, 13.05) == Counts(0, 1));     // someone else in the same place
    CHECK(one(2, 17) == Counts(0, 1));        // farther than it is wide: it was put there
    CHECK(one(2, 17.1) == Counts(1, 0));
    CHECK(one(2, 17.1, 1.6F) == Counts(0, 1));  // turned, it has another mesh
    CHECK(one(2, 17.1, 1.6F) == Counts(1, 0));
    painter.forget_pictures();
    CHECK(one(2, 17.1, 1.6F) == Counts(0, 1));
    using People = std::vector<std::pair<std::uint64_t, Pose>>;
    const Pose a = posed(at(13, 2, 8.2), 0), b = posed(at(14, 2, 8.2), 0), c = posed(at(15, 2, 8.2), 0);
    CHECK(draw(People{{9, a}, {std::uint64_t{5} << 40, b}, {4, c}}, camera) == Counts(0, 3));
    CHECK(draw(People{{4, c}, {6, a}, {std::uint64_t{5} << 40, b}}, camera) == Counts(2, 1));  // in any order
    const Camera far = looking(at(14, 40, 60), at(14, 3, 7));
    CHECK(draw(People{{4, c}, {6, a}, {std::uint64_t{5} << 40, b}}, far) == Counts(0, 3));  // a cut
}

// Models, shapes and waves are drawn into the same picture, and the painter must notice when one of them moves: a picture that believes that
// all stands still would keep them where they were.
void test_models_shapes_and_water(Card& card) {
    Scene scene(card, kWidth, kHeight, 1);
    CardPainter& painter = scene.painter;
    painter.use_waters(std::vector<Water>{{.sees = 3}});  // before the smoothing begins, and it has to change with it
    BoxModel box;
    box.parts.resize(1);
    box.boxes.push_back({{-0.5F, 0, -0.5F}, {0.5F, 1.5F, 0.5F}, 0, {}});
    box.palette = {{0.8F, 0.1F, 0.05F}};
    box.colours = 1;
    const ModelHandle model = painter.keep_model(box);
    const ShapeHandle shape = painter.keep_shape(ball(24));
    struct Shown {
        double box = 12, ball = 17, seconds = 5;
        bool water = true;
    };
    const auto draw = [&](CardPainter& by, ModelHandle of_box, ShapeHandle of_ball, const Shown& what, int pictures) {
        const std::vector<Placement> boxes{placement(Transform{at(what.box, 2, 15), {}}, kStreet.eye)};
        const std::vector<std::uint16_t> variants{0};
        const std::vector<ShapeThing> balls{{placement(Transform{at(what.ball, 3, 15), {}}, kStreet.eye), {0.1F, 0.7F, 0.2F, 0.4F}}};
        const std::vector<ModelGroup> of_boxes{{of_box, boxes, variants}};
        const std::vector<ShapeGroup> of_balls{{of_ball, balls}};
        const std::vector<WaterSurface> lake{{at(8, 2.2, 14), {0, 0, 8}, {14, 0, 0}, 1}};
        for (int i = 0; i < pictures; ++i) {
            by.place_models(of_boxes);
            by.place_shapes(of_balls);
            by.lay_waters(what.water ? std::span(lake) : std::span<const WaterSurface>{}, what.seconds);
            by.draw(kStreet, scene.items);
        }
        return by.rgb();
    };
    Shown now;
    draw(painter, model, shape, now, 1);
    painter.smooth_over_time(true);
    const auto settles = [&](const char* what) {
        const Picture before = draw(painter, model, shape, now, kSettled + 40);
        for (int i = 0; i < 9; ++i) {
            if (draw(painter, model, shape, now, 1) != before) {
                std::println("{}: the picture does not stand still", what);
                CHECK(false);
            }
        }
        return before;
    };
    // What has moved is seen at once, and later nothing tells where it was before.
    const auto moves = [&](const char* what, auto&& change) {
        const Picture before = settles(what);
        change();
        const double at_once = apart(draw(painter, model, shape, now, 1), before);
        const Picture later = settles(what);
        painter.forget_pictures();
        const Picture anew = settles(what);
        // Only where something else is now than before: elsewhere edges settle a hair differently, depending on the picture they began with.
        double left = 0, was = 0;
        std::size_t count = 0;
        for (std::size_t i = 0; i < anew.size(); ++i) {
            if (std::abs(before[i] - anew[i]) > 30) {
                left += std::abs(later[i] - anew[i]);
                was += std::abs(before[i] - anew[i]);
                ++count;
            }
        }
        std::println("{}: {:.3f} of 255 has changed at once; {} numbers are {:.1f} of 255 from what they were, and in the end {:.2f} from a picture that never saw it", what, at_once, count, was / static_cast<double>(count),
                     left / static_cast<double>(count));
        CHECK(at_once > 0.002);
        CHECK(count > 1000 && left < 0.01 * was);
    };
    moves("a model", [&] { now.box += 0.6; });
    moves("a shape", [&] { now.ball -= 0.6; });
    moves("waves", [&] { now.seconds += 2; });
    moves("water goes", [&] { now.water = false; });
    // Switched off again, all is as if nothing had been.
    now.water = true;
    painter.smooth_over_time(false);
    const Picture after = draw(painter, model, shape, now, 1);
    painter.smooth_over_time(true);
    draw(painter, model, shape, now, 3);
    painter.smooth_over_time(false);
    CHECK(draw(painter, model, shape, now, 1) == after);
}

// How far `a` is from `b` along the outline of what `with` shows and `without` does not, and inside of it.
std::pair<double, double> by_place(const Picture& a, const Picture& b, const Picture& with, const Picture& without) {
    std::array<double, 2> sum{}, count{};
    const auto there = [&](int x, int y) {
        const std::size_t i = static_cast<std::size_t>(3 * (y * kWidth + x));
        return with[i] != without[i] || with[i + 1] != without[i + 1] || with[i + 2] != without[i + 2];
    };
    for (int y = 1; y < kHeight - 1; ++y) {
        for (int x = 1; x < kWidth - 1; ++x) {
            int near = 0;
            for (int k = 0; k < 9; ++k) {
                near += there(x + k % 3 - 1, y + k / 3 - 1) ? 1 : 0;
            }
            if (near == 0) {
                continue;
            }
            for (std::size_t c = 0; c < 3; ++c) {
                const std::size_t i = static_cast<std::size_t>(3 * (y * kWidth + x)) + c;
                sum[near == 9 ? 1 : 0] += std::abs(a[i] - b[i]);
                ++count[near == 9 ? 1 : 0];
            }
        }
    }
    return {sum[0] / count[0], sum[1] / count[1]};
}

// A model with an arm that swings and a ring that turns, both while they cross the picture. The same as for people, but these turn as well: it
// does not do to know only how far they have come.
struct Machines {
    Machines(Card& card, int wide, int high, int samples) : scene(card, wide, high, samples) {
        BoxModel machine;
        machine.parts.resize(2);
        machine.boxes = {{{-0.4F, 0, -0.3F}, {0.4F, 0.9F, 0.3F}, 0, {0, 0, 1, 1, 0, 0}}, {{-0.08F, 0, -0.08F}, {0.08F, 1.3F, 0.08F}, 1, {1, 1, 1, 1, 1, 1}}};
        machine.palette = {{0.8F, 0.6F, 0.05F}, {0.05F, 0.1F, 0.5F}};
        machine.colours = 2;
        model = scene.painter.keep_model(machine);
        shape = scene.painter.keep_shape(ring(0.6F, 0.12F, 32, 12));
    }
    // `who`: 0 if they do not say. `i`: the picture, a sixtieth of a second each.
    Picture picture(const Camera& camera, double i, std::uint64_t who, bool there = true) {
        const Place middle = at(12.5 + 0.05 * i, 2, 9.2);
        const Quat turn = turn_about({0, 1, 0}, static_cast<float>(0.03 * i)), swing = turn_about({0, 0, 1}, static_cast<float>(0.04 * i));
        const Place shoulder{middle.x, middle.y + 0.8, middle.z};
        const std::array<Placement, 2> parts{placement(Transform{middle, turn}, camera.eye), placement(Transform{shoulder, turn * swing}, camera.eye)};
        const std::array<std::uint16_t, 1> variants{0};
        const std::array<ShapeThing, 1> rings{{{placement(Transform{{middle.x + 1.6, middle.y + 0.8, middle.z}, turn * swing}, camera.eye), {0.7F, 0.1F, 0.08F, 0.6F}}}};
        const std::span<const std::uint64_t> names = who == 0 ? std::span<const std::uint64_t>{} : std::span<const std::uint64_t>{&who, 1};
        const std::array<ModelGroup, 1> models{{{.model = model, .placements = parts, .variants = variants, .who = names}}};
        const std::array<ShapeGroup, 1> shapes{{{.shape = shape, .things = rings, .who = names}}};
        scene.painter.place_models(there ? std::span<const ModelGroup>(models) : std::span<const ModelGroup>{});
        scene.painter.place_shapes(there ? std::span<const ShapeGroup>(shapes) : std::span<const ShapeGroup>{});
        scene.painter.draw(camera, scene.items);
        return scene.painter.rgb();
    }
    Scene scene;
    ModelHandle model{};
    ShapeHandle shape{};
};
void test_moving_models(Card& card, const std::filesystem::path& folder) {
    Machines large(card, kWidth * kTimes, kHeight * kTimes, 1), rough(card, kWidth, kHeight, 1), four(card, kWidth, kHeight, 4);
    constexpr int kSteps = 30;
    for (const bool follows : {false, true}) {
        const auto seen = [&](int i) {
            const double x = follows ? 13.5 + 0.05 * i : 14.5;
            return looking(at(x, 4, 13), at(x, 3, 7));
        };
        const auto moved = [&](std::uint64_t who) {
            Machines one(card, kWidth, kHeight, 1);
            one.scene.painter.smooth_over_time(true);
            Picture last;
            for (int i = 0; i <= kSteps; ++i) {
                last = one.picture(seen(i), i, who);
                const CardNumbers& numbers = one.scene.painter.numbers();
                CHECK(numbers.things_seen_before == (who != 0 && i > 0 ? 2U : 0U) && numbers.things_begun_anew == (who != 0 && i == 0 ? 2U : 0U));
            }
            return last;
        };
        const Picture wanted = made_small(large.picture(seen(kSteps), kSteps, 0)), bare_land = made_small(large.picture(seen(kSteps), kSteps, 0, false)), nothing_there = rough.picture(seen(kSteps), kSteps, 0, false), with = rough.picture(seen(kSteps), kSteps, 0);
        const Picture known = moved(7), unknown = moved(0), with_four = four.picture(seen(kSteps), kSteps, 0);
        write_png(folder / (follows ? "smooth_test_machines_beside.png" : "smooth_test_machines.png"), kWidth, kHeight, known);
        const auto off = [&](const Picture& picture) { return apart_near(picture, wanted, with, nothing_there, &bare_land); };
        std::println("machines, {}: their edges are {:.2f} of 255 off with 1 sample, {:.2f} with 4, {:.2f} over time, and {:.2f} if they are taken for land", follows ? "followed" : "crossing", off(with), off(with_four), off(known), off(unknown));
        const auto [edge_one, inside_one] = by_place(with, wanted, with, nothing_there);
        const auto [edge_four, inside_four] = by_place(with_four, wanted, with, nothing_there);
        const auto [edge_known, inside_known] = by_place(known, wanted, with, nothing_there);
        const auto [edge_unknown, inside_unknown] = by_place(unknown, wanted, with, nothing_there);
        std::println("   outlines {:.2f}, {:.2f}, {:.2f}, {:.2f}; inside {:.2f}, {:.2f}, {:.2f}, {:.2f}", edge_one, edge_four, edge_known, edge_unknown, inside_one, inside_four, inside_known, inside_unknown);
        // Inside, a thing that turns is lit anew in each picture, and the old colours must not drag the old light along.
        CHECK(edge_known < 0.97 * edge_one && edge_known < 0.7 * edge_unknown && inside_known < 1.4 * inside_one);
        CHECK(off(known) < 0.8 * off(unknown));
        const Picture before = rough.picture(seen(kSteps), kSteps - 18, 0);
        double ghost = 0, bare = 0;
        for (std::size_t i = 0; i < known.size(); i += 3) {
            const auto between = [&](const Picture& a, const Picture& b) { return std::abs(a[i] - b[i]) + std::abs(a[i + 1] - b[i + 1]) + std::abs(a[i + 2] - b[i + 2]); };
            if (between(before, nothing_there) > 60 && between(with, nothing_there) == 0) {
                ++bare;
                ghost += between(known, before) < between(known, nothing_there) ? 1 : 0;
            }
        }
        std::println("{} of {} pixels where they were still show them", ghost, bare);
        CHECK(bare > 500 && ghost < 0.01 * bare);
    }
}

// While someone walks and people move, nothing asks the heap for memory once the lists have grown.
void test_heap(Card& card) {
    Walk walk(card, kWidth, kHeight, 1);
    walk.scene.painter.smooth_over_time(true);
    std::vector<DrawItem> items;
    heap::Record record;
    record.pause();
    for (int i = 0; i < 60; ++i) {
        const Camera camera = looking(at(14 + i * 0.01, 4, 13), at(14, 3, 7));
        items = walk.scene.items;
        for (int person = 0; person < 40 - i % 3; ++person) {
            walk.figures.add(posed(at(8 + 0.3 * person + i * 0.02, 2, 8.2), 0), camera, 200, items, nullptr, static_cast<std::uint64_t>(person) + 1);
        }
        if (i >= 20) {
            record.go_on();
        }
        walk.scene.painter.draw(camera, items);
        record.pause();
        walk.scene.painter.rgb();  // waits for the card, as a game does: otherwise more and more pictures are under way, and their list grows
    }
    const std::uint64_t asked = own_requests(record);
    std::println("{} requests to the heap in 40 pictures", asked);
    CHECK(asked == 0);
}

// Without a window nobody makes a program wait for the card. Pictures that are asked for faster than it can draw them must not pile up.
void test_no_pile(Card& card) {
    Walk walk(card, 2560, 1440, 1);
    walk.scene.painter.smooth_over_time(true);
    const auto draw = [&](int i) { walk.scene.painter.draw(looking(at(14 + i * 0.01, 4, 13), at(14, 3, 7)), walk.scene.items); };
    for (int i = 0; i < 10; ++i) {
        draw(i);
        walk.scene.painter.rgb();
    }
    heap::Record record;
    for (int i = 10; i < 150; ++i) {
        draw(i);
    }
    record.pause();
    const std::uint64_t asked = own_requests(record);
    std::println("{} requests to the heap in 140 pictures at once", asked);
    CHECK(asked == 0);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    const std::filesystem::path folder = std::filesystem::current_path();
    test_shifted(*card);
    test_mean_of_shifted(*card, folder);
    test_smooth(*card, folder);
    test_gone(*card);
    test_settles(*card);
    test_cuts(*card);
    test_with_fewer_pixels(*card, folder);
    test_walking_person(*card, folder);
    test_moving_shadow(*card, folder);
    test_what_is_remembered(*card);
    test_models_shapes_and_water(*card);
    test_moving_models(*card, folder);
    test_heap(*card);
    test_no_pile(*card);
}
