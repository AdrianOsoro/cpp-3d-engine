// The thrown light of view/bounced_light.hpp as the graphics card shows it, against the same light told another way: as that of the sky.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/view/probe_picture.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kEdge = 200;
using Picture = std::vector<std::uint8_t>;
using Light = std::array<Vec3, 6>;
constexpr Light kSome{{{0.5F, 0.2F, 0.1F}, {0.1F, 0.3F, 0.4F}, {0.2F, 0.5F, 0.3F}, {0.4F, 0.4F, 0.1F}, {0.3F, 0.15F, 0.5F}, {0.2F, 0.2F, 0.2F}}};

Daylight only(const Light& light) {
    Daylight day = afternoon();
    day.sun_light = {}, day.sky_light = light;
    soften(day);
    return day;
}

struct Stage {
    explicit Stage(Card& card, int samples = 1) : painter(card, kEdge, kEdge, samples), round(painter.keep_shape(ball(64))) {
        painter.draw_shadows(ShadowQuality::off), painter.draw_film(false);
    }
    // A dull ball of one metre round (0, 2, 0), from the south and a little above.
    Picture take(const Light& sky) {
        painter.use_daylight(only(sky));
        const Camera camera{.eye = {0, 2.6, 2.6}, .forward = unit({0, -0.6F, -2.6F}), .right = {1, 0, 0}, .up = unit({0, 2.6F, -0.6F}), .half_width = 0.4F, .half_height = 0.4F, .nearest = 0.1F};
        const std::array<ShapeThing, 1> thing{{{placement({{0, 2, 0}, {}}, camera.eye), {.red = 0.7F, .green = 0.7F, .blue = 0.7F}}}};
        painter.place_shapes(std::array<ShapeGroup, 1>{{{.shape = round, .things = thing}}});
        painter.draw(camera, {});
        return painter.rgb();
    }
    CardPainter painter;
    ShapeHandle round;
};

constexpr ProbeBox kBox{.low = {-3, 0, -3}, .counts = {4, 3, 5}, .apart = 2};
std::vector<Probe> all_with(const Light& light, float counts = 1) { return std::vector<Probe>(4 * 3 * 5, Probe{.light = light, .counts = counts}); }

int most_apart(const Picture& a, const Picture& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}
std::array<int, 3> at(const Picture& picture, int x, int y) {
    const std::size_t i = static_cast<std::size_t>(y * kEdge + x) * 3;
    return {picture[i], picture[i + 1], picture[i + 2]};
}

void test_the_same_everywhere(Card& card) {
    Stage stage(card);
    constexpr Light kNone{};
    const Picture dark = stage.take(kNone), by_sky = stage.take(kSome);
    CHECK(most_apart(dark, by_sky) > 60);
    stage.painter.throw_light({kBox, all_with(kSome)});
    // The sky behind the ball is dark now, and that is right: so only the ball is compared.
    const Picture by_probes = stage.take(kNone);
    int most = 0;
    for (int y = 70; y < 130; ++y) {
        for (int x = 70; x < 130; ++x) {
            const auto a = at(by_sky, x, y), b = at(by_probes, x, y);
            for (std::size_t i = 0; i < 3; ++i) {
                most = std::max(most, std::abs(a[i] - b[i]));
            }
        }
    }
    std::println("from probes and from the sky: at most {} of 255 apart", most);
    CHECK(most <= 2);
    // Probes that lie within something say nothing, and far from the box there is the sky; and so it is once they are gone.
    stage.painter.throw_light({kBox, all_with({}, 0)});
    CHECK(most_apart(stage.take(kSome), by_sky) == 0);
    ProbeBox far = kBox;
    far.low.x += 100;
    stage.painter.throw_light({far, all_with({})});
    CHECK(most_apart(stage.take(kSome), by_sky) == 0);
    stage.painter.throw_light({});
    CHECK(most_apart(stage.take(kSome), by_sky) == 0);
}

// Cells know too how much of the sky gets to a place, and in a closed house it is nothing. But probes have seen the house themselves: what they say is not
// darkened once more.
void test_cells_do_not_darken_twice(Card& card) {
    Stage stage(card);
    stage.painter.throw_light({kBox, all_with(kSome)});
    const Picture open = stage.take({});
    std::vector<LitTexels> texels(8);
    std::vector<LitSection> changed;
    for (int i = 0; i < 8; ++i) {
        LitTexels& to = texels[static_cast<std::size_t>(i)];
        for (std::size_t k = 0; k < to.size(); k += 4) {
            to[k] = to[k + 1] = to[k + 3] = 0, to[k + 2] = 255;  // all of it open, and all of it dark
        }
        changed.push_back({.at = Int3{i & 1, i >> 1 & 1, i >> 2} - Int3{1, 1, 1}, .texels = &to});
    }
    stage.painter.light_cells({.low = {-1, -1, -1}, .sections = {2, 2, 2}, .glow = {1, 1, 1}, .changed = changed});
    const Picture closed = stage.take({});
    std::println("in cells that the sky does not reach, the probes' light is at most {} of 255 away from what it is without cells", most_apart(open, closed));
    CHECK(most_apart(open, closed) <= 1);
    stage.painter.throw_light({});  // without probes the cells are asked as ever
    const auto dark = at(stage.take(kSome), 100, 100);
    std::println("and without probes it is dark there: {} {} {}", dark[0], dark[1], dark[2]);
    CHECK(std::ranges::max(dark) <= 2);
}

