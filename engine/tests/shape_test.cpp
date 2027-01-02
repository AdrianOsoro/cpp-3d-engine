// Shapes of triangles as numbers: closed, every triangle seen from outside, and with normals and directions that fit.
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <print>
#include <stdexcept>

#include "engine/tests/check.hpp"
#include "engine/view/shape.hpp"

using namespace engine;

namespace {

void test_shape(const Shape& shape, float area, float volume) {
    must_fit(shape);
    std::map<std::array<std::int64_t, 6>, int> edges;  // by place, because corners on the seam are there twice
    const auto key = [](Vec3 a, Vec3 b) {
        const auto whole = [](float v) { return static_cast<std::int64_t>(std::lround(v * 1e4F)); };
        return std::array{whole(a.x), whole(a.y), whole(a.z), whole(b.x), whole(b.y), whole(b.z)};
    };
    float surface = 0, inside = 0;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const std::array corners{shape.corners[shape.triangles[i]], shape.corners[shape.triangles[i + 1]], shape.corners[shape.triangles[i + 2]]};
        const Vec3 across = cross(corners[1].at - corners[0].at, corners[2].at - corners[0].at);
        surface += std::sqrt(dot(across, across)) / 2;
        inside += dot(corners[0].at, across) / 6;
        for (std::size_t k = 0; k < 3; ++k) {
            CHECK(dot(unit(across), corners[k].normal) > 0.8F);
            ++edges[key(corners[k].at, corners[(k + 1) % 3].at)];
        }
    }
    for (const auto& [edge, count] : edges) {  // the triangle beside it goes along the same edge the other way
        const auto back = edges.find({edge[3], edge[4], edge[5], edge[0], edge[1], edge[2]});
        CHECK(count == 1 && back != edges.end() && back->second == 1);
    }
    CHECK(std::abs(surface / area - 1) < 0.02F && std::abs(inside / volume - 1) < 0.02F);
    for (const ShapeCorner& c : shape.corners) {
        const Vec3 along{c.along[0], c.along[1], c.along[2]};
        CHECK(std::abs(dot(c.normal, c.normal) - 1) < 1e-5F && std::abs(dot(along, along) - 1) < 1e-5F && std::abs(dot(along, c.normal)) < 1e-5F);
    }
    // `along` is where the picture's first number grows, and cross(normal, along) times its last where the second does.
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const std::array corners{shape.corners[shape.triangles[i]], shape.corners[shape.triangles[i + 1]], shape.corners[shape.triangles[i + 2]]};
        const Vec3 one = corners[1].at - corners[0].at, two = corners[2].at - corners[0].at;
        const float u1 = corners[1].texture[0] - corners[0].texture[0], v1 = corners[1].texture[1] - corners[0].texture[1];
        const float u2 = corners[2].texture[0] - corners[0].texture[0], v2 = corners[2].texture[1] - corners[0].texture[1], whole = u1 * v2 - u2 * v1;
        const Vec3 right = (one * v2 - two * v1) * (1 / whole), down = (two * u1 - one * u2) * (1 / whole), along{corners[0].along[0], corners[0].along[1], corners[0].along[2]};
        CHECK(dot(unit(right), along) > 0.7F && dot(unit(down), cross(corners[0].normal, along) * corners[0].along[3]) > 0.7F);
    }
}

// Six flat sides, each with its own four corners: a side that shared one with the next would be lit as if the edge were round.
void test_sharp_box() {
    const Vec3 half{0.9F, 0.4F, 0.2F};
    const Shape box = sharp_box(half);
    test_shape(box, 8 * (half.x * half.y + half.y * half.z + half.z * half.x), 8 * half.x * half.y * half.z);
    CHECK(box.corners.size() == 24 && box.triangles.size() == 36);
    std::array<int, 6> sides{};
    for (const ShapeCorner& c : box.corners) {
        CHECK(std::abs(c.at.x) == half.x && std::abs(c.at.y) == half.y && std::abs(c.at.z) == half.z);  // to the last bit, so that boxes side by side have no gap
        CHECK(std::abs(c.normal.x) + std::abs(c.normal.y) + std::abs(c.normal.z) == 1 && dot(c.normal, c.at) > 0);
        ++sides[c.normal.x != 0 ? (c.normal.x > 0 ? 0 : 1) : c.normal.y != 0 ? (c.normal.y > 0 ? 2 : 3) : (c.normal.z > 0 ? 4 : 5)];
        if (c.normal.y == 0) {  // a picture stands upright on the walls
            CHECK(c.texture[1] == (c.at.y > 0 ? 0.0F : 1.0F));
        }
    }
    CHECK((sides == std::array{4, 4, 4, 4, 4, 4}));
    const float nowhere = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    for (const Vec3 bad : {Vec3{0, 1, 1}, Vec3{1, -1, 1}, Vec3{1, 1, nowhere}, Vec3{endless, 1, 1}}) {
        CHECK(throws<std::invalid_argument>([&] { sharp_box(bad); }));
    }
}

}  // namespace

