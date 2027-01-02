// One cube, drawn in each of the three ways there are: as a cell of the land, as a box of a model and as a shape of triangles. Under the same light it
// must look the same. Where it does not yet, kGaps says so and why: each of them is checked as well, so that one that is closed has to be struck from
// the list, and no new one comes unnoticed.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/surface.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/model.hpp"
#include "engine/view/shape.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 480, kHeight = 300;  // 77 tells ctest that nothing was tested
// Of 255. Less is rounding: a cell's colour goes through a pattern, and places through numbers of different length.
constexpr int kSame = 2;
constexpr int kPlainToSee = 4;  // what is less than this, but more than kSame, is neither the same nor a gap that we know

enum Way : std::size_t { cell, box, shape, nothing };  // nothing: what stands behind it
constexpr std::array<std::string_view, 3> kWays{"cell", "box", "shape"};

struct Gap {
    std::string_view light;
    Way way;
    std::string_view why;
};
// Against the shape, which gets all light there is.
constexpr std::array kGaps{
    Gap{"each block its own", cell, "lit_face() in light.glsl paints each block without a pattern up to 8% lighter or darker"},
};

constexpr int kCell = 7;  // the cube is this cell of its section each way. Not any: some blocks are by chance as light as without "each block its own"
constexpr Place kMiddle{kCell + 0.5, kCell + 0.5, kCell + 0.5};
constexpr Vec3 kHalf{0.5F, 0.5F, 0.5F};
enum : std::uint16_t { kPlain, kPatterned };  // the numbers of the materials

Mesh one_cell(std::uint16_t material, Layer layer) {
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].body = 1;
    looks[1].layer = layer;
    looks[1].material.fill(material);
    static Cells cells;
    cells.fill(0);
    cells[cell_index(kCell, kCell, kCell)] = 1;
    return Mesher().build(LookTable(looks), cells, {});
}

using Colour = std::array<int, 3>;
using Picture = std::vector<std::uint8_t>;
using Faces = std::array<Colour, 3>;  // up, east, north: one in the shade and two in the sun

struct Light {
    std::string_view name;
    Material material{.red = 0.4F, .green = 0.35F, .blue = 0.3F};
    bool patterned = true;  // by the painter's own pattern, one grey that changes nothing: cells that have one are not told apart
    bool lamp = false, shadow = false, thrown = false, surroundings = false;
    bool moves = false;  // it says who it is, and edges are smoothed over time: other programs draw it then
    Layer layer = Layer::solid;  // of the cell
    float opacity = 1;
};
Camera eye() { return Camera::looking(kMiddle + Vec3{2.0F, 1.7F, -2.4F}, kMiddle, 45, kWidth, kHeight); }
std::array<int, 2> middle_of(std::size_t face) {  // the pixel
    const Camera camera = eye();
    const Vec3 to = (kMiddle + std::array<Vec3, 3>{{{0, 0.5F, 0}, {0.5F, 0, 0}, {0, 0, -0.5F}}}[face]) - camera.eye;
    const float deep = dot(to, camera.forward);
    return {static_cast<int>(kWidth * (0.5F + 0.5F * dot(to, camera.right) / deep / camera.half_width)), static_cast<int>(kHeight * (0.5F - 0.5F * dot(to, camera.up) / deep / camera.half_height))};
}
Colour pixel(const Picture& picture, int x, int y) {
    const std::size_t at = static_cast<std::size_t>(y * kWidth + x) * 3;
    return {picture.at(at), picture.at(at + 1), picture.at(at + 2)};
}
Faces faces_of(const Picture& picture) {
    Faces out;
    for (std::size_t face = 0; face < out.size(); ++face) {
        const auto [x, y] = middle_of(face);
        constexpr int kAround = 3, kPoints = (2 * kAround + 1) * (2 * kAround + 1);
        Colour sum{};
        for (int py = y - kAround; py <= y + kAround; ++py) {
            for (int px = x - kAround; px <= x + kAround; ++px) {
                const Colour one = pixel(picture, px, py);
                for (std::size_t c = 0; c < 3; ++c) {
                    sum[c] += one[c];
                }
            }
        }
        for (std::size_t c = 0; c < 3; ++c) {
            out[face][c] = (sum[c] + kPoints / 2) / kPoints;
        }
    }
    return out;
}

