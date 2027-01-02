// The shadows of models that are turned any way, on a floor, on each other and on themselves. What must be lit and what must be dark is worked
// out for each pixel with a ray to the sun, and only near the edges of shadows, where they are soft, nothing is asked.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/waves.hpp"
#include "engine/view/model.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 300;
constexpr double kFloor = 2;     // metres
constexpr float kSoft = 0.16F;   // metres that an edge may be soft or off to each side: two texels, on the plan
using Picture = std::vector<std::uint8_t>;

Mesh flat_ground() {
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].material.fill(1);
    const auto cells = std::make_unique<Cells>();
    for (int x = 0; x < kSectionEdge; ++x) {
        for (int z = 0; z < kSectionEdge; ++z) {
            (*cells)[cell_index(x, 1, z)] = 1;
        }
    }
    return std::make_unique<Mesher>()->build(LookTable(looks), *cells, {});
}

struct Box {
    Transform at;
    Vec3 half;
};
struct Hit {
    float far;
    Vec3 normal;
};
// Where a ray first meets the box, made larger by `more` on each side.
std::optional<Hit> meets(const Box& box, Place from, Vec3 way, float more) {
    const Vec3 start = turned(back(box.at.turn), from - box.at.at), along = turned(back(box.at.turn), way);
    float first = 1e-4F, last = 1e9F;
    Vec3 normal;
    const std::array<std::array<float, 3>, 3> axes{{{start.x, along.x, box.half.x}, {start.y, along.y, box.half.y}, {start.z, along.z, box.half.z}}};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto [at, by, half] = axes[axis];
        const float a = (-half - more - at) / by, b = (half + more - at) / by;
        if (std::min(a, b) > first) {
            first = std::min(a, b);
            const float side = by > 0 ? -1.0F : 1.0F;
            normal = turned(box.at.turn, {axis == 0 ? side : 0, axis == 1 ? side : 0, axis == 2 ? side : 0});
        }
        last = std::min(last, std::max(a, b));
    }
    return first < last ? std::optional<Hit>({first, normal}) : std::nullopt;
}

int at(const Picture& picture, int x, int y) { return picture[static_cast<std::size_t>(3 * (y * kWidth + x) + 1)]; }

struct Sum {
    int lit = 0, dark = 0;               // pixels of which one can be sure
    int wrongly_dark = 0, wrongly_lit = 0;
    int on_boxes = 0;                    // of all four
    int floor_differs = 0;               // when the boxes are not seen but only throw shadows
};

