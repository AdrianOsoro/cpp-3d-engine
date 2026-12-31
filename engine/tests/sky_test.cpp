// The sky, the haze and the glow as the graphics card draws them. Nothing appears on the desktop.
#include <algorithm>
#include <array>
#include <cmath>
#include <print>
#include <utility>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/draw/debug_lines.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/tone.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
using Picture = std::vector<std::uint8_t>;

int brightness(const Picture& picture, int x, int y) {
    const auto at = static_cast<std::size_t>(y * kWidth + x) * 3;
    return picture[at] + picture[at + 1] + picture[at + 2];
}
int most_different(const Picture& a, const Picture& b) {
    CHECK(a.size() == b.size());
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}
Place towards(Vec3 v) { return {v.x, v.y, v.z}; }

// The brightest place of the sky lies exactly where the light on the land comes from, and it gets darker away from it.
void test_sun_is_where_light_comes_from(Card& card) {
    const Vec3 sun = afternoon().to_sun;
    CardPainter painter(card, kWidth, kHeight, 1);
    for (const bool extras : {false, true}) {
        painter.draw_glow(extras);
        for (const Vec3 aside : {Vec3{}, Vec3{0.3F, 0, 0}, Vec3{0, -0.2F, 0.3F}}) {
            const Camera camera = Camera::looking({}, towards(sun + aside), 80, kWidth, kHeight);
            painter.draw(camera, {});
            const Picture picture = painter.rgb();
            const float deep = dot(sun, camera.forward);
            const float x = (dot(sun, camera.right) / (deep * camera.half_width) + 1) * 0.5F * kWidth, y = (1 - dot(sun, camera.up) / (deep * camera.half_height)) * 0.5F * kHeight;
            int brightest = 0;
            for (int i = 0; i < kWidth * kHeight; ++i) {
                brightest = std::max(brightest, brightness(picture, i % kWidth, i / kWidth));
            }
            double sum_x = 0, sum_y = 0, count = 0;
            for (int i = 0; i < kWidth * kHeight; ++i) {
                if (brightness(picture, i % kWidth, i / kWidth) >= brightest - 2) {
                    sum_x += i % kWidth + 0.5;
                    sum_y += i / kWidth + 0.5;
                    ++count;
                }
            }
            CHECK(std::hypot(sum_x / count - static_cast<double>(x), sum_y / count - static_cast<double>(y)) < 1.0);
            const int column = static_cast<int>(x), row = static_cast<int>(y);
            CHECK(brightness(picture, column, row) > brightness(picture, column + 20, row) && brightness(picture, column + 20, row) > brightness(picture, column + 60, row));
        }
    }
}

// A wall so far away that all its light is lost on the way looks exactly like the sky it stands before, in every direction. Near
// ones do not.
void test_far_things_become_sky(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.use_materials(std::vector<Material>{{}, {0.02F, 0.02F, 0.02F}});
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].material.fill(1);
    const Cells air{}, stone = [] { Cells all; all.fill(1); return all; }();
    const Borders open = Borders::of(PackedSection::pack(air), air);
    const MeshHandle handle = painter.keep(Mesher().build(LookTable(looks), stone, {&open, &open, &open, &open, &open, &open}));
    for (const Vec3 direction : {Vec3{1, 0.1F, 0.2F}, Vec3{-1, 0.2F, -0.8F}, Vec3{0.1F, 0.02F, 1}, Vec3{0.1F, 0.02F, -1}}) {
        const Camera camera = Camera::looking({}, towards(direction), 80, kWidth, kHeight);
        painter.draw(camera, {});
        const Picture sky = painter.rgb();
        const auto cube = [&](float metres) {
            const float cell = metres / 64;  // half as wide as it is far away
            const Vec3 middle = unit(direction) * metres;
            const float half = cell * kSectionEdge / 2;
            painter.draw(camera, std::vector<DrawItem>{{handle, {middle.x - half, middle.y - half, middle.z - half}, cell, 0}});
            return most_different(painter.rgb(), sky);
        };
        CHECK(cube(300) > 60);
        CHECK(cube(150000) <= 1);
    }
}

// Nothing moves, so no pixel may change, whatever is switched on; and what is switched off again leaves no trace.
void test_still(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 4);
    const Camera camera = Camera::looking({}, {0.5, 0.6, 1}, 80, kWidth, kHeight);
    painter.draw(camera, {});
    const Picture plain = painter.rgb();
    painter.draw_clouds(true);
    painter.draw_glow(true);
    painter.draw(camera, {});
    const Picture first = painter.rgb();
    CHECK(first != plain);
    for (int i = 0; i < 5; ++i) {
        painter.draw(camera, {});
        CHECK(painter.rgb() == first);
    }
    CardPainter other(card, kWidth, kHeight, 4);
    other.draw_clouds(true);
    other.draw_glow(true);
    other.draw(camera, {});
    CHECK(other.rgb() == first);  // the same clouds for everyone
    painter.draw_clouds(false);
    painter.draw_glow(false);
    painter.draw(camera, {});
    CHECK(painter.rgb() == plain);
}

