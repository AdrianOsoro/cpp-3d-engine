// The shadows of what moves. They have maps of their own, half as fine as those of the land. The land's maps are proved in shadow_test and
// shadow_edge_test, so here the same things are thrown once as land and once as moving, and both pictures must agree but for a narrow
// rim at each edge. Then what is new: that the land's maps are left alone, that nothing is done when nobody is near, and that
// someone behind the eye is not forgotten.
#include <algorithm>
#include <cmath>
#include <memory>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/waves.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/figures.hpp"
#include "engine/view/sun_view.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
using Picture = std::vector<std::uint8_t>;

std::vector<Look> looks() {
    std::vector<Look> all(3);
    all[0].empty = true;
    all[1].material.fill(1);
    all[2].material.fill(1);
    return all;
}

Mesh flat_ground() {
    const auto cells = std::make_unique<Cells>();
    for (int x = 0; x < kSectionEdge; ++x) {
        for (int z = 0; z < kSectionEdge; ++z) {
            (*cells)[cell_index(x, 1, z)] = 1;
        }
    }
    return std::make_unique<Mesher>()->build(LookTable(looks()), *cells, {});
}

// A wide floor whose top is at a height of 2 m, a roof over a part of it, and people.
struct Field {
    explicit Field(Card& card) : painter(card, kWidth, kHeight, 1), figures(painter, LookTable(looks()), 1, standing_figure()) {
        painter.draw_film(false);  // what is measured here is light, and not how film shows it
        painter.use_materials(kMaterials);
        const MeshHandle ground = painter.keep(flat_ground());
        for (int i = 0; i < 100; ++i) {
            land.push_back({ground, {(i % 10 - 5) * 32.0, 0, (i / 10 - 5) * 32.0}});
        }
        land.push_back({ground, {-60, 8, -60}, 1});
        painter.draw_shadows(ShadowQuality::normal);
    }
    std::vector<DrawItem> people(const std::vector<Place>& where, const Camera& camera, std::vector<DrawItem>& seen) const {
        std::vector<DrawItem> all;
        for (const Place& at : where) {
            figures.add(posed(at, static_cast<float>(at.x)), camera, 200, seen, &all);
        }
        return all;
    }
    enum class As : std::uint8_t { nothing, land, moving };
    Picture picture(const std::vector<Place>& where, const Camera& camera, As as) {
        std::vector<DrawItem> seen = land, casters = land;
        const std::vector<DrawItem> all = people(where, camera, seen);
        if (as == As::land) {
            casters.insert(casters.end(), all.begin(), all.end());
        }
        painter.throw_shadows(casters, casters);
        painter.throw_moving_shadows(as == As::moving ? std::span(all) : std::span<const DrawItem>());
        painter.draw(camera, seen);
        return painter.rgb();
    }
    CardPainter painter;
    Figures figures;
    std::vector<DrawItem> land;
};
using As = Field::As;

int at(const Picture& picture, int x, int y) { return picture[static_cast<std::size_t>(3 * (y * kWidth + x) + 1)]; }

struct Compared {
    int shaded = 0;   // pixels that the people darken, as land
    int rim = 0;      // of the others: as near to an edge of a shadow as the coarser map may be wrong
    int wrong = 0;    // neither
};
// `around`: so many pixels on each side belong to an edge.
Compared compare(const Picture& without, const Picture& as_land, const Picture& as_moving, int around) {
    Compared out;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            out.shaded += at(without, x, y) - at(as_land, x, y) > 20 ? 1 : 0;
            if (std::abs(at(as_land, x, y) - at(as_moving, x, y)) <= 3) {
                continue;
            }
            int low = 255, high = 0;
            for (int j = std::max(0, y - around); j <= std::min(kHeight - 1, y + around); ++j) {
                for (int i = std::max(0, x - around); i <= std::min(kWidth - 1, x + around); ++i) {
                    low = std::min(low, at(as_land, i, j));
                    high = std::max(high, at(as_land, i, j));
                }
            }
            ++(high - low > 20 ? out.rim : out.wrong);
        }
    }
    return out;
}

