// The street without cells: that what is built from a map is closed, has no crumbs and no folds, is as high as the map says, and comes out the same twice.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <print>
#include <tuple>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/tools/smooth_street/land.hpp"
#include "engine/tools/smooth_street/letters.hpp"
#include "engine/tools/smooth_street/one_piece.hpp"
#include "engine/tools/smooth_street/outside.hpp"
#include "engine/tools/smooth_street/palette.hpp"
#include "engine/tools/smooth_street/town.hpp"
#include "engine/tools/smooth_street/trim.hpp"

using namespace street;
using engine::Shape;

namespace {

Thing way(Line line, Words words) {
    Thing out;
    out.line = std::move(line), out.words = std::move(words);
    return out;
}

// Two streets that cross, as in the true place, with a tram in one of them, and two houses on a slope.
MapCut small_map() {
    MapCut out;
    out.things.push_back(way({in_grid(-400, -12), in_grid(400, -12)}, {{"highway", "secondary"}, {"name", "Flinders Street"}, {"lanes", "4"}}));
    out.things.push_back(way({in_grid(7, -400), in_grid(7, 400)}, {{"highway", "secondary"}, {"name", "Swanston Street"}, {"lanes", "2"}}));
    out.things.push_back(way({in_grid(-400, -12), in_grid(400, -12)}, {{"railway", "tram"}}));
    const auto house = [&](std::int64_t id, double u, double v, double foot, double top) {
        out.slices.push_back({.structure = id, .low = foot, .high = foot + 6, .foot = foot, .kind = "Structure", .roof = "Flat", .outline = {in_grid(u, v), in_grid(u, v + 20), in_grid(u + 30, v + 20), in_grid(u + 30, v)}, .holes = {}});
        out.slices.push_back({.structure = id, .low = foot + 6, .high = top, .foot = foot, .kind = "Structure", .roof = "Flat", .outline = {in_grid(u, v), in_grid(u, v + 12), in_grid(u + 30, v + 12), in_grid(u + 30, v)}, .holes = {}});
    };
    house(1, 40, -80, 9, 31), house(2, -120, -80, 5, 22), house(3, 60, 40, 11, 24);
    return out;
}

bool sound(const Shape& shape, const char* name) {
    bool good = shape.triangles.size() % 3 == 0;
    for (const auto& c : shape.corners) {
        const float normal = length(c.normal);
        good = good && std::isfinite(c.at.x) && std::isfinite(c.at.y) && std::isfinite(c.at.z) && std::abs(normal - 1) < 1e-3F;
    }
    std::size_t crumbs = 0, turned_over = 0;
    for (std::size_t i = 0; i + 2 < shape.triangles.size(); i += 3) {
        const auto &a = shape.corners.at(shape.triangles[i]), &b = shape.corners.at(shape.triangles[i + 1]), &c = shape.corners.at(shape.triangles[i + 2]);
        const engine::Vec3 across = cross(b.at - a.at, c.at - a.at);
        crumbs += length(across) < 1e-7F ? 1 : 0;
        turned_over += length(across) > 1e-5F && dot(across, a.normal + b.normal + c.normal) <= 0 ? 1 : 0;
    }
    if (!good || crumbs + turned_over > 0) {
        std::println("{}: {} crumbs, {} turned over", name, crumbs, turned_over);
    }
    return good && crumbs + turned_over == 0;
}
bool sound(const Solid& solid, const char* name) {
    return std::ranges::all_of(solid.shapes, [&](const Shape& shape) { return sound(shape, name); });
}

// Each edge has a neighbour that runs the other way, so nothing can be seen through it.
bool closed(const Solid& solid) {
    std::map<std::array<std::array<long, 3>, 2>, int> edges;
    const auto key = [](engine::Vec3 p) { return std::array{std::lround(p.x * 1000), std::lround(p.y * 1000), std::lround(p.z * 1000)}; };
    for (const Shape& shape : solid.shapes) {
        for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
            for (std::size_t k = 0; k < 3; ++k) {
                const auto a = key(shape.corners[shape.triangles[i + k]].at), b = key(shape.corners[shape.triangles[i + (k + 1) % 3]].at);
                ++edges[{a, b}], --edges[{b, a}];
            }
        }
    }
    return std::ranges::all_of(edges, [](const auto& edge) { return edge.second == 0; });
}

