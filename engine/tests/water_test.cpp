// Water as the graphics card draws it: as cells of a world, and as a plain surface without any cells. Nothing appears on the desktop.
#include <algorithm>
#include <array>
#include <cmath>
#include <print>
#include <ranges>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
using Picture = std::vector<std::uint8_t>;
enum : CellId { air, wet, ground, wall, kKinds };

constexpr Water kMuddy{.red = 0.05F, .green = 0.11F, .blue = 0.12F, .sees = 1.2F, .rough = 0.09F, .wind_east = 2.5F, .wind_south = 1.2F};
constexpr Water kClear{.red = 0.01F, .green = 0.05F, .blue = 0.06F, .sees = 12, .rough = 0.09F, .wind_east = 2.5F, .wind_south = 1.2F};

std::vector<Look> looks_for(bool far) {
    std::vector<Look> looks(kKinds);
    looks[air].empty = true;
    looks[wet].layer = Layer::water;
    for (const CellId id : {wet, ground, wall}) {
        looks[id].material.fill(id);
        looks[id].body = id;
    }
    return far ? far_looks(looks) : looks;
}

// One section that is full of the same.
Mesh full_of(CellId id, bool far = false) {
    const Cells nothing{};
    const Borders open = Borders::of(PackedSection::pack(nothing), nothing);
    Cells all;
    all.fill(id);
    return Mesher().build(LookTable(looks_for(far)), all, {&open, &open, &open, &open, &open, &open});
}

// A lake with its surface at the height 0. What is in it, each test says.
struct Lake {
    CardPainter painter;
    std::vector<DrawItem> items;
    std::vector<WaterSurface> surfaces;
    explicit Lake(Card& card, Water water, int samples = 1) : painter(card, kWidth, kHeight, samples) {
        painter.use_materials(std::vector<Material>{{}, {.red = 0.05F, .green = 0.11F, .blue = 0.12F, .water = 1}, {0.25F, 0.2F, 0.15F}, {0.6F, 0.6F, 0.6F}});
        painter.use_waters(std::vector<Water>{water});
    }
    // A cube whose upper side is at `top`.
    void put(CellId id, float cell, double west, double top, double north, bool far = false) {
        items.push_back({painter.keep(full_of(id, far)), {west, top - static_cast<double>(cell) * kSectionEdge, north}, cell, 0});
    }
    Picture through(const Camera& camera, double seconds = 0) {
        painter.lay_waters(surfaces, seconds);
        painter.draw(camera, items);
        return painter.rgb();
    }
    Picture seen(Vec3 towards, float height = 4, double seconds = 0) { return through(Camera::looking({0, height, 0}, {towards.x, height + towards.y, towards.z}, 40, kWidth, kHeight), seconds); }
};

// 512 metres of cells, or a surface without cells, over a bed `deep` below. The water of far land `hides` its bed, so there is none.
struct WideLake : Lake {
    WideLake(Card& card, Water water, bool cells, float deep = 3, bool hides = false) : Lake(card, water) {
        if (cells) {
            put(wet, 16, -256, 0, -256, hides);
        } else {
            surfaces.push_back({{-256, 0, -256}, {0, 0, 512}, {512, 0, 0}, 1});
        }
        if (!hides) {
            put(ground, 16, -256, static_cast<double>(-deep), -256);
        }
    }
};

// Of the 40 rows in the middle, so that the horizon stays out of it.
Vec3 mean(const Picture& picture, int from_x = 0, int to_x = kWidth, int from_y = kHeight / 2 - 20, int to_y = kHeight / 2 + 20) {
    Vec3 sum;
    for (int y = from_y; y < to_y; ++y) {
        for (int x = from_x; x < to_x; ++x) {
            const auto i = static_cast<std::size_t>(y * kWidth + x) * 3;
            sum = sum + Vec3{static_cast<float>(picture[i]), static_cast<float>(picture[i + 1]), static_cast<float>(picture[i + 2])};
        }
    }
    return sum * (1 / static_cast<float>((to_x - from_x) * (to_y - from_y)));
}
float light_of(Vec3 colour) { return colour.x + colour.y + colour.z; }
float apart(Vec3 a, Vec3 b) { return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)}); }
double apart(const Picture& a, const Picture& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}
const Vec3 kAwayFromSun = unit({-afternoon().to_sun.x, 0, -afternoon().to_sun.z});  // there nothing glitters

