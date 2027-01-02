// Five promises about the shadows of the land, for four places of the sun:
//
//   roof       the floor under a roof is darker than in the open
//   place      a shadow's edge lies where the sun's direction says, within one texel of the map that shows it
//   still      it stays there when the eye moves by less than a texel
//   borders    where one map goes over into the next there is no gap in the shadow and no step in its edge
//   nothing    without any land there is no shadow, and nothing breaks
//
// The land is a floor and a wall, eight metres high, that runs from west to east for more than a kilometre. So the edge of its
// shadow is one straight line through all four maps, and a sum of one line says where it must lie.
// shadow_test asks rays about every pixel of a richer land.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/level_cells.hpp"
#include "engine/voxel/mesh.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;
constexpr int kWidth = 960, kHeight = 540;
constexpr double kWallHeight = 8, kWallSouth = 11;  // the south side of the wall, one metre thick
constexpr int kReach = 25;                          // sections of land to the east and to the west
const SunRules kRules = sun_rules(ShadowQuality::normal);

struct Sun {
    const char* name;
    Vec3 to_sun;
};
const std::array<Sun, 4> kSuns{{{"afternoon", kAfternoonSun}, {"the lab's", unit({0.2F, 1, 0.8F})}, {"morning", unit({0.4F, 0.5F, -0.7F})}, {"low in the west", unit({-0.9F, 0.3F, 0.25F})}}};

// Which cells of a section are of stone. The floor's upper side lies one metre above the section's lowest cells.
template <typename IsStone>
Mesh mesh_of(IsStone is_stone) {
    std::vector<Look> looks(2);
    looks[0].empty = true;
    looks[1].material.fill(1);
    Cells cells{};
    for (int y = 0; y < kSectionEdge; ++y) {
        for (int z = 0; z < kSectionEdge; ++z) {
            for (int x = 0; x < kSectionEdge; ++x) {
                cells[cell_index(x, y, z)] = is_stone(Int3{x, y, z}) ? 1 : 0;
            }
        }
    }
    // Beside it lies more of the same, so that no sides are drawn where one section meets the next.
    const PackedSection nothing, packed = PackedSection::pack(cells);
    SectionBlock block;
    std::ranges::transform(kBlockSteps, block.begin(), [&](Int3 step) { return step.y == 0 ? &packed : &nothing; });
    return mesh_section(LookTable(looks), block);
}

struct Land {
    CardPainter painter;
    std::vector<DrawItem> items, roofed;  // roofed: with a roof over all of it that is never drawn, but throws its shadow

    Land(Card& card, const Sun& sun) : painter(card, kWidth, kHeight, 1, sun.to_sun) {
        painter.soften_shadows(false);  // the line is that of the sun's middle. How wide the edge round it is, soft_shadows_test asks
        painter.use_materials(std::vector<Material>{{}, {0.3F, 0.3F, 0.3F}});
        const MeshHandle floor = painter.keep(mesh_of([](Int3 at) { return at.y == 0; }));
        const MeshHandle wall = painter.keep(mesh_of([](Int3 at) { return at.y == 0 || (at.z == 10 && at.y <= 8); }));
        const MeshHandle roof = painter.keep(mesh_of([](Int3 at) { return at.y == 20; }));
        for (int x = -kReach; x < kReach; ++x) {
            for (int z = -2; z <= 2; ++z) {
                items.push_back({z == 0 ? wall : floor, {x * 32.0, -1, z * 32.0}});
            }
        }
        roofed = items;
        // A low sun looks far under a roof, so this one is wide.
        for (int x = -kReach - 4; x < kReach + 4; ++x) {
            for (int z = -5; z <= 5; ++z) {
                roofed.push_back({roof, {x * 32.0, -1, z * 32.0}});
            }
        }
        std::erase_if(roofed, [&](const DrawItem& item) { return item.mesh == wall; });
    }

    std::vector<std::uint8_t> picture(const Camera& camera, std::span<const DrawItem> casters) {
        painter.draw_shadows(ShadowQuality::off);  // forgets all maps, so that they are drawn round this eye
        if (!casters.empty()) {
            painter.draw_shadows(ShadowQuality::normal);
            painter.throw_shadows(casters, casters);
        }
        painter.draw(camera, items);
        return painter.rgb();
    }
};

int brightness(std::span<const std::uint8_t> picture, std::size_t pixel) { return picture[3 * pixel] + picture[3 * pixel + 1] + picture[3 * pixel + 2]; }