struct Stage {
    explicit Stage(Card& card) : painter(card, kWidth, kHeight, 1), cube_shape(painter.keep_shape(rounded_box({1, 1, 1}, 0.001F, 8))) {
        painter.draw_film(false);  // what is compared is light, and not how film shows it
    }
    Faces take(const Light& light, Way way) { return faces_of(look(light, way)); }
    Picture look(const Light& light, Way way) {
        const Camera camera = eye();
        painter.smooth_over_time(light.moves);
        Material material = light.material;
        material.opacity = light.opacity;
        Material patterned = material;
        patterned.pattern = 1;
        painter.use_materials(std::array{material, patterned});
        painter.draw_shadows(light.shadow ? ShadowQuality::normal : ShadowQuality::off);
        const std::array<Lamp, 1> lamps{{{.at = kMiddle + Vec3{1.6F, 1.5F, -1.7F}, .light = {2, 1, 0.5F}, .reach = 8}}};
        painter.place_lamps(light.lamp ? std::span<const Lamp>(lamps) : std::span<const Lamp>());
        // Green from everywhere, so that it cannot be taken for the sky.
        constexpr ProbeBox kBox{.low = {0, 0, 0}, .counts = {5, 5, 5}, .apart = 4};
        Probe green{.light = {}, .counts = 1};
        green.light.fill({0.05F, 0.6F, 0.05F});  // not so much that a side is as bright as can be shown: then all would look the same
        const std::vector<Probe> probes(light.thrown ? 5 * 5 * 5 : 0, green);
        painter.throw_light({kBox, probes});
        painter.mirror_around({});
        if (light.surroundings) {
            painter.mirror_around(MirrorBox{.from = kMiddle + Vec3{0, 2, 0}, .low = kMiddle + Vec3{-6, -6, -6}, .high = kMiddle + Vec3{6, 6, 6}});
        }

        const auto at = [&](Place middle, Vec3 half) { return sized(placement({middle, {}}, camera.eye), half); };
        const std::array<ShapeThing, 1> as_shape{{{at(kMiddle, kHalf), {.red = light.material.red, .green = light.material.green, .blue = light.material.blue, .rough = light.material.rough, .metal = light.material.metal}}}};
        const std::array<ShapeThing, 1> roof{{{at(kMiddle + Vec3{-1.1F, 2.1F, -1.25F}, {0.6F, 0.05F, 0.6F}), {}}}};  // between the sun and a part of the cube
        std::vector<ShapeThing> walls;  // red ones, behind the eye and above it
        for (const auto& [middle, half] : {std::pair{Vec3{6, 0, 0}, Vec3{0.1F, 6, 6}}, {Vec3{0, 0, -6}, Vec3{6, 6, 0.1F}}, {Vec3{0, 6, 0}, Vec3{6, 0.1F, 6}}}) {
            walls.push_back({at(kMiddle + middle, half), {.red = 0, .green = 0, .blue = 0, .shines = {1, 0, 0}}});
        }
        const std::array<std::uint64_t, 1> itself{1};
        const std::span<const std::uint64_t> who = light.moves ? std::span<const std::uint64_t>(itself) : std::span<const std::uint64_t>();
        std::vector<ShapeGroup> shapes;
        if (way == shape) {
            shapes.push_back({.shape = cube_shape, .things = as_shape, .who = who});
        }
        if (light.shadow) {
            shapes.push_back({.shape = cube_shape, .things = roof, .only_shadow = true});
        }
        if (light.surroundings) {
            shapes.push_back({.shape = cube_shape, .things = walls, .surrounds = true});
        }
        painter.place_shapes(shapes);

        const std::array<Placement, 1> as_box{placement({kMiddle, {}}, camera.eye)};
        const std::array<std::uint16_t, 1> variant{0};
        const ModelHandle model = painter.keep_model({.name = "cube", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = kHalf * -1, .high = kHalf}}, .palette = {material}, .colours = 1});
        const std::array<ModelGroup, 1> models{{{.model = model, .placements = as_box, .variants = variant, .who = who}}};
        painter.place_models(way == box ? std::span<const ModelGroup>(models) : std::span<const ModelGroup>());

        const MeshHandle mesh = painter.keep(one_cell(light.patterned ? kPatterned : kPlain, light.layer));
        const std::vector<DrawItem> land(way == cell ? 1 : 0, DrawItem{.mesh = mesh, .corner = {0, 0, 0}, .thing = who.empty() ? 0 : itself[0]});
        for (int i = 0; i < 7; ++i) {  // the surroundings are drawn one side for each picture
            painter.draw(camera, land);
        }
        Picture picture = painter.rgb();
        painter.forget(mesh);
        painter.forget_model(model);
        return picture;
    }
    CardPainter painter;
    ShapeHandle cube_shape;
};