int main() {
    test_sharp_box();
    constexpr float kPi = 3.14159265F;
    test_shape(ball(64), 4 * kPi, 4 * kPi / 3);
    test_shape(capsule(0.5F, 0.75F, 64), kPi + 1.5F * kPi, kPi / 6 + 1.5F * kPi / 4);
    test_shape(ring(2, 0.5F, 96, 48), 4 * kPi * kPi, kPi * kPi);
    // The faces, the four quarters of a cylinder along each edge, and a ball at the corners.
    const float x = 0.9F, y = 0.4F, z = 0.2F, r = 0.1F, edges = 8 * (x + y + z) - 24 * r;
    const float flat = 8 * ((x - r) * (y - r) + (y - r) * (z - r) + (z - r) * (x - r)), core = 8 * (x - r) * (y - r) * (z - r);
    test_shape(rounded_box({x, y, z}, r, 64), flat + edges / 4 * 2 * kPi * r + 4 * kPi * r * r, core + flat * r + edges / 4 * kPi * r * r + 4 * kPi / 3 * r * r * r);
    CHECK(throws<std::invalid_argument>([] { rounded_box({1, 1, 0.05F}, 0.1F, 8); }));
    // A beam: two ends, and between them the four sides and four quarters of a cylinder.
    const float end = 4 * y * z - (4 - kPi) * r * r, round_it = 4 * (y + z) - 8 * r + 2 * kPi * r;
    test_shape(timber({x, y, z}, r, 2, {0.3F, 0.7F}), 2 * end + 2 * x * round_it, 2 * x * end);
    CHECK(throws<std::invalid_argument>([] { timber({1, 1, 0.05F}, 0.1F, 2, {}); }));
    // A formula of a ball is that ball, and where it closes there is no seam in the light.
    const auto formula = [](float round, float down) { return Vec3{std::sin(down * kPi) * std::cos(2 * kPi * round), std::cos(down * kPi), -std::sin(down * kPi) * std::sin(2 * kPi * round)}; };
    const Shape bent_ball = bent(64, 32, formula);
    test_shape(bent_ball, 4 * kPi, 4 * kPi / 3);
    for (const ShapeCorner& c : bent_ball.corners) {
        CHECK(std::abs(c.at.y) > 0.99F || dot(c.normal, c.at) > 0.9999F);
    }
    CHECK(throws<std::invalid_argument>([&] { bent(2, 8, formula); }) && throws<std::invalid_argument>([] { bent(8, 8, [](float, float) { return Vec3{1 / 0.0F, 0, 0}; }); }));
    Shape bad = ball(8);
    bad.triangles[5] = static_cast<std::uint32_t>(bad.corners.size());
    CHECK(throws<std::invalid_argument>([&] { must_fit(bad); }));
    bad = ball(8);
    bad.triangles.pop_back();
    CHECK(throws<std::invalid_argument>([&] { must_fit(bad); }));
    bad = ball(8);
    bad.corners[3].normal.y = std::numeric_limits<float>::quiet_NaN();
    CHECK(throws<std::invalid_argument>([&] { must_fit(bad); }));
    CHECK(throws<std::invalid_argument>([] { capsule(1, 1, 6); }) && throws<std::invalid_argument>([] { ball(3); }) && throws<std::invalid_argument>([] { ring(1, 1, 8, 8); }));
    std::println("shapes: all good");
}
