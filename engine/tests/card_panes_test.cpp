// Panes of every kind: of cells, of boxes, of triangles. Each mirrors what two surfaces of glass mirror, however clear it is, and lets through what is left. And
// whichever way they stand behind each other, with a sheet of water among them, each is laid over what is behind it.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/model.hpp"
#include "engine/view/surface.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kEdge = 64;     // pixels
constexpr float kExposure = 2, kCell = 0.5F;
constexpr float kHalf = kCell * kSectionEdge / 2;  // of a pane, metres
constexpr std::array<std::string_view, 4> kNames{"cells", "boxes", "shapes", "water"};
enum Kind : std::size_t { cells, boxes, shapes, water };

struct Pane {
    Kind kind;
    double at;  // its front, towards the south
    Vec3 colour;
    float opacity;
};

Daylight even() {  // light of strength 1 from everywhere, no sun and no haze
    Daylight day = afternoon();
    day.sun_light = {};
    day.glowing = 1;
    std::ranges::fill(day.sky_light, Vec3{1, 1, 1});
    std::ranges::fill(day.sky, std::array<float, 4>{1, 1, 1, 0});
    day.haze_metres = 1e9F;
    day.exposure = kExposure;
    soften(day);
    return day;
}

// Panes one behind the other: each at so many cells from the back, of the next material after `material`.
Mesh pane_of_cells(std::uint16_t material, std::span<const int> at) {
    std::vector<Look> looks(1);
    looks[0].empty = true;
    const auto all = std::make_unique<Cells>();
    for (const int z : at) {
        looks.emplace_back().layer = Layer::see_through;
        looks.back().material.fill(material++);
        for (int y = 0; y < kSectionEdge; ++y) {
            for (int x = 0; x < kSectionEdge; ++x) {
                (*all)[cell_index(x, y, z)] = static_cast<CellId>(looks.size() - 1);
            }
        }
    }
    return std::make_unique<Mesher>()->build(LookTable(looks), *all, {});
}

float to_light(float shown, float exposure = kExposure) { return (shown <= 0.04045F ? shown / 12.92F : std::pow((shown + 0.055F) / 1.055F, 2.4F)) / exposure; }