void test_against_rays(Card& card) {
    const Vec3 sun = kAfternoonSun * (1 / std::sqrt(dot(kAfternoonSun, kAfternoonSun)));
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    Daylight day = afternoon();
    day.exposure *= 1.19F;  // brighter, so that one step of 255 is less than what is asked for below
    painter.use_daylight(day);
    painter.use_materials(kMaterials);
    const MeshHandle ground = painter.keep(flat_ground());
    std::vector<DrawItem> land;
    for (int i = 0; i < 16; ++i) {
        land.push_back({ground, {(i % 4 - 2) * 32.0, 0, (i / 4 - 2) * 32.0}});
    }
    Dice dice;
    Sum sum;
    for (int scene = 0; scene < 10; ++scene) {
        std::vector<Box> boxes;
        std::vector<ModelHandle> models;
        for (int i = 0; i < 14; ++i) {
            const auto size = [&] { return 0.3F + static_cast<float>(dice.next(60)) * 0.01F; };
            const auto turn = [&] { return static_cast<float>(dice.next(628)) * 0.01F; };
            const Vec3 half{size(), size(), size()};
            boxes.push_back({{{dice.next(700) * 0.01 - 3.5, kFloor + 1.3 + dice.next(350) * 0.01, dice.next(700) * 0.01 - 3.5}, turn_about({0, 1, 0}, turn()) * turn_about({1, 0, 0}, turn())}, half});
            models.push_back(painter.keep_model({.name = "box", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = half * -1, .high = half}}, .palette = {{0.4F, 0.4F, 0.4F}}, .colours = 1}));
        }
        const double around = scene * 0.63;
        const Camera camera = Camera::looking({11 * std::sin(around), kFloor + 6, 11 * std::cos(around)}, {0, kFloor + 1.5, 0}, 50, kWidth, kHeight);
        std::vector<Placement> placements;
        for (const Box& box : boxes) {
            placements.push_back(placement(box.at, camera.eye));
        }
        const std::vector<std::uint16_t> variants{0};
        const auto draw = [&](ShadowQuality quality, bool only_shadow) {
            std::vector<ModelGroup> groups;
            for (std::size_t i = 0; i < boxes.size(); ++i) {
                groups.push_back({models[i], {&placements[i], 1}, variants, only_shadow});
            }
            painter.draw_shadows(quality);
            painter.throw_shadows(land, land);
            painter.place_models(groups);
            painter.draw(camera, land);
            return painter.rgb();
        };
        const Picture without = draw(ShadowQuality::off, false), with = draw(ShadowQuality::normal, false);
        CHECK(painter.numbers().moving_shadow_maps >= 1);
        const Picture only = draw(ShadowQuality::normal, true);
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const float right = ((static_cast<float>(x) + 0.5F) * 2 / kWidth - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) * 2 / kHeight) * camera.half_height;
                const Vec3 way = camera.forward + camera.right * right + camera.up * up;
                if (way.y > -0.05F) {
                    continue;
                }
                Hit hit{static_cast<float>((kFloor - camera.eye.y)) / way.y, {0, 1, 0}};
                const Box* own = nullptr;
                bool at_rim = false;  // the next pixel may show something else
                for (const Box& box : boxes) {
                    const auto met = meets(box, camera.eye, way, 0), wide = meets(box, camera.eye, way, 0.03F), narrow = meets(box, camera.eye, way, -0.03F);
                    at_rim = at_rim || wide.has_value() != narrow.has_value();
                    if (met && met->far < hit.far) {
                        hit = *met;
                        own = &box;
                    }
                }
                if (at_rim) {
                    continue;
                }
                if (own != nullptr) {  // where two of its sides meet the card may show the other one
                    for (const float by : {-1.0F, 1.0F}) {
                        const Vec3 beside = (camera.right * (camera.half_width / kWidth) + camera.up * (camera.half_height / kHeight * by)) * 0.04F;  // a fiftieth of a pixel
                        for (const Vec3 other : {way + beside, way - beside}) {
                            const auto met = meets(*own, camera.eye, other, 0);
                            at_rim = at_rim || !met || dot(met->normal, hit.normal) < 0.99F;
                        }
                    }
                    if (at_rim) {
                        continue;
                    }
                } else {
                    sum.floor_differs += std::abs(at(only, x, y) - at(with, x, y)) > 1 ? 1 : 0;
                }
                if (dot(hit.normal, sun) < 0.15F) {
                    continue;  // it has too little of the sun's light to tell
                }
                const Place point = camera.eye + way * hit.far;
                // What is convex never darkens its own lit sides.
                const auto darkened = [&](float more) { return std::ranges::any_of(boxes, [&](const Box& box) { return &box != own && meets(box, point, sun, more).has_value(); }); };
                const bool wide = darkened(kSoft), narrow = darkened(-kSoft);
                CHECK(at(without, x, y) < 255);  // or what darkens it a little would not show
                const double left = static_cast<double>(at(with, x, y)) / at(without, x, y);
                if (!wide) {
                    ++sum.lit;
                    sum.wrongly_dark += left < 0.995 ? 1 : 0;
                } else if (narrow) {
                    ++sum.dark;
                    sum.wrongly_lit += left > 0.95 ? 1 : 0;
                } else {
                    continue;
                }
                sum.on_boxes += own != nullptr ? 1 : 0;
            }
        }
        painter.place_models({});
        for (const ModelHandle model : models) {
            painter.forget_model(model);
        }
    }
    std::println("{} pixels must be lit, {} are not; {} must be dark, {} are not; {} of all are on boxes; {} of the floor differ when the boxes are not seen", sum.lit, sum.wrongly_dark, sum.dark, sum.wrongly_lit, sum.on_boxes,
                 sum.floor_differs);
    CHECK(sum.lit > 200'000 && sum.dark > 10'000 && sum.on_boxes > 50'000);
    CHECK(sum.wrongly_dark == 0 && sum.wrongly_lit == 0 && sum.floor_differs == 0);
}

