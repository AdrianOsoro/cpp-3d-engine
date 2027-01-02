// A corner as the card has it: the place and the picture are as they were, and its two directions never farther off than the header says.
#include "engine/render/packed_corner.hpp"

#include <numbers>
#include <print>

#include "engine/render/exact.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/shape_checks.hpp"

using namespace engine;

namespace {

double degrees_apart(Vec3 a, Vec3 b) {  // the sine, for near 0 a cosine says nothing
    return std::asin(std::min(length(cross(unit_or(exact(a), {}), unit_or(exact(b), {}))), 1.0)) * 180 / std::numbers::pi;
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

// Of any length, and for corners that only a stranger would send: what comes back is a direction of length 1, and the same each time.
void any_direction() {
    Dice dice;
    const auto one = [&] { return static_cast<float>(dice.next(2'000'001)) / 1'000'000 - 1; };
    const auto near = [](const ShapeCorner& from) {
        const ShapeCorner back = corner_of(card_corner(from));
        const Vec3 along{from.along[0], from.along[1], from.along[2]}, along_back{back.along[0], back.along[1], back.along[2]};
        CHECK(card_corner(from) == card_corner(from) && back.at == from.at && back.texture == from.texture && back.along[3] == (from.along[3] < 0 ? -1.0F : 1.0F));
        CHECK(std::abs(length(back.normal) - 1) < 1e-6F && std::abs(length(along_back) - 1) < 1e-6F);
        CHECK(from.normal == Vec3{} ? back.normal == Vec3(0, 1, 0) : degrees_apart(from.normal, back.normal) < 0.0038 && dot(unit_or(exact(from.normal), {}), exact(back.normal)) > 0);
        CHECK(along == Vec3{} ? along_back == Vec3(1, 0, 0) : degrees_apart(along, along_back) < 0.0076);
    };
    for (int i = 0; i < (kWatched ? 20'000 : 1'000'000); ++i) {
        const Vec3 way{one(), one(), one()};
        near({.at = {}, .normal = way, .along = {way.z, way.x, way.y, one()}});
    }
    for (const auto& [name, shape] : strange_shapes()) {
        std::ranges::for_each(shape.corners, near);
    }
}

}  // namespace

int main() {
    for_the_card();
    any_direction();
}