class Stage {
public:
    explicit Stage(Card& card) : painter_(card, kEdge, kEdge, 1), box_(painter_.keep_shape(rounded_box({1, 1, 1}, 0.0001F, 8))) {
        painter_.draw_film(false);
        painter_.draw_clouds(false, Clouds::at_once);
        painter_.draw_shadows(ShadowQuality::off);
        painter_.use_daylight(even());
        painter_.use_waters(std::array{Water{.red = 0.1F, .green = 0.03F, .blue = 0.15F, .sees = 90, .rough = 0.02F, .wind_east = 0, .wind_south = 0}});
    }
    // The light in the middle of the picture, where `wall` is what shines behind all panes.
    // `together`: all panes of cells are one mesh, whose back is at the first of them.
    Vec3 look(const Camera& camera, const std::vector<Pane>& panes, float wall, bool together = false) {
        std::vector<Material> materials{{}};
        std::vector<DrawItem> items;
        std::vector<MeshHandle> meshes;
        std::vector<int> of_mesh;
        std::vector<ModelHandle> models;
        std::vector<Placement> placed;
        std::vector<WaterSurface> waters;
        std::vector<ShapeThing> things{{.at = sized(placement({{0, 0, -60}, {}}, camera.eye), {400, 400, 1}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {wall, wall, wall}}}};
        const std::uint16_t plain = 0;
        placed.reserve(panes.size());
        for (const Pane& pane : panes) {
            const Material material{.red = pane.colour.x, .green = pane.colour.y, .blue = pane.colour.z, .opacity = pane.opacity, .rough = 0.02F};
            if (pane.kind == cells) {
                materials.push_back(material);
                if (together) {
                    of_mesh.push_back(static_cast<int>((pane.at - panes.front().at) / static_cast<double>(kCell)));
                    continue;
                }
                constexpr int kBack = 0;
                items.push_back({meshes.emplace_back(painter_.keep(pane_of_cells(static_cast<std::uint16_t>(materials.size() - 1), {&kBack, 1}))), corner_of(pane.at), kCell, 0});
            } else if (pane.kind == boxes) {
                BoxModel model;
                model.parts.emplace_back();
                model.boxes.push_back({.low = {-kHalf, -kHalf, -0.01F}, .high = {kHalf, kHalf, 0}});
                model.palette = {material};
                model.colours = model.variants = 1;
                models.push_back(painter_.keep_model(model));
                placed.push_back(placement({{0, 0, pane.at}, {}}, camera.eye));
            } else if (pane.kind == water) {
                waters.push_back({{-static_cast<double>(kHalf), static_cast<double>(kHalf), pane.at}, {0, -2 * kHalf, 0}, {2 * kHalf, 0, 0}, 1});
            } else {
                things.push_back({.at = sized(placement({{0, 0, pane.at - 0.005}, {}}, camera.eye), {kHalf, kHalf, 0.005F}), .surface = {.red = pane.colour.x, .green = pane.colour.y, .blue = pane.colour.z, .rough = 0.02F, .clear = 1 - pane.opacity}});
            }
        }
        if (together) {
            items.push_back({meshes.emplace_back(painter_.keep(pane_of_cells(1, of_mesh))), corner_of(panes.front().at), kCell, 0});
        }
        std::vector<ModelGroup> groups;
        for (std::size_t i = 0; i < models.size(); ++i) {
            groups.push_back({models[i], {&placed[i], 1}, {&plain, 1}});
        }
        std::vector<ShapeGroup> shown;
        for (const ShapeThing& thing : things) {
            shown.push_back({.shape = box_, .things = {&thing, 1}});
        }
        std::ranges::stable_sort(items, {}, [&](const DrawItem& item) { return std::abs(item.corner.z - camera.eye.z); });  // the nearest first, as the painter wants them
        painter_.use_materials(materials);
        painter_.lay_waters(waters, 0);
        painter_.place_models(groups);
        painter_.place_shapes(shown);
        painter_.draw(camera, items);
        std::ranges::for_each(meshes, [&](MeshHandle mesh) { painter_.forget(mesh); });
        std::ranges::for_each(models, [&](ModelHandle model) { painter_.forget_model(model); });
        const std::vector<std::uint8_t> picture = painter_.rgb();
        std::array<float, 3> sum{};  // of some pixels, for the picture is dithered
        for (int y = kEdge / 2 - 4; y < kEdge / 2 + 4; ++y) {
            for (int x = kEdge / 2 - 4; x < kEdge / 2 + 4; ++x) {
                for (std::size_t k = 0; k < 3; ++k) {
                    sum[k] += to_light(static_cast<float>(picture[static_cast<std::size_t>(y * kEdge + x) * 3 + k]) / 255) / 64;
                }
            }
        }
        return {sum[0], sum[1], sum[2]};
    }

private:
    static Place corner_of(double at) { return {-static_cast<double>(kHalf), -static_cast<double>(kHalf), at - static_cast<double>(kCell)}; }

    CardPainter painter_;
    ShapeHandle box_;
};

// Of light R that one surface mirrors, a pane mirrors R + (1 - R)^2 R / (1 - R^2): what the second one sends back leaves through the first, or goes round again.
void test_two_surfaces(Card& card) {
    Stage stage(card);
    for (const float turned : {0.0F, 60.0F, 75.0F}) {  // degrees between the look and the pane's normal
        const float across = std::cos(turned * 0.01745329F), aside = std::sin(turned * 0.01745329F);
        const Camera camera = Camera::looking({static_cast<double>(5 * aside), 0, static_cast<double>(5 * across)}, {0, 0, 0}, 2, kEdge, kEdge);
        const float once = back_from_around({.red = 0, .green = 0, .blue = 0, .rough = 0.02F}, across).mirrored.x, wanted = turned == 0 ? 0.0769F : 2 * once / (1 + once);
        const float around = soft_sky_towards(even(), {-aside, 0, across}, 0.02F).x;  // nearly 1: in a blurred sky there are some clouds
        for (const Kind kind : {cells, boxes, shapes}) {
            for (const float opacity : {0.1F, 0.5F, 0.9F}) {
                const std::vector<Pane> pane{{kind, 0, {}, opacity}};
                // Two walls that shine, for one that does not would mirror.
                const float dim = stage.look(camera, pane, 0.05F).x, bright = stage.look(camera, pane, 0.15F).x, passes = (bright - dim) / 0.1F, mirrors = (dim - 0.05F * passes) / around;
                std::println("a pane of {:6} that covers {:.1f}, seen {:2.0f} degrees from its normal, mirrors {:.4f} and lets {:.3f} through; it should be {:.4f} and {:.3f}", kNames[kind], opacity, turned, mirrors, passes, wanted, (1 - opacity) * (1 - wanted));
                CHECK(std::abs(mirrors - wanted) < (turned == 0 ? 0.002F : 0.02F * wanted));
                CHECK(std::abs(passes - (1 - opacity) * (1 - wanted)) < 0.01F);
            }
        }
    }
}