// What part of the sun arrives at each pixel: 0 as under the roof, 1 as without shadows. On the screen's scale, not as light, which
// makes no difference to where an edge lies.
constexpr double kNoSun = -1e9;  // here a shadow changes nothing: the back of the wall, or the sky
struct Shares {
    std::vector<double> all;
    std::vector<std::uint8_t> picture;
};
Shares shares_of(Land& land, const Camera& camera) {
    const std::vector<std::uint8_t> open = land.picture(camera, {}), dark = land.picture(camera, land.roofed);
    Shares out{{}, land.picture(camera, land.items)};
    for (std::size_t i = 0; i < open.size() / 3; ++i) {
        const int least = brightness(dark, i), most = brightness(open, i);
        out.all.push_back(most > least + 40 ? static_cast<double>(brightness(out.picture, i) - least) / (most - least) : kNoSun);
    }
    return out;
}

// The edge that the wall's upper corner draws on the floor. The lee side of the wall counts: a ray that comes in over the other one
// still meets the wall.
struct Edge {
    double z;        // where it lies
    double towards;  // 1 if the shadow lies north of it, -1 if south. So `towards * (z - edge.z)` is positive in the light
};
Edge edge_of(Vec3 to_sun) {
    const double shift = kWallHeight * static_cast<double>(to_sun.z) / static_cast<double>(to_sun.y);
    return to_sun.z < 0 ? Edge{kWallSouth - shift, 1} : Edge{kWallSouth - 1 - shift, -1};
}

// How wide a texel is across the edge. If the map lies on the ground, just as wide as it is; if it lies on a wall, because the sun is
// low, one row of it is a longer piece of ground.
double across(const SunAxes& axes) { return axes.away.y != 0 ? 1 : 1 + std::abs(static_cast<double>(axes.to_sun.z / axes.to_sun.y)); }

// The place on the floor that lies there on the plan, counted from the eye: right and up as told, and as far below as the eye is high.
Place floor_at(const SunAxes& axes, double right, double up, double height) {
    const double at_0 = axes.place({right, up, 0}).y, at_1 = axes.place({right, up, 1}).y;
    return axes.place({right, up, (-height - at_0) / (at_1 - at_0)});
}

// Whether the edge runs along the plan's rows. Only a low sun in the west or east lays the plan on a wall that it crosses.
bool runs_along_rows(const SunAxes& axes) { return std::abs(axes.right.x) > std::abs(axes.up.x); }

// How far the eye is from the edge's piece in view on the plan of map `i`, as a share of its radius. See kWhole and kGone.
double far_out(const SunAxes& axes, std::size_t i, Place eye, Place at) {
    const Place way = axes.seen(eye, at);
    return std::max({std::abs(way.x), std::abs(way.y), std::abs(way.z) / kDeep}) / kRules.radius[i];
}

// A piece of the edge, seen in a picture and cut into short pieces.
struct Piece {
    double x = 0;     // its middle
    double off = 0;   // metres: how far the edge lies on the wrong side, towards the light if positive
};

struct Seen {
    std::vector<Piece> pieces;
    int wrong = 0;  // pixels that lie further than an edge is soft from it, and are not wholly light or dark
};

// `coarse`: how wide a texel is across the edge, in the coarsest map that this picture shows. `piece`: metres of the edge.
Seen look_at_edge(const Camera& camera, const Shares& shares, const Edge& edge, double coarse, double piece) {
    const double window = 3 * coarse, soft = 2.2 * coarse;
    const auto on_floor = [&](double px, double py) {
        const Vec3 way = camera.forward + camera.right * (static_cast<float>(2 * px / kWidth - 1) * camera.half_width) + camera.up * (static_cast<float>(1 - 2 * py / kHeight) * camera.half_height);
        const double far = -camera.eye.y / static_cast<double>(way.y);
        return std::pair{camera.eye.x + static_cast<double>(way.x) * far, camera.eye.z + static_cast<double>(way.z) * far};
    };
    struct Sum {
        double area = 0, light = 0, beyond = 0;  // the last: the area on the light side
    };
    std::map<long, Sum> sums;
    Seen out;
    for (int py = 0; py < kHeight; ++py) {
        for (int px = 0; px < kWidth; ++px) {
            const auto [x, z] = on_floor(px + 0.5, py + 0.5);
            const double into_light = edge.towards * (z - edge.z);
            if (std::abs(into_light) > window) {
                continue;
            }
            const double share = shares.all[static_cast<std::size_t>(py) * kWidth + static_cast<std::size_t>(px)];
            CHECK(share != kNoSun);
            if (std::abs(into_light) > soft) {
                out.wrong += std::abs(share - (into_light > 0 ? 1 : 0)) > 0.05 ? 1 : 0;
            }
            const auto [x1, z1] = on_floor(px + 1.5, py + 0.5);
            const auto [x2, z2] = on_floor(px + 0.5, py + 1.5);
            const double area = std::abs((x1 - x) * (z2 - z) - (x2 - x) * (z1 - z));  // of the floor under this pixel
            Sum& sum = sums[std::lround(x / piece)];
            sum.area += area;
            sum.light += area * share;
            sum.beyond += into_light > 0 ? area : 0;
        }
    }
    for (const auto& [number, sum] : sums) {
        if (std::abs(sum.area / (piece * 2 * window) - 1) < 0.03) {  // the others are cut off by the picture's rim
            out.pieces.push_back({static_cast<double>(number) * piece, (sum.beyond - sum.light) / piece});
        }
    }
    return out;
}