// A game without any cells sees the same lake as one whose lake is made of them.
void test_without_cells(Card& card) {
    for (const Water water : {kMuddy, kClear}) {
        WideLake cells(card, water, true), surface(card, water, false);
        for (const Vec3 towards : {Vec3{0.3F, -0.4F, 1}, Vec3{-1, -2, 0.2F}, afternoon().to_sun * -1}) {
            const Picture one = cells.seen(towards), other = surface.seen(towards);
            const int most = std::ranges::max(std::views::zip_transform([](int a, int b) { return std::abs(a - b); }, one, other));
            std::println("a lake of cells and one without differ by {:.3f} of 255, and by {} in one pixel", apart(one, other), most);
            CHECK(apart(one, other) < 0.5 && most < 10);  // the triangles are not the same, so far away they round differently
        }
    }
    // It has one side. From below nothing is there, and one that stands on its edge is seen as well.
    WideLake lake(card, kMuddy, false);
    lake.items.clear();
    const Picture with = lake.seen({0.3F, 1, 1}, -4);
    lake.surfaces.clear();
    CHECK(with == lake.seen({0.3F, 1, 1}, -4));
    const Picture without = lake.seen({0, 0, -1});
    lake.surfaces = {{{-5, 0, -10}, {10, 0, 0}, {0, 10, 0}, 1}};
    CHECK(lake.seen({0, 0, -1}) != without);
}

// From above one sees into the water, at a flat angle the sky in it.
void test_flat_angles_mirror(Card& card) {
    WideLake lake(card, kMuddy, true);
    float before = 0;
    for (const float down : {4.0F, 0.4F, 0.15F}) {
        const Vec3 colour = mean(lake.seen({kAwayFromSun.x, -down, kAwayFromSun.z}));
        std::println("looking down {:.2f} for each metre ahead: {:.0f} {:.0f} {:.0f}", down, colour.x, colour.y, colour.z);
        CHECK(light_of(colour) > before + 10);
        before = light_of(colour);
    }
}

// Near water shows its bed, far water hides it: at the border of the two nobody may see a difference.
void test_same_near_and_far(Card& card) {
    WideLake near(card, kMuddy, true, 3, false), far(card, kMuddy, true, 3, true);
    for (const Vec3 towards : {Vec3{0.3F, -0.4F, 1}, Vec3{-1, -0.35F, 0.2F}}) {
        const float difference = apart(mean(near.seen(towards)), mean(far.seen(towards)));
        std::println("near and far water differ by {:.1f} of 255", difference);
        CHECK(difference < 8);
    }
}

// The same in one picture, and for water so clear that one sees its bed near by: seen from 60 m up, coarser land begins 100 m further north.
void test_no_line_at_the_border(Card& card) {
    Lake lake(card, kClear);
    for (int i = -4; i < 4; ++i) {
        for (int k = 0; k < 7; ++k) {
            lake.put(wet, 1, i * 32, 0, 132 - (k + 1) * 32);
            lake.put(ground, 1, i * 32, -3, 132 - (k + 1) * 32);
        }
    }
    lake.put(wet, 16, -256, 0, 132 - 7 * 32 - 512, true);
    const Camera camera = Camera::looking({0, 60, 0}, {0, 0, -92}, 20, kWidth, kHeight);
    const Picture picture = lake.through(camera);
    float most = 0;
    for (int y = 4; y + 8 < kHeight; y += 2) {
        most = std::max(most, apart(mean(picture, 0, kWidth, y, y + 4), mean(picture, 0, kWidth, y + 4, y + 8)));
    }
    lake.items.pop_back();  // without the coarser land one sees the bed a little before the border
    const float bed = apart(mean(lake.through(camera), 0, kWidth, kHeight / 2 + 45, kHeight / 2 + 65), mean(picture, 0, kWidth, kHeight / 2 + 45, kHeight / 2 + 65));
    std::println("clear water changes by {:.1f} of 255 from one strip to the next at most; its bed makes {:.1f} there", most, bed);
    CHECK(most < 4 && bed > 4);
}