// White things in light that is the same from everywhere cannot be seen: what they swallow is missing, and what they make is too much. Also where they are half
// clear, and half or all of metal, which lets nothing through.
void test_no_light_made(Card& card) {
    constexpr float kLess = 0.7F;
    Daylight day = even();
    day.exposure = -kLess;  // without the film
    Jobs jobs;
    SoftwarePainter slow(kEdge, kEdge, jobs);
    CardPainter fast(card, kEdge, kEdge, 1);
    fast.draw_film(false), fast.draw_clouds(false, Clouds::at_once), fast.draw_shadows(ShadowQuality::off);
    slow.use_daylight(day);
    day.exposure = kLess;
    fast.use_daylight(day);
    const ShapeHandle box = fast.keep_shape(rounded_box({1, 1, 1}, 0.0001F, 8));
    float most = 0;
    for (const float turned : {0.0F, 60.0F, 75.0F}) {
        const float across = std::cos(turned * 0.01745329F), aside = std::sin(turned * 0.01745329F);
        const Camera camera = Camera::looking({static_cast<double>(5 * aside), 0, static_cast<double>(5 * across)}, {0, 0, 0}, 2, kEdge, kEdge);
        for (const float metal : {0.0F, 0.5F, 1.0F}) {
            for (const float opacity : {0.1F, 0.5F, 0.9F}) {
                const Material white{.red = 1, .green = 1, .blue = 1, .opacity = opacity, .rough = 0.1F, .metal = metal};
                const std::array materials{Material{}, white};
                constexpr int kBack = 0;
                const Mesh mesh = pane_of_cells(1, {&kBack, 1});
                const auto middle = [](std::span<const std::uint8_t> picture) { return to_light(static_cast<float>(picture[(kEdge / 2 * kEdge + kEdge / 2) * 3 + 1]) / 255, kLess); };
                std::array<float, 3> got{};
                for (Painter* const painter : {static_cast<Painter*>(&slow), static_cast<Painter*>(&fast)}) {
                    painter->use_materials(materials);
                    const MeshHandle kept = painter->keep(mesh);
                    painter->draw(camera, std::array{DrawItem{kept, {-static_cast<double>(kHalf), -static_cast<double>(kHalf), -static_cast<double>(kCell)}, kCell, 0}});
                    got[painter == &fast ? 1 : 0] = painter == &fast ? middle(fast.rgb()) : middle(slow.rgb());
                    painter->forget(kept);
                }
                const ShapeThing thing{.at = sized(placement({{0, 0, -0.005}, {}}, camera.eye), {kHalf, kHalf, 0.005F}), .surface = {.rough = 0.1F, .metal = metal, .clear = 1 - opacity}};
                fast.place_shapes(std::array{ShapeGroup{.shape = box, .things = {&thing, 1}}});
                fast.draw(camera, {});
                got[2] = middle(fast.rgb());
                fast.place_shapes({});
                const float off = std::ranges::max(got | std::views::transform([](float light) { return std::abs(light - 1); }));
                most = std::max(most, off);
                if (off > 0.012F) {
                    std::println("white, {} of it metal, covers {}, seen {} degrees from its normal: {:.3f} from 1 on the processor, {:.3f} of cells on the card, {:.3f} as a shape", metal, opacity, turned, got[0], got[1], got[2]);
                }
            }
        }
    }
    std::println("white panes, of glass and of metal, give back all light but for {:.4f} of it at most", most);
    CHECK(most < 0.012F);  // a step of 255 is 0.009 there
}

