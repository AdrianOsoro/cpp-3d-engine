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
            figures.add(Pose{at, static_cast<float>(at.x), 0}, camera, 200, seen, &all);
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

// Near, further, at the border between the two maps and beyond, and under the roof.
void test_like_the_land(Card& card) {
    struct Case {
        const char* name;
        Place eye, to;
        std::vector<Place> people;
        float angle;
    };
    const std::vector<Case> cases{
        {"at 5 m", {0, 4, 5}, {0, 2.5, 0}, {{0, 2, 0}, {1.3, 2, 0.4}, {-1.7, 2.3, -0.6}}, 60},
        {"from above", {0, 12, 0.1}, {0, 2, 0}, {{0, 2, 0}, {2.3, 2, 1}, {-2.2, 3.5, -1}}, 50},
        {"where one map ends", {0, 9, 18}, {0, 2, 0}, {{0, 2, 0}, {2, 2, -1}, {-3, 2, -2.5}, {5, 2, 0.2}, {4, 2, -4}}, 35},
        {"at 50 m", {0, 20, 50}, {0, 2, 0}, {{0, 2, 0}, {3, 2, -1}, {-4, 2, -2}}, 12},
        {"half under a roof", {-40, 8, -9}, {-40, 2, -23}, {{-42, 2, -21.5}, {-39, 2, -23.6}, {-36, 2, -28}}, 50},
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
        CHECK(field.painter.numbers().moving_shadow_maps == (away > 40 ? 1 : 2));  // at 50 m nobody can darken the near map
        const SunRules rules = moving_sun_rules(ShadowQuality::normal);
        const double pixel = 2 * away * static_cast<double>(camera.half_height) / kHeight;
        // An edge is soft over four texels, so it reaches two to each side. On a wall it is stretched by as much as the sun stands steep.
        const SunAxes axes(kAfternoonSun);
        const double stretched = static_cast<double>(std::max(std::abs(axes.steep_right), std::abs(axes.steep_up)));
        const int around = static_cast<int>(std::ceil(2 * stretched * rules.texel(away < 17 ? 0 : 1) / pixel)) + 1;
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
        CHECK(field.painter.numbers().shadow_maps == 0 && field.painter.numbers().moving_shadow_maps == kMovingMaps);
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
    test_behind_the_eye(*card);
}