void test_outlines() {
    const Line corner{{0, 0}, {0, 10}, {10, 10}, {10, 6}, {4, 6}, {4, 0}};
    CHECK(area_of(corner) > 0);
    Line other(corner.rbegin(), corner.rend());
    CHECK(area_of(other) < 0 && area_of(tidy(other)) > 0);
    CHECK(tidy({{0, 0}, {0, 5}, {0, 10}, {0, 10.001}, {10, 10}, {10, 0}}).size() == 4);
    CHECK(tidy({{0, 0}, {5, 5}}).empty());
    CHECK(is_in(corner, {2, 2}) && !is_in(corner, {8, 2}));
    CHECK(std::abs(signed_distance(corner, {2, 5}) + 2) < 1e-9 && std::abs(signed_distance(corner, {7, 3}) - 3) < 1e-9);
    // The triangles cover the outline but for its hole, and nothing twice.
    const Line hole{{1, 7}, {3, 7}, {3, 9}, {1, 9}};
    Line points = corner;
    points.insert(points.end(), hole.begin(), hole.end());
    double area = 0;
    for (const auto& t : triangles_of(corner, std::array{hole})) {
        const std::array three{points[t[0]], points[t[1]], points[t[2]]};
        CHECK(area_of(three) > 0);
        area += area_of(three);
    }
    CHECK(std::abs(area - (area_of(corner) - 4)) < 1e-9);
}

void test_solids() {
    const Line corner = tidy({{0, 0}, {0, 10}, {10, 10}, {10, 6}, {4, 6}, {4, 0}});
    Solid block;
    walls(block, Stuff::render, corner, 2, 9), lid(block, Stuff::render, corner, {}, 9), lid(block, Stuff::render, corner, {}, 2, false);
    CHECK(closed(block) && sound(block, "block"));
    Solid cube;
    box(cube, Stuff::steel, Front{}, {0, 0, 0}, {1, 2, 3});
    CHECK(closed(cube) && cube.triangles() == 12);
    Solid things;
    const Front f{};
    const Hole arch{1, 3, 1, 4, 1};
    pierced(things, Stuff::render, Stuff::render, f, 6, 5, std::array{arch, Hole{4, 5, 1, 3}}, 0.3F);
    sash(things, f, arch, {.frame = Stuff::steel, .glass = Stuff::window}), sill(things, Stuff::render, f, arch), arch_band(things, Stuff::render, f, arch, 0.3F, 0.1F, 9);
    balustrade(things, Stuff::render, f, 0, 4, 0, 1, 0), column(things, Stuff::render, Stuff::render, f, 0.3F, 4), clock(things, f, 1, 10.5, Stuff::steel);
    dentils(things, Stuff::render, f, 0, 4, 0, 0.2F, 0.2F, 0.4F);
    write(things, Stuff::gilt, f, "ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789&.-'/!*", 1);
    CHECK(sound(things, "trim"));
    // The wall about its holes covers what the holes leave.
    Solid wall;
    pierced(wall, Stuff::render, Stuff::steel, f, 6, 5, std::array{Hole{1, 3, 1, 4}, Hole{4, 5, 1, 3}}, 0.3F);
    double area = 0;
    const Shape& flat = wall.of(Stuff::render);
    for (std::size_t i = 0; i < flat.triangles.size(); i += 3) {
        area += static_cast<double>(length(cross(flat.corners[flat.triangles[i + 1]].at - flat.corners[flat.triangles[i]].at, flat.corners[flat.triangles[i + 2]].at - flat.corners[flat.triangles[i]].at))) / 2;
    }
    CHECK(std::abs(area - (30 - 6 - 2)) < 1e-3);
}