// Clouds that are made little by little: the plain sky until they are finished, then more and more of them, and in the end exactly
// those that are made at once.
void test_clouds_little_by_little(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    const Camera camera = Camera::looking({}, {0.5, 0.6, 1}, 80, kWidth, kHeight);
    const auto look = [&] {
        painter.draw(camera, {});
        return painter.rgb();
    };
    const Picture plain = look();
    CHECK(painter.sky_ready());
    painter.draw_clouds(true, Clouds::little_by_little);
    int before = 0, fading = 0, last = 0;
    Picture now;
    while (!painter.sky_ready()) {
        CHECK(before + fading < 1000);
        now = look();
        const int changed = most_different(now, plain);
        CHECK(changed >= last - 1 && changed <= last + 12);  // no jump
        last = changed;
        ++(changed == 0 ? before : fading);
    }
    painter.draw_clouds(true, Clouds::at_once);  // they are there already
    CHECK(look() == now);
    CardPainter other(card, kWidth, kHeight, 1);
    other.draw_film(false);  // what is measured here is light, and not how film shows it
    other.draw_clouds(true);
    CHECK(other.sky_ready());
    other.draw(camera, {});
    CHECK(other.rgb() == now);
    std::println("clouds little by little: {} pictures without them, then {} until all is there", before, fading);
    CHECK(before > 50 && fading > 30);
    // Whoever is in a hurry in the middle of it gets them at once.
    painter.draw_clouds(false);
    CHECK(look() == plain);
    painter.draw_clouds(true, Clouds::little_by_little);
    CHECK(look() == plain && !painter.sky_ready());
    painter.draw_clouds(true);
    CHECK(painter.sky_ready() && look() == now);
}

// view/daylight says how much light the clouds send down, all together, for it cannot see what the card draws. Here that is measured: the
// sky is looked at all round, and every pixel counts as much as it lights a floor.
void test_clouds_send_light(Card& card) {
    constexpr int kEdge = 200;
    const Daylight& day = afternoon();
    const auto floor_light = [&](bool clouds) {
        CardPainter painter(card, kEdge, kEdge, 1);
        painter.draw_clouds(clouds);
        Vec3 sum;
        for (const Place to : {Place{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 1e-4}}) {
            const Camera camera = Camera::looking({}, to, 90, kEdge, kEdge);
            painter.draw(camera, {});
            const Picture picture = painter.rgb();
            for (int i = 0; i < kEdge * kEdge; ++i) {
                const float x = (static_cast<float>(i % kEdge) + 0.5F) * 2 / kEdge - 1, y = 1 - (static_cast<float>(i / kEdge) + 0.5F) * 2 / kEdge;
                const Vec3 way = camera.forward + camera.right * x + camera.up * y;
                const float square = dot(way, way);
                if (way.y <= 0 || dot(unit(way), day.to_sun) > 0.9998F) {  // the ground, and the sun itself
                    continue;
                }
                const auto shown = [&](int part) { return static_cast<float>(picture[static_cast<std::size_t>(3 * i + part)]) / 255; };
                sum = sum + to_light({shown(0), shown(1), shown(2)}, day.exposure) * (way.y * 4 / (3.14159F * kEdge * kEdge * square * square));
            }
        }
        return sum;
    };
    const Vec3 clear = floor_light(false), cloudy = floor_light(true);
    Vec3 said;
    constexpr int kSteps = 100;
    for (int i = 0; i < kSteps * kSteps; ++i) {
        const float square = (static_cast<float>(i % kSteps) + 0.5F) / kSteps, angle = (static_cast<float>(i / kSteps) + 0.5F) * 6.28319F / kSteps;
        const Vec3 way{std::sqrt(square) * std::cos(angle), std::sqrt(1 - square), std::sqrt(square) * std::sin(angle)};
        said = said + cloudy_sky_towards(day, way) * (1.0F / (kSteps * kSteps));
    }
    std::println("light on a floor: clear sky {:.3f} {:.3f} {:.3f}, with clouds {:.3f} {:.3f} {:.3f}, as said {:.3f} {:.3f} {:.3f}", clear.x, clear.y, clear.z,
                 cloudy.x, cloudy.y, cloudy.z, said.x, said.y, said.z);
    for (const auto part : {&Vec3::x, &Vec3::y, &Vec3::z}) {
        CHECK(std::abs(clear.*part - day.clear_sky_light.*part) < 0.03F * day.clear_sky_light.*part);
        CHECK(std::abs(cloudy.*part - said.*part) < 0.04F * said.*part);
    }
}