// Where the first map ends, further, where the second ends and beyond, and under the roof.
void test_like_the_land(Card& card) {
    struct Case {
        const char* name;
        Place eye, to;
        std::vector<Place> people;
        float angle;
        std::size_t maps;  // that somebody may darken
    };
    const std::vector<Case> cases{
        {"at 5 m", {0, 4, 5}, {0, 2.5, 0}, {{0, 2, 0}, {1.3, 2, 0.4}, {-1.7, 2.3, -0.6}}, 60, 3},
        {"from above", {0, 12, 0.1}, {0, 2, 0}, {{0, 2, 0}, {2.3, 2, 1}, {-2.2, 3.5, -1}}, 50, 3},
        {"where one map ends", {0, 9, 18}, {0, 2, 0}, {{0, 2, 0}, {2, 2, -1}, {-3, 2, -2.5}, {5, 2, 0.2}, {4, 2, -4}}, 35, 2},
        {"at 50 m", {0, 20, 50}, {0, 2, 0}, {{0, 2, 0}, {3, 2, -1}, {-4, 2, -2}}, 12, 1},
        {"half under a roof", {-40, 8, -9}, {-40, 2, -23}, {{-42, 2, -21.5}, {-39, 2, -23.6}, {-36, 2, -28}}, 50, 2},
    };
    for (const Case& one : cases) {
        Field field(card);
        const Camera camera = Camera::looking(one.eye, one.to, one.angle, kWidth, kHeight);
        const Picture without = field.picture(one.people, camera, As::nothing);
        CHECK(field.painter.numbers().moving_shadow_maps == 0);
        Field other(card);
        const Picture as_land = other.picture(one.people, camera, As::land), as_moving = field.picture(one.people, camera, As::moving);
        CHECK(field.painter.numbers().shadow_maps == 0);
        const double away = std::hypot(one.eye.x - one.to.x, one.eye.y - one.to.y, one.eye.z - one.to.z);
        CHECK(field.painter.numbers().moving_shadow_maps == one.maps);  // at 50 m nobody can darken the nearer maps
        const SunRules rules = moving_sun_rules(ShadowQuality::normal);
        const double pixel = 2 * away * static_cast<double>(camera.half_height) / kHeight;
        // An edge is soft over four texels, so it reaches two to each side. On a wall it is stretched by as much as the sun stands steep.
        const SunAxes axes(kAfternoonSun);
        const double stretched = static_cast<double>(std::max(std::abs(axes.steep_right), std::abs(axes.steep_up)));
        const int around = static_cast<int>(std::ceil(2 * stretched * rules.texel(away < 17 ? 1 : 2) / pixel)) + 1;
        const Compared result = compare(without, as_land, as_moving, around);
        std::println("{}: people darken {} pixels; {} differ at an edge, {} elsewhere", one.name, result.shaded, result.rim, result.wrong);
        CHECK(result.shaded > 300 && result.wrong == 0 && result.rim < result.shaded);
    }
}

void test_they_walk(Card& card) {
    Field field(card);
    const Camera camera = Camera::looking({0, 6, 9}, {0, 2, 0}, 60, kWidth, kHeight);
    field.picture({}, camera, As::nothing);
    Picture last;
    for (int i = 0; i < 12; ++i) {
        const std::vector<Place> where{{-2 + i * 0.11, 2, 0}, {1.5, 2, -1 + i * 0.07}};
        const Picture now = field.picture(where, camera, As::moving);
        CHECK(field.painter.numbers().shadow_maps == 0 && field.painter.numbers().moving_shadow_maps == kMovingMaps - 1);  // the first one ends before them
        Field fresh(card);
        fresh.picture({}, camera, As::nothing);
        CHECK(now == fresh.picture(where, camera, As::moving) && now != last);  // nothing is left of where they were
        last = now;
    }
    // They have gone: nothing is drawn, and the picture is as if nobody had been there.
    const Picture empty = field.picture({}, camera, As::moving);
    CHECK(field.painter.numbers().shadow_triangles == 0 && field.painter.numbers().moving_shadow_maps == 0);
    CHECK(empty == Field(card).picture({}, camera, As::nothing));
    field.picture({{150, 2, 0}}, camera, As::moving);  // too far away
    CHECK(field.painter.numbers().shadow_triangles == 0 && field.painter.numbers().moving_shadow_maps == 0);
}

// The sheet of a lamp is drawn anew when somebody in its light moves, and only then; and it never shows how they stood before.
void test_lamp(Card& card) {
    const Camera camera = Camera::looking({0, 6, 9}, {0, 2, 0}, 60, kWidth, kHeight);
    const std::array<Lamp, 1> lamp{{{.at = {0.4, 5.3, 2.2}, .light = {30, 30, 30}, .reach = 12, .shadows = true}}};
    Field field(card);
    field.painter.place_lamps(lamp);
    const auto sheets = [&] { return field.painter.numbers().lamp_shadow_maps; };
    const Picture empty = field.picture({}, camera, As::moving);
    CHECK(sheets() == 1);
    CHECK(field.picture({}, camera, As::moving) == empty && sheets() == 0);
    Picture last = empty;
    for (int i = 0; i < 6; ++i) {
        const std::vector<Place> where{{-2 + i * 0.3, 2, 0}, {1.5, 2, -1 + i * 0.2}};
        const Picture now = field.picture(where, camera, As::moving);
        CHECK(sheets() == 1 && now != last);
        CHECK(field.picture(where, camera, As::moving) == now && sheets() == 0);
        Field fresh(card);
        fresh.painter.place_lamps(lamp);
        CHECK(now == fresh.picture(where, camera, As::moving));
        last = now;
    }
    CHECK(field.picture({}, camera, As::moving) == empty && sheets() == 1);
    field.picture({{40, 2, 0}}, camera, As::moving);  // out of its reach
    CHECK(sheets() == 0);
}

