// Models of boxes as shapes of triangles: every corner has to lie where place_parts() puts that corner of the box, and every side has to look where that one
// looks and wear its colour.
#include "engine/view/box_shapes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <print>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/base/side.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

// All ways to move, one part on another on a third, a part without boxes, and sides in other colours.
constexpr std::string_view kTram = R"(model tram
drives metres doors
colour paint #c03020 #2040c0 #30a040 rough 0.4
colour steel #a0a0a8 rough 0.3 metal
colour lamp #ffffd0 glows
colour window #203040 clear 0.4 rough 0.1
colour sign #ff8000 glows clear 0.5
part body
  box paint -1.2 0.4 -5  1.2 1.2 5  front steel back lamp
  box window -1.1 1.2 -4.9  1.1 2.6 4.9  top paint bottom paint
part bogie on body
  pivot 0 0.4 -3
  turn y 15 by doors
part wheel on bogie
  pivot 0.7 0.4 -3
  turn x -360 by metres every 2.5
  box steel 0.6 0 -3.4  0.8 0.8 -2.6  left paint
part door on body
  lean z 3
  slide z 0.9 by doors
  box window 1.2 0.5 -0.4  1.25 2.4 0.4  top steel
part arm on door
  pivot 1.25 2.4 0
  swing x 40 by metres every 3
  lean y 20
  slide y -0.2 by doors
  box sign 1.2 2.4 -0.05  1.3 2.9 0.05
)";

float apart(Vec3 a, Vec3 b) { return std::sqrt(dot(a - b, a - b)); }

struct Seen {  // a side of a box, from the eye
    std::array<Vec3, 4> corners;
    Vec3 normal;
    std::uint16_t part = 0, colour = 0;
    bool found = false;
};

// The simple way: each side of each box, put where place_parts() says.
std::vector<Seen> sides_of(const BoxModel& model, const std::vector<Placement>& placements) {
    std::vector<Seen> out;
    for (const ModelBox& box : model.boxes) {
        const Placement& at = placements[box.part];
        for (const Side side : kSides) {
            Seen seen{.corners = {}, .normal = {}, .part = box.part, .colour = box.colour[index_of(side)]};
            std::size_t many = 0;
            for (unsigned i = 0; i < 8; ++i) {
                if ((i >> axis_of(side) & 1U) == (is_positive(side) ? 1U : 0U)) {
                    seen.corners[many++] = at.put({(i & 1U) != 0 ? box.high.x : box.low.x, (i & 2U) != 0 ? box.high.y : box.low.y, (i & 4U) != 0 ? box.high.z : box.low.z});
                }
            }
            std::array<float, 3> way{};
            way[static_cast<std::size_t>(axis_of(side))] = is_positive(side) ? 1.0F : -1.0F;
            seen.normal = at.turned({way[0], way[1], way[2]});
            out.push_back(seen);
        }
    }
    return out;
}

void compare(const BoxModel& model, const BoxShapes& shapes, const Pose& pose, const Drives& drives, Place eye, float most) {
    std::vector<Placement> placements(model.parts.size());
    place_parts(model, pose, drives, eye, placements);
    std::vector<Transform> parts(model.parts.size());
    parts_at(model, pose, drives, parts);
    std::vector<Seen> sides = sides_of(model, placements);
    for (const BoxPiece& piece : shapes.pieces) {
        const Transform& at = parts[piece.part];
        CHECK(std::abs(dot(at.turn, at.turn) - 1) < 1e-5F);
        CHECK(!piece.shape.triangles.empty() && piece.shape.corners.size() % 4 == 0 && piece.shape.triangles.size() * 4 == piece.shape.corners.size() * 6);
        const auto put = [&](const ShapeCorner& corner) { return at.put(corner.at) - eye; };
        for (std::size_t first = 0; first < piece.shape.corners.size(); first += 4) {
            const auto side = std::ranges::find_if(sides, [&](const Seen& seen) {
                return !seen.found && seen.part == piece.part && seen.colour == piece.colour && std::ranges::all_of(seen.corners, [&](Vec3 wanted) {
                    return std::ranges::any_of(std::span(piece.shape.corners).subspan(first, 4), [&](const ShapeCorner& corner) {
                        return apart(put(corner), wanted) < most && apart(turned(at.turn, corner.normal), seen.normal) < 1e-3F;
                    });
                });
            });
            CHECK(side != sides.end());
            side->found = true;
        }
        for (std::size_t i = 0; i < piece.shape.triangles.size(); i += 3) {  // seen from outside they go anticlockwise
            const std::array corners{piece.shape.corners[piece.shape.triangles[i]], piece.shape.corners[piece.shape.triangles[i + 1]], piece.shape.corners[piece.shape.triangles[i + 2]]};
            const Vec3 across = cross(put(corners[1]) - put(corners[0]), put(corners[2]) - put(corners[0]));
            CHECK(dot(unit(across), turned(at.turn, corners[0].normal)) > 0.99F);
        }
    }
    CHECK(std::ranges::all_of(sides, &Seen::found));  // and none is missing
}