// A house of cells beyond the fine grid: there is only the coarse one, which knows no walls, so the cells say that it is dark there. And what the sky reaches at least a little
// gets all that the coarse one says.
void test_cells_beyond_the_fine_grid(Card& card) {
    ProbeBox aside = kBox;
    aside.low.x += 30;
    const ProbeBox wide{.low = {-19, -4, -23}, .counts = {6, 3, 5}, .apart = 8};
    std::vector<Probe> round(6 * 3 * 5);
    std::ranges::fill(round, Probe{.light = kSome, .counts = 1});
    const auto with_sky = [&](std::uint8_t open) {
        Stage stage(card);
        stage.painter.throw_light({.box = aside, .probes = all_with(kSome), .wide = wide, .wide_probes = round});
        std::vector<LitTexels> texels(8);
        std::vector<LitSection> changed;
        for (int i = 0; i < 8; ++i) {
            LitTexels& to = texels[static_cast<std::size_t>(i)];
            for (std::size_t k = 0; k < to.size(); k += 4) {
                to[k] = open, to[k + 1] = to[k + 3] = 0, to[k + 2] = 255;
            }
            changed.push_back({.at = Int3{i & 1, i >> 1 & 1, i >> 2} - Int3{1, 1, 1}, .texels = &to});
        }
        stage.painter.light_cells({.low = {-1, -1, -1}, .sections = {2, 2, 2}, .glow = {1, 1, 1}, .changed = changed});
        return std::ranges::max(at(stage.take({}), 100, 100));
    };
    const int closed = with_sky(0), half = with_sky(128), open = with_sky(255);
    std::println("beyond the fine grid, in cells that the sky does not reach: {} of 255; where half of it does: {}, all of it: {}", closed, half, open);
    CHECK(closed <= 2 && half > 60 && std::abs(half - open) <= 1);
}