// The deeper, the darker, and in each water as far as the game says.
void test_depth(Card& card) {
    for (const Water water : {kMuddy, kClear}) {
        const auto looking_down = [&](float deep) {
            WideLake lake(card, water, true, deep);
            return light_of(mean(lake.seen({0, -1, 0.001F}, 20)));
        };
        float before = 1000;
        for (const float part : {0.05F, 0.2F, 0.5F, 1.0F}) {
            const float now = looking_down(part * water.sees);
            std::println("{:.2f} m deep where one sees {:.1f} m: {:.0f}", part * water.sees, water.sees, now);
            CHECK(now < before - 2);
            before = now;
        }
        CHECK(std::abs(looking_down(water.sees * 2) - looking_down(water.sees * 3)) < 2);
    }
}

// What lies in the water and is not made of cells, as in a game that has none: the deeper it lies, the less of it is seen.
void test_things_in_it(Card& card) {
    WideLake lake(card, kClear, false);
    lake.items.clear();
    const Camera camera = Camera::looking({0, 10, 0}, {0, 0, -0.01}, 40, kWidth, kHeight);
    const ShapeHandle solid = lake.painter.keep_shape(ball(32));
    const auto with_shape = [&](float bright, float deep) {
        const std::array<ShapeThing, 1> thing{{{.at = sized(placement(Transform{{0, static_cast<double>(-deep) - 0.2, 0}, {}}, camera.eye), {30, 0.2F, 30}), .surface = {.red = bright, .green = bright, .blue = bright, .rough = 1}}}};
        const std::array<ShapeGroup, 1> groups{{{.shape = solid, .things = thing}}};
        lake.painter.place_shapes(groups);
        const Picture picture = lake.through(camera);
        lake.painter.place_shapes({});
        return light_of(mean(picture));
    };
    const auto with_model = [&](float bright, float deep) {
        BoxModel box;
        box.parts.resize(1);
        box.boxes.push_back({.low = {-30, -0.4F, -30}, .high = {30, 0, 30}});
        box.palette.push_back({.red = bright, .green = bright, .blue = bright});
        box.colours = 1;
        const ModelHandle model = lake.painter.keep_model(box);
        const std::array<Placement, 1> at{placement(Transform{{0, static_cast<double>(-deep), 0}, {}}, camera.eye)};
        const std::array<std::uint16_t, 1> variant{};
        const std::array<ModelGroup, 1> groups{{{.model = model, .placements = at, .variants = variant}}};
        lake.painter.place_models(groups);
        const Picture picture = lake.through(camera);
        lake.painter.place_models({});
        lake.painter.forget_model(model);
        return light_of(mean(picture));
    };
    const auto shows = [](const auto& with, float deep) { return with(0.9F, deep) - with(0.05F, deep); };
    for (const bool model : {false, true}) {
        float before = 1000;
        for (const float deep : {0.5F, 2.0F, 6.0F, 24.0F}) {
            const float now = model ? shows(with_model, deep) : shows(with_shape, deep);
            std::println("a white {} {} m deep is brighter than a black one by {:.0f}", model ? "model" : "shape", deep, now);
            CHECK(now < before && (deep > 20 ? now < 3 : now > 15));
            before = now;
        }
    }
}