// While the head turns, clouds move over the screen as one picture: turned by one pixel, everything lies one pixel further and is
// otherwise the same. Grain finer than a pixel would swim or flicker here instead.
void test_clouds_do_not_swim(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_clouds(true);
    constexpr int kEdge = 60;  // at the middle of the picture a small turn is the same as a shift
    int most = 0;
    double sum = 0, count = 0;
    for (const float around : {0.3F, 1.7F, 2.9F, 4.4F, 5.5F}) {
        const auto look = [&](float turn) {
            const Camera camera = Camera::looking({}, {std::cos(around + turn), 0.14, std::sin(around + turn)}, 40, kWidth, kHeight);
            painter.draw(camera, {});
            return std::pair(painter.rgb(), camera.half_width);
        };
        const auto [before, half_width] = look(0);
        const Picture after = look(2 * half_width / kWidth).first;  // to the right, so that things move to the left
        for (int y = kHeight / 2 - kEdge / 2; y < kHeight / 2 + kEdge / 2; ++y) {
            for (int x = kWidth / 2 - kEdge; x < kWidth / 2 + kEdge; ++x) {
                const int changed = std::abs(brightness(before, x + 1, y) - brightness(after, x, y));
                most = std::max(most, changed);
                sum += changed;
                ++count;
            }
        }
    }
    std::println("turned by one pixel, the clouds change by {:.2f} of 765, at most {}", sum / count, most);
    CHECK(sum / count < 3);  // of which dithering is about 1.5
    CHECK(most < 24);
}

// Without dithering, a clear sky has broad stripes of one colour with a sharp step in between.
void test_no_bands(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    painter.draw(Camera::looking({}, {0.5, 0.5, 1}, 30, kWidth, kHeight), {});
    const Picture picture = painter.rgb();
    int longest = 0;
    for (int y = 0; y < kHeight; ++y) {
        int run = 0;
        for (int x = 1; x < kWidth; ++x) {
            const auto at = static_cast<std::size_t>(y * kWidth + x) * 3;
            run = std::equal(picture.begin() + static_cast<std::ptrdiff_t>(at), picture.begin() + static_cast<std::ptrdiff_t>(at) + 3, picture.begin() + static_cast<std::ptrdiff_t>(at) - 3) ? run + 1 : 0;
            longest = std::max(longest, run);
        }
    }
    std::println("longest run of one colour in a clear sky: {} pixels", longest);
    CHECK(longest < 40);
}

// A line for finding faults has the colour that it was given, whatever the light of the day and the curve of finish.frag are, and it does
// not shine on what lies beside it.
void test_lines_keep_their_colour(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    const Camera camera = Camera::looking({}, {1, 0.3, 0.4}, 80, kWidth, kHeight);
    for (const bool glow : {false, true}) {
        painter.draw_glow(glow);
        painter.show_lines({});
        painter.draw(camera, {});
        const Picture without = painter.rgb();
        for (const Colour colour : {Colour{255, 0, 0}, Colour{0, 255, 0}, Colour{40, 80, 255}, Colour{255, 255, 255}, Colour{200, 120, 40}, Colour{0, 0, 0}}) {
            DebugLines lines;
            const Vec3 middle = camera.forward * 10.0F + camera.up * 0.013F;  // not on the border of two rows
            const Vec3 left = middle - camera.right * 4.0F, right = middle + camera.right * 4.0F;
            lines.line(towards(left), towards(right), colour);
            painter.show_lines(lines);
            painter.draw(camera, {});
            const Picture with = painter.rgb();
            const std::array<int, 3> wanted{colour.red, colour.green, colour.blue};
            int best = 1000, beside = 0;
            for (int y = 0; y < kHeight; ++y) {
                const std::size_t at = static_cast<std::size_t>(y * kWidth + kWidth / 2) * 3;
                int off = 0, changed = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    off = std::max(off, std::abs(with[at + i] - wanted[i]));
                    changed = std::max(changed, std::abs(with[at + i] - without[at + i]));
                }
                best = std::min(best, off);
                beside = std::abs(y - kHeight / 2) > 2 ? std::max(beside, changed) : beside;
            }
            std::println("a line of {} {} {}{}: {} away from its colour, and beside it the sky changes by {}", wanted[0], wanted[1], wanted[2], glow ? " with glow" : "", best, beside);
            CHECK(best <= (glow ? 60 : 3));  // the sky's light that goes astray lies on a line too, most of all on a black one
            // Film shows full white or red only of very strong light, so with glow such a line has a faint rim. With the curve before AgX that was 1.
            const bool white = std::ranges::min(wanted) == 255;
            CHECK(beside <= (!glow ? 1 : white ? 8 : 2));
        }
    }
}