// Each probe another light: every point of the ball gets what light_on() says.
// `along`: so far beside the ball the fine grid lies, and then the coarse one round it says more and more.
// `walled`: two walls that are not drawn go through the ball's place, so that the card has to find its way through cuts and pieces as well.
void test_as_reckoned(Card& card, double along, bool walled) {
    Stage stage(card);
    ProbeBox box = kBox;
    box.low.x += along;
    const ProbeBox wide{.low = {-19, -4, -23}, .counts = {6, 3, 5}, .apart = 8};
    std::vector<Probe> round(6 * 3 * 5);
    for (std::size_t i = 0; i < round.size(); ++i) {
        for (std::size_t side = 0; side < 6; ++side) {
            round[i].light[side] = Vec3{static_cast<float>(i % 3), static_cast<float>(i % 5), static_cast<float>(i % 7)} * 0.08F + Vec3{0.05F, 0.03F, 0.04F};
        }
        round[i].counts = i % 11 == 0 ? 0.0F : 1.0F;
    }
    std::vector<Probe> probes = all_with({});
    for (std::size_t i = 0; i < probes.size(); ++i) {
        for (std::size_t side = 0; side < 6; ++side) {
            probes[i].light[side] = Vec3{static_cast<float>(i % 4), static_cast<float>(i / 20), static_cast<float>(i / 4 % 5)} * 0.12F + Vec3{0.02F, 0.02F, 0.02F} * static_cast<float>(side);
        }
        probes[i].counts = i % 7 == 0 ? 0.0F : 1.0F;
    }
    Jobs jobs(1);
    const auto walls_of = [&](const ProbeBox& grid, std::span<const Probe> of) {
        const Vec3 ball = Place{0, 2, 0} - grid.low;
        std::vector<Vec3> walls;
        for (const auto& [low, right, up] : {std::array{Vec3{0.07F, -40, -40}, Vec3{0, 80, 0}, Vec3{0, 0, 80}}, std::array{Vec3{-40, 0.35F, -40}, Vec3{0, 0, 80}, Vec3{80, 0, 20}}}) {
            for (const float off : {0.0F, -0.02F}) {  // both faces of a thin one
                const Vec3 at = ball + low + unit(cross(right, up)) * off, a = off == 0 ? right : up, b = off == 0 ? up : right;
                walls.insert(walls.end(), {at, at + a, at + a + b, at, at + a + b, at + b});
            }
        }
        return ProbeWalls({}, grid.counts, grid.apart, walls, [&](std::size_t i) { return of[i].counts > 0; }, jobs);
    };
    const ProbeWalls fine_walls = walled ? walls_of(box, probes) : ProbeWalls{};
    const LightProbes all{.box = box, .probes = probes, .wide = wide, .wide_probes = round, .walls = &fine_walls};
    stage.painter.throw_light(all);
    std::println("the grid lies {} m aside, {} cuts", along, fine_walls.cuts().size());
    CHECK(!walled || fine_walls.cuts().size() > 8);
    const Picture shown = stage.take({});
    // How bright a picture shows a light: the same ball under the same light from everywhere, brighter and brighter.
    std::vector<std::pair<float, Picture>> scale;
    for (float light = 0.02F; light < 1.5F; light *= 1.15F) {
        Light grey;
        grey.fill({light, light, light});
        stage.painter.throw_light({kBox, all_with(grey)});
        scale.emplace_back(light, stage.take({}));
    }
    const Daylight day = only({});
    double worst = 0;
    for (const auto& [x, y] : {std::pair{100, 100}, {75, 100}, {125, 100}, {100, 78}, {100, 122}, {80, 79}, {80, 92}}) {  // none within a pixel of a wall: there the eye's side counts
        // Where the look through that point meets the ball.
        const Vec3 forward = unit({0, -0.6F, -2.6F}), up = unit({0, 2.6F, -0.6F}), from{0, 0.6F, 2.6F};
        const float right = (2 * (static_cast<float>(x) + 0.5F) / kEdge - 1) * 0.4F, high = (1 - 2 * (static_cast<float>(y) + 0.5F) / kEdge) * 0.4F;
        const Vec3 way = unit(forward + Vec3{right, 0, 0} + up * high);
        const float half = dot(from, way), far = -half - std::sqrt(half * half - dot(from, from) + 1);
        const Vec3 normal = from + way * far;
        const Vec3 light = light_on(all, day, Place{0, 2, 0} + normal, normal);
        const auto is = at(shown, x, y);
        const auto shows = [&](int value, std::size_t colour) {
            const auto next = std::ranges::find_if(scale, [&](const auto& one) { return at(one.second, x, y)[colour] >= value; });
            CHECK(next != scale.end() && next != scale.begin());
            const double darker = at((next - 1)->second, x, y)[colour], brighter = at(next->second, x, y)[colour];
            return std::lerp(static_cast<double>((next - 1)->first), static_cast<double>(next->first), (value - darker) / (brighter - darker));
        };
        const double red = shows(is[0], 0) / static_cast<double>(light.x), green = shows(is[1], 1) / static_cast<double>(light.y), blue = shows(is[2], 2) / static_cast<double>(light.z);
        std::println("{} {}: {} {} {}, reckoned {:.3f} {:.3f} {:.3f}, shown {:.2f} {:.2f} {:.2f} times that", x, y, is[0], is[1], is[2], light.x, light.y, light.z, red, green, blue);
        worst = std::max({worst, std::abs(red - 1), std::abs(green - 1), std::abs(blue - 1)});
    }
    CHECK(worst < 0.04);
}