// The sun glitters on the side where it stands, and not where something stands before it.
void test_glitter(Card& card) {
    WideLake lake(card, kMuddy, false);
    lake.painter.draw_film(false);  // light is measured here
    lake.painter.draw_shadows(ShadowQuality::normal);
    const Vec3 sun = afternoon().to_sun;
    const auto brightest = [&](Vec3 towards) { return std::ranges::max(lake.seen(towards)); };
    const Vec3 towards{sun.x, -sun.y, sun.z};
    const Vec3 to = mean(lake.seen(towards)), from = mean(lake.seen({-sun.x, -sun.y, -sun.z}));
    CHECK(to.x > from.x + 5);
    CHECK(brightest(towards) >= 245);
    // A roof high above the glint, so far up that it is not in the picture: the glint goes, and so does a part of the water's own colour, but
    // the mirror stays, and with it most of the light at this angle.
    const double by = 60 / static_cast<double>(sun.y), ahead = 4 / static_cast<double>(sun.y);
    lake.put(wall, 2, static_cast<double>(sun.x) * (by + ahead) - 32, 60, static_cast<double>(sun.z) * (by + ahead) - 32);
    lake.painter.throw_shadows(lake.items, lake.items);
    const Picture shaded = lake.seen(towards);
    const Vec3 dark = mean(shaded);
    std::println("towards the sun {:.0f}, in a shadow {:.0f}, away from the sun {:.0f}", light_of(to), light_of(dark), light_of(from));
    CHECK(std::ranges::max(shaded) < 235 && light_of(dark) < light_of(to) - 15 && light_of(dark) > 0.4F * light_of(from));
}

// The rougher the water, the wider the glint.
void test_wider_glint(Card& card) {
    double before = 0;
    for (const float rough : {0.03F, 0.06F}) {
        Water water = kMuddy;
        water.rough = rough;
        water.red = water.green = water.blue = 0;
        WideLake lake(card, water, false);
        lake.painter.draw_glow(false);
        const Vec3 sun = afternoon().to_sun;
        // From high above the whole glint fits into the picture. What is brighter than the mirrored sky round it counts.
        const Camera camera = Camera::looking({0, 40, 0}, {static_cast<double>(sun.x), 40 - static_cast<double>(sun.y), static_cast<double>(sun.z)}, 60, kWidth, kHeight);
        const Picture picture = lake.through(camera);
        const auto shining = std::ranges::count_if(picture, [](std::uint8_t part) { return part > 200; });
        std::println("waves of {:.2f}: {} bright pixels", rough, shining / 3);
        CHECK(static_cast<double>(shining) > before * 1.2);  // rougher water spreads it
        before = static_cast<double>(shining);
    }
}

// Water moves only with the time it is given, and in no moment it jumps.
void test_time(Card& card) {
    WideLake lake(card, kMuddy, true);
    const Vec3 towards{0.3F, -0.5F, 1};
    const Picture still = lake.seen(towards);
    CHECK(lake.seen(towards) == still);
    const Picture later = lake.seen(towards, 4, 3);
    // From 40 m there are many waves in the picture. From 4 m a single long one fills it, and is brighter or darker than the next.
    const float drifts = apart(mean(lake.seen(towards, 40, 3)), mean(lake.seen(towards, 40)));
    std::println("in 3 s the water as a whole becomes brighter or darker by {:.1f} of 255", drifts);
    CHECK(later != still && drifts < 1);
    // From 4 m the long waves pass one by one, and that is right. But over many of them the mean may not become another one, not even days later.
    const auto over_many_waves = [&](double from) {
        constexpr int kMoments = 80;
        Vec3 sum;
        for (int i = 0; i < kMoments; ++i) {
            sum = sum + mean(lake.seen(towards, 4, from + i * 7.3));  // no wave needs a whole number of times as long to pass
        }
        return sum * (1.0F / kMoments);
    };
    const Vec3 early = over_many_waves(0);
    for (const double late : {600.0, 100000.0}) {
        const float drift = apart(early, over_many_waves(late));
        std::println("from 4 m the mean over ten minutes changes by {:.2f} of 255 after {:.0f} s", drift, late);
        CHECK(drift < 4);
    }
    CHECK(lake.seen(towards) == still);  // as in a game that is played again from its record
    const auto step = [&](double from) { return apart(lake.seen(towards, 4, from), lake.seen(towards, 4, from + 1.0 / 60)); };
    const double usual = step(500);
    for (const double from : {999.992, 100000.0, 8640000.0}) {
        const double now = step(from);
        std::println("from one step to the next water changes by {:.2f}, and by {:.2f} after {:.0f} s", usual, now, from);
        CHECK(now < 1.5 * usual + 0.1);
    }
}