void test_land() {
    const Land land(small_map());
    CHECK(std::abs(land.height(in_grid(55, -70)) - 9) < 0.8 && std::abs(land.height(in_grid(-105, -70)) - 5) < 0.8);
    CHECK(land.to_road(in_grid(100, -12)) < -6 && land.to_road(in_grid(100, 20)) > 10);
    // Seen from above, the ground lies over each place once: no gap and no fold. Under houses it is left out.
    std::map<std::tuple<long, long>, double> area;
    for (const Ground& piece : land.meshes()) {
        CHECK(sound(piece.solid, "ground"));
        for (const Shape& shape : piece.solid.shapes) {
            for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
                const auto &a = shape.corners[shape.triangles[i]], &b = shape.corners[shape.triangles[i + 1]], &c = shape.corners[shape.triangles[i + 2]];
                if (a.normal.y > 0.5F) {
                    const Point middle{static_cast<double>(a.at.x + b.at.x + c.at.x) / 3, static_cast<double>(a.at.z + b.at.z + c.at.z) / 3};
                    area[{std::lround(std::floor((dot(middle, kAlongFlinders) + 290) / 5)), std::lround(std::floor((dot(middle, kAlongSwanston) + 230) / 5))}] += static_cast<double>(cross(b.at - a.at, c.at - a.at).y) / 2;
                }
            }
        }
    }
    int wrong = 0;
    for (const auto& [square, covered] : area) {
        const auto [i, j] = square;
        const double u = -290 + 5.0 * static_cast<double>(i), v = -230 + 5.0 * static_cast<double>(j);
        const bool by_house = (u > 30 && u < 95 && v > -90 && v < -50) || (u > -130 && u < -80 && v > -90 && v < -50) || (u > 50 && u < 100 && v > 30 && v < 70);
        wrong += !by_house && std::abs(covered - 25) > 0.05 ? 1 : 0;
        wrong += covered > 25.05 ? 1 : 0;
    }
    std::println("{} squares of ground, {} not covered just once", area.size(), wrong);
    CHECK(area.size() > 10000 && wrong == 0);
}

// The picture of the ground knows the ground as its mesh has it: what is road there lies as low as a road here.
void test_under() {
    const Land land(small_map());
    for (double v = -60; v < 60; v += 0.7) {
        const Land::Under under = land.under(in_grid(100.3, v));
        CHECK((under.road < 0) == (land.to_road(in_grid(100.3, v)) < 0) || std::abs(under.road) < 0.15F);
    }
    const Point middle = in_grid(100, -12);
    CHECK(land.road_height(middle) > land.height(middle) - kKerbHigh + 0.05);  // arched
    CHECK(tile_at(in_grid(kNearWest + 1, kNearNorth + 1)) == 0 && tile_at(in_grid(kNearEast + 50, 0)) == -1);
    CHECK(length(corner_of_tile(kTilesAcross + 1) - Point{kNearWest + kTileWide, kNearNorth + kTileWide}) < 1e-9);
}

void test_town() {
    const MapCut cut = small_map();
    const Town town = build_town(cut), again = build_town(cut);
    CHECK(town.built.size() == again.built.size() && town.stamps.size() == again.stamps.size());
    for (std::size_t i = 0; i < town.built.size(); ++i) {
        const Built& built = town.built[i];
        CHECK(sound(built.solid, built.name.c_str()));
        for (std::size_t k = 0; k < kStuffs; ++k) {
            const Shape &a = built.solid.shapes[k], &b = again.built[i].solid.shapes[k];
            CHECK(a.triangles == b.triangles && a.corners.size() == b.corners.size() && std::ranges::equal(a.corners, b.corners, [](const auto& p, const auto& q) { return p.at.x == q.at.x && p.at.y == q.at.y && p.at.z == q.at.z; }));
        }
        if (built.name == "house 1") {  // as high as the map says
            constexpr float kTop = 31, kPlant = 6;  // what stands on its roof is no higher than that
            bool edge = false;
            float top = 0;
            for (const Shape& shape : built.solid.shapes) {
                for (const auto& c : shape.corners) {
                    top = std::max(top, c.at.y), edge = edge || std::abs(c.at.y - kTop) < 1e-4F;
                }
            }
            CHECK(edge && top < kTop + kPlant);
        }
    }
    for (const Stamp& stamp : town.stamps) {
        CHECK(sound(stamp.solid, stamp.name.c_str()));
    }
    // There are people, each on the ground, and nobody walks through another.
    CHECK(town.people.size() > 40 && town.people.size() == again.people.size());
    std::size_t through = 0;
    const Land land(cut);
    for (double t = 0; t < kClearFor; t += 2) {
        std::vector<Stance> there;
        for (const Passer& one : town.people) {
            there.push_back(stance_of(one, t));
            const Point at{static_cast<double>(there.back().at.x), static_cast<double>(there.back().at.z)};
            if (one.heights.size() > 1) {  // all but those on the station's steps
                CHECK(std::abs(static_cast<double>(there.back().at.y) - land.height(at)) < 0.2);
            }
        }
        for (std::size_t i = 0; i < there.size(); ++i) {
            for (std::size_t k = 0; k < i; ++k) {
                through += length(there[i].at - there[k].at) < 0.5F ? 1 : 0;
            }
        }
    }
    CHECK(through == 0);
}