// Whoever works the light out packs it for the card as well, so the thread that draws only hands it on.
void test_handed_on(Card& card) {
    Stage stage(card);
    Jobs jobs;
    BouncedLight light({.low = {-20, 0.5, -20}, .counts = {21, 5, 21}, .apart = 2});
    Shape wall;
    wall.corners = {{.at = {0.3F, -1, -30}}, {.at = {0.3F, 9, -30}}, {.at = {0.3F, 9, 30}}, {.at = {0.3F, -1, 30}}};
    wall.triangles = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
    for (int i = -6; i < 6; ++i) {
        light.add(wall, {{static_cast<double>(i) * 3, 0, 0}, {}}, {0.5F, 0.4F, 0.3F});
    }
    LightProbes packed = light.under(afternoon(), jobs), plain = packed;
    CHECK(packed.picture != nullptr);
    plain.picture = nullptr;
    stage.painter.throw_light(plain);
    const Picture should = stage.take({});
    stage.painter.throw_light({});
    const auto took = [&](const LightProbes& what) {
        double least = 1e9;
        for (int i = 0; i < 20; ++i) {
            const auto began = std::chrono::steady_clock::now();
            stage.painter.throw_light(what);
            least = std::min(least, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        }
        return least;
    };
    const double with = took(packed), without = took(plain);
    std::println("{} probes, {} cuts, {} kB for the card: handing them on takes {:.3f} ms, and {:.3f} ms if they still have to be packed", packed.count(), packed.walls->cuts().size(), packed.picture->numbers.size() * 2 / 1024, with, without);
    stage.painter.throw_light(packed);
    CHECK(most_apart(stage.take({}), should) == 0);
    CHECK(with < without / 10);
}

// A closed room under a bright sky, from within. Its faces go on a hair past each other, as those of cells do: where two walls meet, a point of one may lie on the plane of the
// other or just behind it, and there it would be lit from outside. With more samples than one a face that touches only the edge of a pixel is even asked for the light at the middle
// of that pixel, which may lie far beyond the face. Whoever looks along the corners would see a dotted line.
void test_corners_of_a_dark_room(Card& card, int samples) {
    Stage stage(card, samples);
    Jobs jobs;
    constexpr float kHair = 0.002F, kThick = 0.5F;
    const auto room = [](Vec3 half, bool inwards) {
        Shape shape;
        for (int axis = 0; axis < 3; ++axis) {
            for (const float sign : {-1.0F, 1.0F}) {
                const auto along = [](int which, float much) { return Vec3{which == 0 ? much : 0, which == 1 ? much : 0, which == 2 ? much : 0}; };
                const auto of = [&](int which) { return which == 0 ? half.x : which == 1 ? half.y : half.z; };
                const int next = (axis + 1) % 3, last = (axis + 2) % 3;
                const Vec3 out = along(axis, sign), middle = out * of(axis), a = along(next, of(next) + kHair), b = along(last, sign * (of(last) + kHair));
                const auto first = static_cast<std::uint32_t>(shape.corners.size());
                for (const Vec3 at : {middle - a - b, middle + a - b, middle + a + b, middle - a + b}) {
                    shape.corners.push_back({.at = at, .normal = out * (inwards ? -1.0F : 1.0F)});
                }
                for (const std::uint32_t i : {0U, 1U, 2U, 0U, 2U, 3U}) {
                    shape.triangles.push_back(first + i);
                }
                if (inwards) {
                    std::ranges::reverse(shape.triangles.end() - 6, shape.triangles.end());
                }
            }
        }
        return shape;
    };
    const Vec3 half{3.3F, 2.3F, 3.7F};
    const Shape within = room(half, true), without = room(half + Vec3{kThick, kThick, kThick}, false);
    const ShapeHandle shown = stage.painter.keep_shape(within);
    Light bright;
    bright.fill({1, 1, 1});
    const Daylight day = only(bright);
    stage.painter.use_daylight(day);
    int lit = 0, most = 0;
    for (const double aside : {0.0, 0.31, 0.77}) {  // the walls lie otherwise among the probes each time
        const Transform stands{{aside, 2.6, aside / 2}, {}};
        BouncedLight light({.low = {-9, 0.5, -9}, .counts = {10, 5, 10}, .apart = 2});
        light.add(within, stands, {0.5F, 0.5F, 0.5F});
        light.add(without, stands, {0.5F, 0.5F, 0.5F});
        stage.painter.throw_light(light.under(day, jobs));
        for (int turn = 0; turn < 12; ++turn) {
            const float angle = static_cast<float>(turn) * 0.5236F + 0.1F;
            const Vec3 forward = unit({std::sin(angle), turn % 2 == 0 ? 0.4F : -0.4F, -std::cos(angle)}), right = unit(cross(forward, {0, 1, 0}));
            const Camera camera{.eye = stands.at + Vec3{0.7F, 0.2F, -0.4F}, .forward = forward, .right = right, .up = cross(right, forward), .half_width = 0.9F, .half_height = 0.9F, .nearest = 0.1F};
            const std::array<ShapeThing, 1> thing{{{placement(stands, camera.eye), {.red = 0.7F, .green = 0.7F, .blue = 0.7F}}}};
            stage.painter.place_shapes(std::array<ShapeGroup, 1>{{{.shape = shown, .things = thing}}});
            stage.painter.draw(camera, {});
            const Picture picture = stage.painter.rgb();
            for (std::size_t i = 0; i < picture.size(); i += 3) {
                lit += picture[i] > 8 ? 1 : 0, most = std::max<int>(most, picture[i]);
            }
        }
    }
    std::println("in a closed room under a bright sky, with {} samples, {} points of {} are lit, the brightest by {} of 255", samples, lit, 36 * kEdge * kEdge, most);
    CHECK(lit == 0);
    stage.painter.forget_shape(shown);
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
    test_the_same_everywhere(*card);
    test_cells_do_not_darken_twice(*card);
    test_cells_beyond_the_fine_grid(*card);
    test_handed_on(*card);
    test_corners_of_a_dark_room(*card, 1);
    test_corners_of_a_dark_room(*card, 8);
    for (const double along : {0.0, 4.5, 30.0}) {  // within the fine grid, between both, and only in the coarse one
        test_as_reckoned(*card, along, false);
        test_as_reckoned(*card, along, true);
    }
    std::println("ok");
}