// A thin cloud thickens smoothly. If the map of the clouds had too few steps of brightness, each would show as a line round the cloud,
// like the lines of height on a hiker's map: between two lines nothing would change. So this looks closely at the edge of a thin
// cloud straight above, and counts how often two neighbouring places within it are equally bright.
void test_no_lines_in_clouds(Card& card) {
    constexpr int kPlace = 16;  // pixels, half as wide as one texel of the map in this view. The mean of so many is free of dithering
    CardPainter painter(card, kWidth, kHeight, 1);
    const Camera camera = Camera::looking({}, {-0.035, 1, -0.18}, 1, kWidth, kHeight);
    painter.draw(camera, {});
    const Picture clear = painter.rgb();
    painter.draw_clouds(true);
    painter.draw(camera, {});
    const Picture cloudy = painter.rgb();
    const auto cloud_at = [&](int column, int row) {
        double sum = 0;
        for (int i = 0; i < kPlace * kPlace; ++i) {
            const int x = column * kPlace + i % kPlace, y = row * kPlace + i / kPlace;
            sum += brightness(cloudy, x, y) - brightness(clear, x, y);
        }
        return sum / (kPlace * kPlace);
    };
    int pairs = 0, equal = 0;
    for (int row = 0; row < kHeight / kPlace; ++row) {
        for (int column = 1; column < kWidth / kPlace; ++column) {
            const double left = cloud_at(column - 1, row), here = cloud_at(column, row);
            if (left > 2 && here > 2) {
                ++pairs;
                equal += std::abs(here - left) < 0.15 ? 1 : 0;
            }
        }
    }
    std::println("in a thin cloud {} of {} neighbouring places are equally bright", equal, pairs);
    CHECK(pairs > 200);
    CHECK(equal * 20 < pairs);  // with 8 bits for each number of the map it was one in two
}

// Clouds are only above the horizon. Where no land is loaded one also sees below it, and there every column of pixels must look as it
// does without clouds: the map of the clouds must not show them again, as in a mirror.
void test_no_clouds_below_horizon(Card& card) {
    CardPainter painter(card, kWidth, kHeight, 1);
    std::array<std::vector<Picture>, 2> seen;
    constexpr std::array<Vec3, 4> kLooks{Vec3{1, -0.3F, 0.2F}, Vec3{-0.2F, -0.3F, 1}, Vec3{-1, -0.3F, -0.2F}, Vec3{0.2F, -0.3F, -1}};
    for (const bool clouds : {false, true}) {
        painter.draw_clouds(clouds);
        for (const Vec3 look : kLooks) {
            painter.draw(Camera::looking({}, towards(look), 80, kWidth, kHeight), {});
            seen[clouds ? 1 : 0].push_back(painter.rgb());
        }
    }
    int most = 0, striped = 0, clouded = 0;
    for (std::size_t i = 0; i < kLooks.size(); ++i) {
        const Camera camera = Camera::looking({}, towards(kLooks[i]), 80, kWidth, kHeight);
        for (int x = 0; x < kWidth; ++x) {
            int here = 0;
            for (int y = 0; y < kHeight; ++y) {
                const float right = (2 * (static_cast<float>(x) + 0.5F) / kWidth - 1) * camera.half_width, up = (1 - 2 * (static_cast<float>(y) + 0.5F) / kHeight) * camera.half_height;
                const Vec3 direction = camera.forward + camera.right * right + camera.up * up;
                const int changed = std::abs(brightness(seen[1][i], x, y) - brightness(seen[0][i], x, y));
                (direction.y < 0 ? here : clouded) = std::max(direction.y < 0 ? here : clouded, changed);
            }
            most = std::max(most, here);
            striped += here > 0 ? 1 : 0;
        }
    }
    std::println("below the horizon clouds change {} of {} columns, by at most {} of 765; above it by {}", striped, kWidth * static_cast<int>(kLooks.size()), most, clouded);
    CHECK(most == 0);
    CHECK(clouded > 30);  // or there would be nothing to test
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
    test_sun_is_where_light_comes_from(*card);
    test_far_things_become_sky(*card);
    test_still(*card);
    test_clouds_little_by_little(*card);
    test_clouds_send_light(*card);
    test_clouds_do_not_swim(*card);
    test_no_bands(*card);
    test_no_lines_in_clouds(*card);
    test_no_clouds_below_horizon(*card);
    test_lines_keep_their_colour(*card);
    std::println("sky, haze and glow: all as they should be");
}