// Where the shadows of the people lie on the floor and how large they are, in metres. The people themselves are left out of the picture.
struct OnFloor {
    double area = 0, x = 0, z = 0;
};
// `shaded`: the same floor, all of it in the shade.
OnFloor on_floor(Field& field, Field& shaded, const std::vector<Place>& where, const Camera& camera) {
    field.painter.throw_shadows(field.land, field.land);
    const auto picture = [&](std::span<const DrawItem> moving) {
        field.painter.throw_moving_shadows(moving);
        field.painter.draw(camera, field.land);
        return field.painter.rgb();
    };
    std::vector<DrawItem> seen;
    const std::vector<DrawItem> all = field.people(where, camera, seen);
    const Picture without = picture({}), with = picture(all);
    shaded.painter.draw(camera, shaded.land);
    const Picture shade = shaded.painter.rgb();
    OnFloor out;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const float right = ((static_cast<float>(x) + 0.5F) * 2 / kWidth - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) * 2 / kHeight) * camera.half_height;
            const Vec3 way = camera.forward + camera.right * right + camera.up * up;
            const double far = (2 - camera.eye.y) / static_cast<double>(way.y);
            // The camera looks straight down, so each pixel shows as much of the floor as any other.
            const double size = far * far * 4 * static_cast<double>(camera.half_width * camera.half_height) / (kWidth * kHeight);
            // How far it is on the way from the sun to full shade. Not the share of its brightness that it has lost: that depends on where
            // one looks from, as each surface mirrors a little of the sun, and so the shadow would seem to move with the eye.
            const int most = at(without, x, y) - at(shade, x, y);
            CHECK(most > 20);
            const double dark = std::max(0.0, static_cast<double>(at(without, x, y) - at(with, x, y)) / most) * size;
            out.area += dark;
            out.x += dark * (camera.eye.x + static_cast<double>(way.x) * far);
            out.z += dark * (camera.eye.z + static_cast<double>(way.z) * far);
        }
    }
    out.x /= out.area;
    out.z /= out.area;
    return out;
}

// Someone walks, each time to another place within a texel. A map knows an edge to half a texel, so by that much the middle of the shadow may
// be off. If it stayed one picture behind it would be off by a whole step, which is three times as much. While they stand and only the
// eye moves, the shadow may not move or change its size at all: that is the shimmer one would see.
void test_no_shimmer(Card& card) {
    Field field(card), shaded(card);
    std::vector<DrawItem> roofs = shaded.land;
    for (DrawItem roof : shaded.land) {
        roof.corner.y += 12;  // above the eye, so that only its shadow is in the picture
        roofs.push_back(roof);
    }
    shaded.painter.throw_shadows(roofs, roofs);
    const double texel = moving_sun_rules(ShadowQuality::normal).texel(1);  // the eye is 7 m above the floor
    for (const bool eye_moves : {false, true}) {
        double least = 1e9, most = 0, furthest = 0;
        OnFloor first;
        for (int i = 0; i < 24; ++i) {
            const double by = (i - 12) * texel * 1.27;
            const Place person{eye_moves ? 0 : by, 2, eye_moves ? 0 : by * 0.6};
            const Place eye{0.5 + (eye_moves ? by : 0), 9, 0.6 + (eye_moves ? by * 0.6 : 0)};
            const OnFloor now = on_floor(field, shaded, {person}, Camera::looking(eye, {eye.x, 2, eye.z - 0.01}, 40, kWidth, kHeight));
            if (i == 0) {
                first = {now.area, now.x - person.x, now.z - person.z};
            }
            least = std::min(least, now.area);
            most = std::max(most, now.area);
            furthest = std::max(furthest, std::hypot(now.x - person.x - first.x, now.z - person.z - first.z));
        }
        std::println("{}: the shadow has {:.4f} to {:.4f} m2, and its middle is off by {:.4f} m at most; a texel has {:.4f}", eye_moves ? "the eye moves" : "someone walks", least, most, furthest, texel);
        CHECK(least > 0.1 && most - least < (eye_moves ? 0.005 : 0.04) * most && furthest < (eye_moves ? 0.05 : 0.5) * texel);
    }
}

// Someone floats behind the eye and above it, towards the sun: only the shadow reaches into the picture.
void test_behind_the_eye(Card& card) {
    Field field(card);
    const double up = 5 / static_cast<double>(kAfternoonSun.y);
    const std::vector<Place> there{{static_cast<double>(kAfternoonSun.x) * up, 7, static_cast<double>(kAfternoonSun.z) * up}};
    const Camera camera = Camera::looking({-0.7, 3.6, -0.7}, {1.2, 2, 1.2}, 70, kWidth, kHeight);
    std::vector<DrawItem> seen;
    CHECK(field.people(there, camera, seen).size() == 1 && seen.empty());
    const Picture without = field.picture(there, camera, As::nothing), with = field.picture(there, camera, As::moving);
    int darker = 0;
    for (int i = 0; i < kWidth * kHeight; ++i) {
        darker += at(without, i % kWidth, i / kWidth) - at(with, i % kWidth, i / kWidth) > 20 ? 1 : 0;
    }
    std::println("someone behind the eye darkens {} pixels", darker);
    CHECK(darker > 500);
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
    test_like_the_land(*card);
    test_they_walk(*card);
    test_lamp(*card);
    test_no_shimmer(*card);
    test_behind_the_eye(*card);
}
