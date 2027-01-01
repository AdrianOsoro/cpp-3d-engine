// Panes of every kind: of cells, of boxes, of triangles. Each mirrors what two surfaces of glass mirror, however clear it is, and lets through what is left.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/card/card_painter.hpp"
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
constexpr std::array<std::string_view, 3> kNames{"cells", "boxes", "shapes"};
enum Kind : std::size_t { cells, boxes, shapes };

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

Mesh pane_of_cells(std::uint16_t material) {
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].layer = Layer::see_through;
    looks[1].material.fill(material);
    const auto all = std::make_unique<Cells>();
    for (int y = 0; y < kSectionEdge; ++y) {
        for (int x = 0; x < kSectionEdge; ++x) {
            (*all)[cell_index(x, y, 0)] = 1;
        }
    }
    return std::make_unique<Mesher>()->build(LookTable(looks), *all, {});
}

float to_light(float shown) { return (shown <= 0.04045F ? shown / 12.92F : std::pow((shown + 0.055F) / 1.055F, 2.4F)) / kExposure; }

class Stage {
public:
    explicit Stage(Card& card) : painter_(card, kEdge, kEdge, 1), box_(painter_.keep_shape(rounded_box({1, 1, 1}, 0.0001F, 8))) {
        painter_.draw_film(false);
        painter_.draw_clouds(false, Clouds::at_once);
        painter_.draw_shadows(ShadowQuality::off);
        painter_.use_daylight(even());
    }
    // The light in the middle of the picture, where `wall` is what shines behind all panes.
    Vec3 look(const Camera& camera, const std::vector<Pane>& panes, float wall) {
        std::vector<Material> materials{{}};
        std::vector<DrawItem> items;
        std::vector<MeshHandle> meshes;
        std::vector<ModelHandle> models;
        std::vector<Placement> placed;
        std::vector<ShapeThing> things{{.at = sized(placement({{0, 0, -60}, {}}, camera.eye), {400, 400, 1}), .surface = {.red = 0, .green = 0, .blue = 0, .shines = {wall, wall, wall}}}};
        const std::uint16_t plain = 0;
        placed.reserve(panes.size());
        for (const Pane& pane : panes) {
            const Material material{.red = pane.colour.x, .green = pane.colour.y, .blue = pane.colour.z, .opacity = pane.opacity, .rough = 0.02F};
            if (pane.kind == cells) {
                materials.push_back(material);
                items.push_back({meshes.emplace_back(painter_.keep(pane_of_cells(static_cast<std::uint16_t>(materials.size() - 1)))), {-static_cast<double>(kHalf), -static_cast<double>(kHalf), pane.at - static_cast<double>(kCell)}, kCell, 0});
            } else if (pane.kind == boxes) {
                BoxModel model;
                model.parts.emplace_back();
                model.boxes.push_back({.low = {-kHalf, -kHalf, -0.01F}, .high = {kHalf, kHalf, 0}});
                model.palette = {material};
                model.colours = model.variants = 1;
                models.push_back(painter_.keep_model(model));
                placed.push_back(placement({{0, 0, pane.at}, {}}, camera.eye));
            } else {
                things.push_back({.at = sized(placement({{0, 0, pane.at - 0.005}, {}}, camera.eye), {kHalf, kHalf, 0.005F}), .surface = {.red = pane.colour.x, .green = pane.colour.y, .blue = pane.colour.z, .rough = 0.02F, .clear = 1 - pane.opacity}});
            }
        }
        std::vector<ModelGroup> groups;
        for (std::size_t i = 0; i < models.size(); ++i) {
            groups.push_back({models[i], {&placed[i], 1}, {&plain, 1}});
        }
        std::vector<ShapeGroup> shown;
        for (const ShapeThing& thing : things) {
            shown.push_back({.shape = box_, .things = {&thing, 1}});
        }
        painter_.use_materials(materials);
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
    CardPainter painter_;
    ShapeHandle box_;
};

// Of light R that one surface mirrors, a pane mirrors R + (1 - R)^2 R / (1 - R^2): what the second one sends back leaves through the first, or goes round again.
void test_two_surfaces(Card& card) {
    Stage stage(card);
    for (const float turned : {0.0F, 60.0F, 75.0F}) {  // degrees between the look and the pane's normal
        const float across = std::cos(turned * 0.01745329F), aside = std::sin(turned * 0.01745329F);
        const Camera camera = Camera::looking({static_cast<double>(5 * aside), 0, static_cast<double>(5 * across)}, {0, 0, 0}, 2, kEdge, kEdge);
        const float once = back_from_around({.red = 0, .green = 0, .blue = 0, .rough = 0.02F}, across).mirrored.x, wanted = 2 * once / (1 + once);
        const float around = soft_sky_towards(even(), {-aside, 0, across}, 0.02F).x;  // nearly 1: in a blurred sky there are some clouds
        for (const Kind kind : {cells, boxes, shapes}) {
            for (const float opacity : {0.1F, 0.5F, 0.9F}) {
                const std::vector<Pane> pane{{kind, 0, {}, opacity}};
                // Two walls that shine, for one that does not would mirror.
                const float dim = stage.look(camera, pane, 0.05F).x, bright = stage.look(camera, pane, 0.15F).x, passes = (bright - dim) / 0.1F, mirrors = (dim - 0.05F * passes) / around;
                std::println("a pane of {:6} that covers {:.1f}, seen {:2.0f} degrees from its normal, mirrors {:.4f} and lets {:.3f} through; it should be {:.4f} and {:.3f}", kNames[kind], opacity, turned, mirrors, passes, wanted, (1 - opacity) * (1 - wanted));
                CHECK(std::abs(mirrors - wanted) < 0.02F * wanted);
                CHECK(std::abs(passes - (1 - opacity) * (1 - wanted)) < 0.01F);
            }
        }
    }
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
}