// What a pane adds, and how much of what is behind it passes.
struct Measured {
    Vec3 adds, passes;
};

Measured measure(Stage& stage, const Camera& camera, const Pane& pane) {
    const Vec3 dim = stage.look(camera, {pane}, 0.05F), bright = stage.look(camera, {pane}, 0.25F), passes = (bright - dim) * 5;
    return {dim - passes * 0.05F, passes};
}

float shown(float light) {
    const float l = light * kExposure;
    return 255 * (l <= 0.0031308F ? l * 12.92F : 1.055F * std::pow(l, 1 / 2.4F) - 0.055F);
}

// Each pane by itself says what it does, and the rest is done by hand.
void test_orders(Card& card) {
    Stage stage(card);
    const Camera camera = Camera::looking({0.3, 0.2, 9}, {0, 0, 0}, 1, kEdge, kEdge);
    std::array<Pane, 4> panes{{{cells, 0, {0.3F, 0.03F, 0.03F}, 0.4F}, {boxes, 0, {0.03F, 0.25F, 0.03F}, 0.5F}, {shapes, 0, {0.03F, 0.03F, 0.4F}, 0.3F}, {water, 0, {}, 0}}};
    constexpr std::array<double, 4> kAt{-3.1, -1.2, 0.9, 3};
    std::array<std::array<Measured, 4>, 4> measured{};  // by kind and place
    for (std::size_t kind = 0; kind < 4; ++kind) {
        for (std::size_t place = 0; place < 4; ++place) {
            Pane pane = panes[kind];
            pane.at = kAt[place];
            measured[kind][place] = measure(stage, camera, pane);
        }
    }
    constexpr float kWall = 0.2F;
    std::array<std::size_t, 4> order{0, 1, 2, 3};  // which kind stands in each place, from far to near
    float most = 0;
    do {
        Vec3 wanted{kWall, kWall, kWall};
        std::vector<Pane> all;
        for (std::size_t place = 0; place < 4; ++place) {
            const Measured& one = measured[order[place]][place];
            wanted = Vec3{wanted.x * one.passes.x, wanted.y * one.passes.y, wanted.z * one.passes.z} + one.adds;
            all.push_back(panes[order[place]]);
            all.back().at = kAt[place];
        }
        const Vec3 got = stage.look(camera, all, kWall);
        const float off = std::max({std::abs(shown(got.x) - shown(wanted.x)), std::abs(shown(got.y) - shown(wanted.y)), std::abs(shown(got.z) - shown(wanted.z))});
        most = std::max(most, off);
        if (off > 1) {
            std::println("{}, {}, {}, {}: {:.1f} {:.1f} {:.1f}; by hand {:.1f} {:.1f} {:.1f}", kNames[order[0]], kNames[order[1]], kNames[order[2]], kNames[order[3]], shown(got.x), shown(got.y), shown(got.z), shown(wanted.x), shown(wanted.y), shown(wanted.z));
        }
    } while (std::ranges::next_permutation(order).found);
    std::println("four kinds of panes in all 24 orders are off by {:.2f} of 255 at most from what is done by hand", most);
    CHECK(most <= 1);
}

// Two windows of one section, and a thing between them or not.
void test_between(Card& card) {
    Stage stage(card);
    const Camera camera = Camera::looking({0.3, 0.2, 14}, {0, 0, 0}, 1, kEdge, kEdge);
    const Pane back{cells, 0, {0.3F, 0.03F, 0.03F}, 0.4F}, front{cells, 5, {0.03F, 0.25F, 0.03F}, 0.5F}, thing{shapes, 2, {0.03F, 0.03F, 0.4F}, 0.3F};
    const Vec3 apart = stage.look(camera, {back, thing, front}, 0.1F), together = stage.look(camera, {back, thing, front}, 0.1F, true);
    const float off = std::max({std::abs(shown(apart.x) - shown(together.x)), std::abs(shown(apart.y) - shown(together.y)), std::abs(shown(apart.z) - shown(together.z))});
    std::println("a thing between two windows is off by {:.2f} of 255 if both are of one section", off);
    CHECK(off <= 1);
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
    test_two_surfaces(*card);
    test_no_light_made(*card);
    test_orders(*card);
    test_between(*card);
}