void test_against_place_parts() {
    const BoxModel tram = read_model(kTram, "tram");
    const BoxShapes shapes = shapes_of(tram);
    CHECK(shapes.pieces.size() == 9);  // paint, steel, lamp and window of the body; two of the wheel and two of the door; the sign
    for (std::size_t i = 1; i < shapes.pieces.size(); ++i) {
        CHECK(std::pair(shapes.pieces[i - 1].part, shapes.pieces[i - 1].colour) < std::pair(shapes.pieces[i].part, shapes.pieces[i].colour));
    }
    compare(tram, shapes, {}, {}, {}, 1e-4F);
    Dice dice;
    const auto number = [&](float most) { return (static_cast<float>(dice.next(2001)) / 1000 - 1) * most; };
    for (int i = 0; i < 500; ++i) {
        const Place eye{number(300'000), number(100), number(300'000)};  // far from the middle of the world too: that is why places are doubles
        const Pose pose{eye + Vec3{number(50), number(5), number(50)}, evened({number(1), number(1), number(1), 1.01F + number(1)})};
        compare(tram, shapes, pose, {{number(40), number(1)}}, eye, 1e-3F);
    }
}

void test_surfaces() {
    const BoxModel tram = read_model(kTram, "tram");
    const BoxShapes shapes = shapes_of(tram);
    CHECK(shapes.surfaces.size() == tram.palette.size() && shapes.colours == tram.colours && shapes.variants == tram.variants && shapes.variants > 1);
    bool differ = false;
    for (std::size_t variant = 0; variant < 3 * shapes.variants; ++variant) {
        for (const BoxPiece& piece : shapes.pieces) {
            const Material& m = tram.palette[variant % tram.variants * tram.colours + piece.colour];
            const Surface& s = shapes.surfaces[shapes.surface_of(piece, variant)];
            CHECK(s.rough == m.rough && s.metal == m.metal && s.clear == 1 - m.opacity && s.varnish == 0 && s.holes == 0);
            if (m.glows) {  // black and shining: a lamp, see Surface::metal
                CHECK(s.red == 0 && s.green == 0 && s.blue == 0 && (s.shines == std::array{m.red * m.opacity, m.green * m.opacity, m.blue * m.opacity}));
            } else {
                CHECK(s.red == m.red && s.green == m.green && s.blue == m.blue && (s.shines == std::array{0.0F, 0.0F, 0.0F}));
            }
            differ = differ || s.red != shapes.surfaces[shapes.surface_of(piece, 0)].red;
        }
    }
    CHECK(differ);
}

// A snapshot takes every piece as it stands in box_shapes.hpp, however often the turns of its parts were joined.
void test_into_snapshot() {
    const BoxModel tram = read_model(kTram, "tram");
    const BoxShapes shapes = shapes_of(tram);
    std::vector<Transform> parts(tram.parts.size());
    parts_at(tram, posed({1000, 2, -500}, 1, 0.1F), {{12.3F, 0.5F}}, parts);
    Snapshot snapshot;
    for (std::uint32_t i = 0; const BoxPiece& piece : shapes.pieces) {
        must_fit(piece.shape);
        CHECK(snapshot.add({.at = parts[piece.part].at, .turn = parts[piece.part].turn, .mesh = MeshId{i + 1}, .material = MaterialId{static_cast<std::uint32_t>(shapes.surface_of(piece, 3)) + 1}, .id = InstanceId{1}, .part = i}));
        ++i;
    }
    CHECK(snapshot.size() == shapes.pieces.size());
}

void test_wrong_models() {
    BoxModel bad = read_model(kTram, "tram");
    bad.boxes[0].colour[2] = 99;
    CHECK(throws<std::invalid_argument>([&] { shapes_of(bad); }));
    bad = read_model(kTram, "tram");
    bad.palette.pop_back();
    CHECK(throws<std::invalid_argument>([&] { shapes_of(bad); }));
    bad = read_model(kTram, "tram");
    std::swap(bad.boxes[1].low.y, bad.boxes[1].high.y);
    CHECK(throws<std::invalid_argument>([&] { shapes_of(bad); }));
    bad = read_model(kTram, "tram");
    bad.boxes[1].low.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(throws<std::invalid_argument>([&] { shapes_of(bad); }));
    for (const int on : {2, 3, 99}) {  // itself, a later one, and none
        bad = read_model(kTram, "tram");
        bad.parts[2].on = on;
        CHECK(throws<std::invalid_argument>([&] { shapes_of(bad); }));
    }
}

}  // namespace

int main() {
    test_against_place_parts();
    test_surfaces();
    test_into_snapshot();
    test_wrong_models();
    std::println("models of boxes as shapes: all good");
}
