// Corners in 24 bytes: how far off each part is after packing and unpacking, and that it is never more than the header says.
#include "engine/render/packed_shape.hpp"

#include <numbers>
#include <print>
#include <stdexcept>

#include "engine/render/exact.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/shape_checks.hpp"

using namespace engine;

namespace {

double degrees_apart(Vec3 a, Vec3 b) {  // the sine, for near 0 a cosine says nothing
    return std::asin(std::min(length(cross(unit_or(exact(a), {}), unit_or(exact(b), {}))), 1.0)) * 180 / std::numbers::pi;
}

void must_be_near(const Shape& old, const PackedShape& made) {
    const Shape back = unpacked(made);
    must_fit(back);
    const PackedError most = packed_error(made.box);
    CHECK(back.triangles == old.triangles && back.skin == old.skin && back.extra == old.extra && back.corners.size() == old.corners.size());
    for (std::size_t i = 0; i < old.corners.size(); ++i) {
        const ShapeCorner &a = old.corners[i], &b = back.corners[i];
        const Exact3 off = exact(a.at) - exact(b.at);
        CHECK(std::abs(off.x) <= static_cast<double>(most.at.x) && std::abs(off.y) <= static_cast<double>(most.at.y) && std::abs(off.z) <= static_cast<double>(most.at.z));
        CHECK(a.texture == b.texture && b.along[3] == (a.along[3] < 0 ? -1.0F : 1.0F));
        CHECK(std::abs(length(b.normal) - 1) < 1e-6F);
        CHECK(a.normal == Vec3{} ? b.normal == Vec3(0, 1, 0) : degrees_apart(a.normal, b.normal) <= static_cast<double>(most.degrees) && dot(unit_or(exact(a.normal), {}), exact(b.normal)) > 0);
        const Vec3 along{a.along[0], a.along[1], a.along[2]}, along_back{b.along[0], b.along[1], b.along[2]};
        CHECK(along == Vec3{} ? along_back == Vec3(1, 0, 0) : degrees_apart(along, along_back) <= static_cast<double>(most.degrees));
    }
}

void directions() {
    double worst = 0;
    Dice dice;
    Shape all;
    const auto one = [&] { return static_cast<float>(dice.next(2'000'001)) / 1'000'000 - 1; };
    for (int i = 0; i < (kWatched ? 20'000 : 1'000'000); ++i) {
        const Vec3 way{one(), one(), one()};
        all.corners.push_back({.at = {}, .normal = way, .along = {way.z, way.x, way.y, one()}});
    }
    for (const Vec3 way : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
        all.corners.push_back({.at = {}, .normal = way});
        CHECK(unpacked(packed(Shape{.corners = {all.corners.back()}, .triangles = {}})).corners[0].normal == way);  // what is straight stays so
    }
    const PackedShape made = packed(all);
    must_be_near(all, made);
    const Shape back = unpacked(made);
    for (std::size_t i = 0; i < all.corners.size(); ++i) {
        worst = std::max(worst, degrees_apart(all.corners[i].normal, back.corners[i].normal));
    }
    std::println("the worst of {} directions is off by {:.5f} degrees", all.corners.size(), worst);
}

void one_box_for_all() {
    // What touches packs to the same place, whichever shape it is in, and levels too.
    const Shape a = square(7);
    Shape b = square(9);
    std::ranges::for_each(b.corners, [](ShapeCorner& one) { one.at = {one.at.x, one.at.y + 1, 3}; });
    const std::array<const Shape*, 2> both{&a, &b};
    const PackedBox box = box_round(both);
    CHECK(box.middle == Vec3(0.5F, 1, 1.5F) && box.half == Vec3(0.5F, 1, 1.5F));
    must_be_near(a, packed(a, box)), must_be_near(b, packed(b, box));
    CHECK(throws<std::invalid_argument>([&] { packed(b, packed(a).box); }));
    CHECK(throws<std::invalid_argument>([&] { packed(a, {.middle = {}, .half = {std::nanf(""), 1, 1}}); }));
}

// What goes to the card: the place and the picture as they were, and both directions nearly.
void for_the_card() {
    double normal = 0, along = 0;
    for (int i = 0; i < 200'000; ++i) {
        const double high = 1 - 2 * (i + 0.5) / 200'000, round = i * 2.399963, wide = std::sqrt(1 - high * high);  // evenly over a ball
        const Vec3 way{static_cast<float>(wide * std::cos(round)), static_cast<float>(high), static_cast<float>(wide * std::sin(round))}, other{way.y, way.z, -way.x};
        const ShapeCorner from{.at = way * 1234.5F, .normal = way, .texture = {way.x * 100, way.y}, .along = {other.x, other.y, other.z, i % 2 == 0 ? 1.0F : -1.0F}}, back = corner_of(card_corner(from));
        CHECK(back.at == from.at && back.texture == from.texture && back.along[3] == from.along[3]);
        normal = std::max(normal, degrees_apart(back.normal, way)), along = std::max(along, degrees_apart({back.along[0], back.along[1], back.along[2]}, other));
    }
    std::println("on the card: a normal is off by {:.4f} degrees at most, the way of a picture by {:.4f}", normal, along);
    CHECK(normal < 0.0038 && along < 0.0076);
    for (const Vec3 straight : {Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
        const ShapeCorner back = corner_of(card_corner({.at = {}, .normal = straight, .along = {straight.x, straight.y, straight.z, 1}}));
        CHECK(back.normal == straight && back.along == (std::array<float, 4>{straight.x, straight.y, straight.z, 1}));
    }
    CHECK((corner_of(card_corner({.at = {}, .normal = {}, .along = {}})).normal == Vec3{0, 1, 0}));  // nothing is straight up
}

}  // namespace

int main() {
    directions();
    for_the_card();
    one_box_for_all();
    for (const auto& [name, shape] : strange_shapes()) {
        must_be_near(shape, packed(shape));
        CHECK(packed(shape).corners == packed(shape).corners);
    }
    const Shape car = net(200, 200, [](float u, float v) { return corner_at({u * 2, 1.5F * v, u * v * 5}, {u, v, 1}, {u * 40, v}); });
    must_be_near(car, packed(car));
    const PackedError most = packed_error(packed(car).box);
    std::println("in a box of 2 x 1.5 x 5 m: at most {:.4f}, {:.4f}, {:.4f} mm", static_cast<double>(most.at.x) * 1000, static_cast<double>(most.at.y) * 1000, static_cast<double>(most.at.z) * 1000);
    CHECK(most.at.z < 0.00004F);
}