// A model of three parts as one: its triangles, its levels and its pictures' colours are still there, each in a square that no other touches.
void test_one_piece() {
    const Shape ball = engine::ball(8), box = engine::rounded_box({1, 1, 1}, 0.1F, 8);
    engine::ShapeLevels half{.triangles = {ball.triangles.begin(), ball.triangles.begin() + 30}, .levels = {{.first = 0, .count = 30}}};
    const std::array patches{Patch{.shape = &ball, .levels = &half, .edge = 8}, Patch{.shape = &box, .edge = 0}, Patch{.shape = &ball, .levels = &half, .edge = 32}};
    const OnePiece all = in_one_piece(patches);
    CHECK(all.shape.corners.size() == 2 * ball.corners.size() + box.corners.size() && all.shape.triangles.size() == 2 * ball.triangles.size() + box.triangles.size());
    CHECK(all.levels.levels.size() == 1 && all.levels.levels[0].count == 60 + box.triangles.size());  // what has no simpler ones stays whole
    CHECK(std::ranges::max(all.levels.triangles) < all.shape.corners.size());
    for (std::size_t i = 0; i < all.squares.size(); ++i) {
        for (std::size_t k = 0; k < i; ++k) {
            const Square &a = all.squares[i], &b = all.squares[k];
            CHECK(a.x + a.edge <= b.x || b.x + b.edge <= a.x || a.y + a.edge <= b.y || b.y + b.edge <= a.y);
        }
        CHECK(all.squares[i].x + all.squares[i].edge <= all.edge && all.squares[i].y + all.squares[i].edge <= all.edge);
    }
    engine::Image image{all.edge, all.edge, std::vector<std::uint8_t>(static_cast<std::size_t>(all.edge * all.edge) * 4, 0)};
    paint(image, all.squares[1], {}, {1, 0, 0});
    const auto& at = all.shape.corners[ball.corners.size()].texture;
    const auto point = static_cast<std::size_t>(static_cast<int>(at[1] * static_cast<float>(all.edge)) * all.edge + static_cast<int>(at[0] * static_cast<float>(all.edge))) * 4;
    CHECK(image.rgba[point] == 255 && image.rgba[point + 1] == 0 && image.rgba[point + 3] == 255);
}
void test_outside() {  // of a ball in a box nothing is seen, of the box all
    const Shape ball = engine::ball(8), box = engine::rounded_box({1.5F, 1.5F, 1.5F}, 0.1F, 8);
    const std::array<const Shape*, 2> both{&ball, &box};
    const auto seen = seen_from_outside(both);
    CHECK(!std::ranges::contains(seen[0], true) && without_hidden(ball.triangles, seen[0]).empty());
    std::size_t hidden = 0;  // but what looks straight down
    for (std::size_t i = 0; i < box.corners.size(); ++i) {
        hidden += !seen[1][i] && box.corners[i].normal.y > -0.5F ? 1 : 0;
    }
    CHECK(hidden == 0);
}
void test_palette() {
    Solid two;
    box(two, Stuff::steel, standing(0, 0, 0), {0, 0, 0}, {1, 1, 1}), box(two, Stuff::black, standing(0, 0, 0), {1, 0, 0}, {2, 1, 1}), box(two, Stuff::bark, standing(0, 0, 0), {2, 0, 0}, {3, 1, 1});
    const Solid one = with_palette(two);
    CHECK(one.triangles() == two.triangles() && one.shapes[static_cast<std::size_t>(Stuff::steel)].triangles.empty() && !one.shapes[static_cast<std::size_t>(Stuff::bark)].triangles.empty());
    const PalettePictures pictures = palette_for({});
    const auto& first = one.shapes[static_cast<std::size_t>(Stuff::palette)].corners.front().texture;
    const auto wide = static_cast<float>(pictures.rough_metal.width);
    const auto point = static_cast<std::size_t>(static_cast<int>(first[1] * wide) * pictures.rough_metal.width + static_cast<int>(first[0] * wide)) * 4;
    CHECK(pictures.rough_metal.rgba[point + 2] == 255);  // steel comes first of the two, and is metal
}

}  // namespace

int main() {
    test_outlines();
    test_solids();
    test_land();
    test_under();
    test_town();
    test_one_piece();
    test_outside();
    test_palette();
}