// Near the eye the edge of a shadow is straight, at whatever angle it runs over the rows of the map. A board floats above the floor; a
// centimetre and a half from where its shadow must end, the floor is wholly lit or wholly dark. Teeth would reach further.
void test_straight_edges(Card& card) {
    constexpr float kNear = 0.018F;
    const Vec3 sun = kAfternoonSun * (1 / std::sqrt(dot(kAfternoonSun, kAfternoonSun)));
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    painter.use_materials(kMaterials);
    const std::array<DrawItem, 1> land{{{painter.keep(flat_ground()), {-16, 0, -16}}}};
    const Vec3 half{0.5F, 0.02F, 0.3F};
    const ModelHandle model = painter.keep_model({.name = "board", .drives = {}, .parts = {{.name = "all", .on = -1, .pivot = {}, .motions = {}}}, .boxes = {{.low = half * -1, .high = half}}, .palette = {{0.4F, 0.4F, 0.4F}}, .colours = 1});
    const std::vector<std::uint16_t> variants{0};
    int lit = 0, dark = 0, wrong = 0;
    for (int i = 0; i < 24; ++i) {
        const Box board{{{0, kFloor + 0.5, 0}, turn_about({0, 1, 0}, static_cast<float>(i) * 0.137F)}, half};
        const Place shadow{-static_cast<double>(sun.x / sun.y) * 0.5, kFloor, -static_cast<double>(sun.z / sun.y) * 0.5};
        const Camera camera = Camera::looking({shadow.x, kFloor + 1.6, shadow.z + 0.01}, shadow, 50, kWidth, kHeight);
        const Placement placed = placement(board.at, camera.eye);
        const std::vector<ModelGroup> groups{{model, {&placed, 1}, variants, true}};
        const auto draw = [&](ShadowQuality quality) {
            painter.draw_shadows(quality);
            painter.throw_shadows(land, land);
            painter.place_models(groups);
            painter.draw(camera, land);
            return painter.rgb();
        };
        const Picture without = draw(ShadowQuality::off), with = draw(ShadowQuality::normal);
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const float right = ((static_cast<float>(x) + 0.5F) * 2 / kWidth - 1) * camera.half_width, up = (1 - (static_cast<float>(y) + 0.5F) * 2 / kHeight) * camera.half_height;
                const Vec3 way = camera.forward + camera.right * right + camera.up * up;
                const Place point = camera.eye + way * (static_cast<float>(kFloor - camera.eye.y) / way.y);
                const double left = static_cast<double>(at(with, x, y)) / at(without, x, y);
                if (!meets(board, point, sun, kNear)) {
                    ++lit;
                    wrong += left < 0.98 ? 1 : 0;
                } else if (meets(board, point, sun, -kNear)) {
                    ++dark;
                    wrong += left > 0.6 ? 1 : 0;
                }
            }
        }
    }
    std::println("a board at 24 angles: {} pixels must be lit, {} dark, {} of all are not", lit, dark, wrong);
    CHECK(lit > 100'000 && dark > 100'000 && wrong == 0);
}

// A post of small cells that lies nowhere on the texels of the map. Nothing stands between it and the sun, so its lit sides stay as they
// are without shadows, up to their very edges.
void test_post_stays_lit(Card& card) {
    constexpr float kCell = 0.05F;
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.draw_film(false);  // what is measured here is light, and not how film shows it
    painter.use_materials(kMaterials);
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].material.fill(1);
    const auto cells = std::make_unique<Cells>();
    for (int y = 1; y < 25; ++y) {
        for (const int x : {1, 2, 3, 4}) {
            for (const int z : {1, 2, 3, 4}) {
                (*cells)[cell_index(x, y, z)] = 1;
            }
        }
    }
    const MeshHandle post = painter.keep(std::make_unique<Mesher>()->build(LookTable(looks), *cells, {}));
    int seen = 0, darker = 0;
    for (int i = 0; i < 40; ++i) {
        const std::array<DrawItem, 1> items{{{.mesh = post, .corner = {i * 0.00137, kFloor + i * 0.00071, i * 0.00193}, .cell = kCell, .thing = 1}}};
        const Camera camera = Camera::looking({i % 2 == 0 ? 1.4 : -1.1, kFloor + 1.4, i % 4 < 2 ? 1.5 : -1.2}, {0.12, kFloor + 0.7, 0.12}, 45, kWidth, kHeight);
        const auto draw = [&](ShadowQuality quality) {
            painter.draw_shadows(quality);
            painter.throw_moving_shadows(items);
            painter.draw(camera, items);
            return painter.rgb();
        };
        const Picture without = draw(ShadowQuality::off), with = draw(ShadowQuality::normal);
        painter.draw(camera, {});
        const Picture empty = painter.rgb();
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                if (at(without, x, y) != at(empty, x, y)) {
                    ++seen;
                    darker += at(with, x, y) < at(without, x, y) - 1 ? 1 : 0;
                }
            }
        }
    }
    std::println("a post at 40 places: {} of its {} pixels lie in a shadow of its own", darker, seen);
    CHECK(seen > 300'000 && darker == 0);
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
    test_against_rays(*card);
    test_straight_edges(*card);
    test_post_stays_lit(*card);
}