// Looks from above at the edge, there where it is so far out in map `i`: a `share` of the map's radius away from the eye. It moves
// along the edge until that is so.
Camera camera_on_edge(const SunAxes& axes, const Edge& edge, std::size_t i, double share, double height, double wide) {
    const bool along_rows = runs_along_rows(axes);
    Place way;
    for (const double side : {0.6, -0.6}) {  // to one side, or the wall would stand in the way: the side that is further in the light
        const double aside = side * kRules.radius[i];
        double low = along_rows ? 0 : -height / kRules.radius[i], high = 1;  // it begins beside the eye or below it
        const auto way_with = [&](double far) { return floor_at(axes, along_rows ? far * kRules.radius[i] : aside, along_rows ? aside : far * kRules.radius[i], height); };
        for (int step = 0; step < 50; ++step) {
            const double middle = (low + high) / 2;
            (far_out(axes, i, {}, way_with(middle)) < share ? low : high) = middle;
        }
        way = side > 0 || edge.towards * way_with(low).z < edge.towards * way.z ? way_with(low) : way;
    }
    const Place eye{0.37 - way.x, height, edge.z - way.z}, at{0.37, 0, edge.z};
    const double distance = std::hypot(way.x, way.y, way.z);
    return Camera::looking(eye, at, static_cast<float>(2 * std::atan(wide / 2 / distance) * 180 / std::numbers::pi), kWidth, kHeight);
}

void test_roof(Land& land, const Sun& sun) {
    const Camera camera = Camera::looking({3, 1.7, 40}, {3, 0, 47}, 70, kWidth, kHeight);
    const std::vector<std::uint8_t> open = land.picture(camera, land.items), under = land.picture(camera, land.roofed);
    const std::size_t pixel = static_cast<std::size_t>(kHeight * 3 / 4) * kWidth + kWidth / 2;
    std::println("  under a roof {} of 765, in the open {}", brightness(under, pixel), brightness(open, pixel));
    CHECK(brightness(under, pixel) * 5 < brightness(open, pixel) * 4);
    CHECK(brightness(under, pixel) > 20);  // the sky still lights it
    CHECK(land.painter.numbers().shadow_maps == 4 && sun.to_sun.y > 0);
}

void test_place(Land& land, const Sun& sun) {
    const SunAxes axes(sun.to_sun);
    const Edge edge = edge_of(sun.to_sun);
    for (std::size_t i = 0; i < kRules.maps; ++i) {
        const double texel = kRules.texel(i) * across(axes);
        const Camera camera = camera_on_edge(axes, edge, i, 0.65, 0.4 * kRules.radius[i], 24 * texel);
        CHECK(far_out(axes, i, camera.eye, {0.37, 0, edge.z}) < kWhole && (i == 0 || far_out(axes, i - 1, camera.eye, {0.37, 0, edge.z}) > kGone));
        const Shares shares = shares_of(land, camera);
        const Seen seen = look_at_edge(camera, shares, edge, texel, texel);
        CHECK(seen.pieces.size() > 8);
        const double worst = std::ranges::max(seen.pieces, {}, [](const Piece& piece) { return std::abs(piece.off); }).off;
        std::println("  map {}: the edge lies at most {:.2f} texels beside its place, {} pixels beyond it are wrong", i + 1, std::abs(worst) / texel, seen.wrong);
        if (std::abs(worst) > texel || seen.wrong > 0) {
            write_png("shadow_edge_test_wrong_place.png", kWidth, kHeight, shares.picture);
        }
        CHECK(std::abs(worst) <= texel && seen.wrong == 0);
    }
}

void test_still(Land& land, const Sun& sun) {
    const SunAxes axes(sun.to_sun);
    const Edge edge = edge_of(sun.to_sun);
    const double texel = kRules.texel(0) * across(axes);
    std::array<double, 2> range{1e9, -1e9};
    const Camera first = camera_on_edge(axes, edge, 0, 0.65, 0.4 * kRules.radius[0], 16 * texel);
    for (int step = 0; step < 12; ++step) {
        const double by = step / 12.0 * kRules.texel(0);
        Camera camera = first;
        camera.eye = {first.eye.x + by, first.eye.y + by * 0.3, first.eye.z - by * 0.7};
        const Seen seen = look_at_edge(camera, shares_of(land, camera), edge, texel, texel);
        double sum = 0;
        for (const Piece& piece : seen.pieces) {
            sum += piece.off;
        }
        const double off = sum / static_cast<double>(seen.pieces.size());
        range = {std::min(range[0], off), std::max(range[1], off)};
    }
    std::println("  while the eye moves by one texel, the edge moves by {:.3f} of one", (range[1] - range[0]) / texel);
    CHECK(range[1] - range[0] < 0.05 * texel);
}