int most_apart(const Faces& a, const Faces& b) {
    int most = 0;
    for (std::size_t face = 0; face < a.size(); ++face) {
        for (std::size_t c = 0; c < 3; ++c) {
            most = std::max(most, std::abs(a[face][c] - b[face][c]));
        }
    }
    return most;
}

void test_every_light(Card& card) {
    Stage stage(card);
    const Material steel{.red = 0.6F, .green = 0.6F, .blue = 0.6F, .rough = 0.15F, .metal = 1};
    const std::array lights{
        Light{.name = "sun and sky"},
        Light{.name = "polished", .material = {.red = 0.4F, .green = 0.35F, .blue = 0.3F, .rough = 0.4F}},
        Light{.name = "metal", .material = steel},
        Light{.name = "lamp", .lamp = true},
        Light{.name = "shadow", .shadow = true},
        Light{.name = "each block its own", .patterned = false},
        Light{.name = "thrown light", .thrown = true},
        Light{.name = "surroundings", .material = steel, .surroundings = true},
        Light{.name = "moving", .moves = true},
        Light{.name = "moving, thrown light", .thrown = true, .moves = true},
        Light{.name = "moving, surroundings", .material = steel, .surroundings = true, .moves = true},
    };
    const Faces plain = stage.take(lights[0], shape);
    std::size_t known = 0;
    bool fine = true;
    for (const Light& light : lights) {
        const Faces right = stage.take(light, shape);
        // Or a light that never came on would make all three the same.
        const bool matters = light.name == "sun and sky" || light.name == "each block its own" || light.name == "moving" || most_apart(right, plain) >= kPlainToSee;
        std::println("{:<20} up {} east {} north {}{}", light.name, right[0], right[1], right[2], matters ? "" : "  THIS LIGHT CHANGES NOTHING");
        fine = fine && matters;
        for (const Way way : {cell, box}) {
            const Faces got = stage.take(light, way);
            const int apart = most_apart(got, right);
            const auto gap = std::ranges::find_if(kGaps, [&](const Gap& g) { return g.light == light.name && g.way == way; });
            const bool is_known = gap != kGaps.end(), as_expected = is_known ? apart >= kPlainToSee : apart <= kSame;
            known += is_known ? 1 : 0;
            fine = fine && as_expected;
            std::println("    {:<6} up {} east {} north {}: {} apart{}{}", kWays[way], got[0], got[1], got[2], apart, is_known ? ", a known gap: " : "", is_known ? gap->why : "");
            if (!as_expected) {
                std::println("    {}", is_known ? "THIS GAP IS CLOSED: strike it from kGaps" : "THIS IS NEW: it must look like the shape");
            }
        }
    }
    CHECK(known == kGaps.size());
    CHECK(fine);
}