// The eye moves by a tenth of a millimetre to a few millimetres. If a pixel jumps for that, one sees it shimmer. Banks and beds are in the
// picture, since the depths behind the water are the only thing here that comes from single points.
void test_no_shimmer(Card& card) {
    for (const Water water : {kMuddy, kClear}) {
        Lake lake(card, water, 4);
        lake.put(wet, 1, -16, 0, -40);
        lake.put(ground, 1, -16, -2, -40);
        lake.put(wall, 0.25F, -4, 1, -20);  // stands in the water
        const auto from = [&](double by) { return lake.through(Camera::looking({0.3 + by, 5, 3.1 + by * 0.4}, {0.3 + by, 0, -14 + by * 0.4}, 60, kWidth, kHeight)); };
        const Picture first = from(0);
        for (const double by : {0.0002, 0.002}) {
            const Picture now = from(by);
            std::size_t jumped = 0;
            int most = 0;
            for (std::size_t i = 0; i < now.size(); ++i) {
                const int change = std::abs(now[i] - first[i]);
                most = std::max(most, change);
                jumped += change > 24 ? 1 : 0;
            }
            std::println("the eye moves by {:.1f} mm: a pixel changes by {:.3f} on average and {} at most, and {} of {} by more than 24", by * 1000, apart(now, first), most, jumped / 3, now.size() / 3);
            CHECK(static_cast<double>(jumped) < (by < 0.001 ? 0.0001 : 0.001) * static_cast<double>(now.size()));
        }
    }
}

// A painter that knows of no water draws its cells in their plain colour, as any other painter does.
void test_without_waters(Card& card) {
    WideLake lake(card, kMuddy, true);
    lake.painter.draw_film(false);  // light is measured here
    const Vec3 towards{kAwayFromSun.x, -1, kAwayFromSun.z};
    const Picture as_water = lake.seen(towards);
    lake.painter.use_waters({});
    const Picture plain = lake.seen(towards);
    CHECK(plain != as_water);
    const auto [low, high] = std::ranges::minmax(plain | std::views::stride(3));
    std::println("as plain cells the red of the water goes from {} to {}, and as water it differs by {:.1f}", low, high, apart(plain, as_water));
    CHECK(high - low < 12);  // no waves and no sky in it
    lake.painter.use_waters(std::vector<Water>{kMuddy});
    CHECK(lake.seen(towards) == as_water);
    CHECK(throws<std::invalid_argument>([&] { lake.painter.use_waters(std::vector<Water>(kMostWaters + 1)); }));
    CHECK(lake.seen(towards) == as_water);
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
    test_without_cells(*card);
    test_flat_angles_mirror(*card);
    test_same_near_and_far(*card);
    test_depth(*card);
    test_things_in_it(*card);
    test_no_line_at_the_border(*card);
    test_glitter(*card);
    test_wider_glint(*card);
    test_time(*card);
    test_no_shimmer(*card);
    test_without_waters(*card);
    std::println("water: all as it should be");
}