void test_borders(Land& land, const Sun& sun) {
    const SunAxes axes(sun.to_sun);
    const Edge edge = edge_of(sun.to_sun);
    for (std::size_t i = 0; i + 1 < kRules.maps; ++i) {
        const double radius = kRules.radius[i], coarse = kRules.texel(i + 1) * across(axes);
        const double piece = radius / (runs_along_rows(axes) ? 100 : 30);  // an edge across the rows is a stair of texels: only over many of them it is straight
        const Camera camera = camera_on_edge(axes, edge, i, (kWhole + kGone) / 2, 0.8 * radius, (runs_along_rows(axes) ? 0.5 : 0.9) * radius);
        const Shares shares = shares_of(land, camera);
        const Seen seen = look_at_edge(camera, shares, edge, coarse, piece);
        std::array<int, 3> where{};  // only the finer map, both, only the coarser
        double worst = 0, step = 0;
        for (std::size_t k = 0; k < seen.pieces.size(); ++k) {
            const double out_there = far_out(axes, i, camera.eye, {seen.pieces[k].x, 0, edge.z});
            ++where[out_there < kWhole ? 0 : out_there < kGone ? 1 : 2];
            worst = std::max(worst, std::abs(seen.pieces[k].off));
            if (k > 0 && seen.pieces[k].x - seen.pieces[k - 1].x < piece * 1.5) {
                step = std::max(step, std::abs(seen.pieces[k].off - seen.pieces[k - 1].off));
            }
        }
        std::println("  from map {} to {}: {} pieces before, {} between and {} beyond; at most {:.2f} of the coarser texels beside its place, the largest step {:.2f}, {} pixels wrong", i + 1, i + 2, where[0], where[1], where[2],
                     worst / coarse, step / coarse, seen.wrong);
        if (worst > coarse || step > 0.2 * coarse || seen.wrong > 0) {
            write_png("shadow_edge_test_wrong_border.png", kWidth, kHeight, shares.picture);
        }
        CHECK(std::ranges::all_of(where, [](int count) { return count >= 3; }));
        CHECK(worst <= coarse && step <= 0.2 * coarse && seen.wrong == 0);
    }
}

void test_nothing(Card& card, const Sun& sun) {
    CardPainter painter(card, 200, 120, 1, sun.to_sun);
    const Camera camera = Camera::looking({10, 20, -30}, {40, 25, 20}, 80, 200, 120);
    painter.draw(camera, {});
    const std::vector<std::uint8_t> before = painter.rgb();
    painter.draw_shadows(ShadowQuality::normal);
    painter.draw(camera, {});  // nobody has said yet what throws shadows
    CHECK(painter.rgb() == before);
    painter.throw_shadows({}, {});
    painter.draw(camera, {});
    CHECK(painter.rgb() == before);
    // Land whose shadow nobody asks for, and then land that was given back while the lists still name it.
    painter.use_materials(std::vector<Material>{{}, {0.3F, 0.3F, 0.3F}});
    const std::vector<DrawItem> floor{{painter.keep(mesh_of([](Int3 at) { return at.y == 0; })), {0, -1, 0}}};
    const double away = 9 / static_cast<double>(sun.to_sun.y);  // so far along the sun's rays the roof hangs above the floor
    const std::vector<DrawItem> roof{{painter.keep(mesh_of([](Int3 at) { return at.y == 9; })), {away * static_cast<double>(sun.to_sun.x), -1, away * static_cast<double>(sun.to_sun.z)}}};
    const Camera down = Camera::looking({16, 6, 10}, {16, 0, 16}, 60, 200, 120);
    painter.draw(down, floor);
    const std::vector<std::uint8_t> open = painter.rgb();
    painter.throw_shadows(roof, roof);
    for (int i = 0; i < 30; ++i) {  // until each map had its turn
        painter.draw(down, floor);
    }
    CHECK(painter.rgb() != open);
    painter.forget(roof[0].mesh);
    painter.draw_shadows(ShadowQuality::off);
    painter.draw_shadows(ShadowQuality::normal);
    painter.throw_shadows(roof, roof);
    painter.draw(down, floor);
    CHECK(painter.rgb() == open);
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
    for (const Sun& sun : kSuns) {
        std::println("{}", sun.name);
        Land land(*card, sun);
        test_roof(land, sun);
        test_place(land, sun);
        test_still(land, sun);
        test_borders(land, sun);
        test_nothing(*card, sun);
    }
}