// What is cut out or clear has programs of its own, for which there is no shape to compare with. But the same block when it is solid is right, as the
// test above has shown. So what is left of leaves must look like it. And a pane that is half clear has half of what comes from inside
// it, twice what its surface mirrors, and half of what stands behind, all less what its second surface changes (shaders/glass.glsl).
// Of metal it is as if it were solid: nothing goes through that.
void test_cut_out_and_clear(Card& card) {
    Stage stage(card);
    const Material steel{.red = 0.6F, .green = 0.6F, .blue = 0.6F, .rough = 0.15F, .metal = 1};
    bool fine = true;
    for (const bool moves : {false, true}) {
        for (Light light : {Light{.name = "sun and sky"}, Light{.name = "thrown light", .thrown = true}, Light{.name = "surroundings", .material = steel, .surroundings = true}}) {
            light.patterned = false;  // neither leaves nor panes have one
            light.moves = moves;
            const Picture solid = stage.look(light, cell);
            Light leaves = light;
            leaves.layer = Layer::cut_out;
            const Picture holed = stage.look(leaves, cell);
            for (std::size_t face = 0; face < 3; ++face) {
                const auto [x, y] = middle_of(face);
                constexpr int kAround = 15;  // pixels: some squares each way
                int same = 0, all = 0;
                for (int py = y - kAround; py <= y + kAround; ++py) {
                    for (int px = x - kAround; px <= x + kAround; ++px, ++all) {
                        const Colour a = pixel(solid, px, py), b = pixel(holed, px, py);
                        same += std::abs(a[0] - b[0]) <= kSame && std::abs(a[1] - b[1]) <= kSame && std::abs(a[2] - b[2]) <= kSame ? 1 : 0;
                    }
                }
                std::println("leaves{}, {}, face {}: {} of {} pixels as solid", moves ? " that move" : "", light.name, face, same, all);
                fine = fine && same * 2 > all && same < all;  // a quarter are holes
            }
            if (moves) {
                continue;  // what is clear says nowhere that it moves
            }
            light.patterned = true;
            const Faces behind = stage.take(light, nothing);
            Light clear = light, black = light;
            clear.patterned = false;
            clear.opacity = 0.5F;
            clear.layer = Layer::see_through;
            black.material.red = black.material.green = black.material.blue = 0;
            for (const Way way : {cell, box}) {
                const Faces whole = stage.take(light, way), mirrored = stage.take(black, way), pane = stage.take(clear, way);
                Faces should;
                for (std::size_t face = 0; face < 3; ++face) {
                    const Vec3 out = std::array<Vec3, 3>{{{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}}[face], to_eye = unit(eye().eye - (kMiddle + out * 0.5F));
                    const double once = static_cast<double>(back_from_around(black.material, dot(out, to_eye)).mirrored.x);
                    for (std::size_t c = 0; c < 3; ++c) {
                        const auto bright = [](int shown) { return std::pow((static_cast<double>(shown) / 255 + 0.055) / 1.055, 2.4); };
                        const double from_surface = bright(mirrored[face][c]), from_inside = bright(whole[face][c]) - from_surface;
                        if (light.material.metal == 1) {
                            should[face][c] = whole[face][c];
                            continue;
                        }
                        should[face][c] = static_cast<int>(std::lround(255 * (1.055 * std::pow((0.5 * from_inside + 2 * from_surface + 0.5 * (1 - once) * bright(behind[face][c])) / (1 + once), 1 / 2.4) - 0.055)));
                    }
                }
                std::println("a pane, {}, {}: up {} east {} north {}, should be {} {} {}", kWays[way], light.name, pane[0], pane[1], pane[2], should[0], should[1], should[2]);
                fine = fine && most_apart(pane, should) <= kSame;
            }
        }
    }
    CHECK(fine);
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
    test_every_light(*card);
    test_cut_out_and_clear(*card);
}
