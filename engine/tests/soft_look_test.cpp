// The fine surface over the points of a soft body: closed where it should be, smooth, and where it moves the light on it moves with it.
#include "engine/view/soft_look.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <print>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

float size(Vec3 v) { return std::sqrt(dot(v, v)); }

// Every edge has a triangle on each side, which goes along it the other way: no hole, and nothing inside out.
bool closed(const Shape& shape) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> ways;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            ++ways[{shape.triangles[i + k], shape.triangles[i + (k + 1) % 3]}];
        }
    }
    return std::ranges::all_of(ways, [&](const auto& way) { return way.second == 1 && ways.contains({way.first.second, way.first.first}); });
}
float inside(const Shape& shape) {
    float all = 0;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const auto at = [&](std::size_t k) { return shape.corners[shape.triangles[i + k]].at; };
        all += dot(at(0), cross(at(1), at(2))) / 6;
    }
    return all;
}

struct Sheet {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> skin;
    std::vector<std::array<float, 2>> texture;
};
Sheet sheet(int cells) {  // a metre each way, looks south
    Sheet out;
    for (int row = 0; row <= cells; ++row) {
        for (int column = 0; column <= cells; ++column) {
            const float x = static_cast<float>(column) / static_cast<float>(cells), y = static_cast<float>(row) / static_cast<float>(cells);
            out.points.push_back({x, 1 - y, 0});
            out.texture.push_back({x, y});
            if (row < cells && column < cells) {
                const auto a = static_cast<std::uint32_t>(row * (cells + 1) + column), b = a + static_cast<std::uint32_t>(cells) + 1;
                out.skin.insert(out.skin.end(), {a, b, b + 1, a, b + 1, a + 1});
            }
        }
    }
    return out;
}

void test_flat() {
    const Sheet flat = sheet(4);
    for (const int finer : {0, 1, 2}) {
        SoftLook look(flat.skin, flat.points, {.thick = 0.02F, .finer = finer, .texture = flat.texture});
        const Shape& shape = look.shape();
        const std::size_t side = shape.corners.size() / 2;
        std::println("flat, {} times finer: {} triangles, {}, a volume of {:.5f}", finer, shape.triangles.size() / 3, closed(shape) ? "closed" : "open", inside(shape));
        CHECK(shape.triangles.size() / 3 == (2 * 32U << (2 * finer)) + 2 * (16U << finer) && closed(shape) && std::abs(inside(shape) - 0.02F) < 1e-4F);
        for (std::size_t i = 0; i < shape.corners.size(); ++i) {
            const ShapeCorner& c = shape.corners[i];
            const float out = i < side ? 1 : -1;
            CHECK(size(c.normal - Vec3{0, 0, out}) < 1e-4F && std::abs(c.at.z - 0.01F * out) < 1e-5F);
            // The picture lies on it as it did, and both sides know where its right and its down are.
            CHECK(std::abs(c.texture[0] - c.at.x) < 1e-4F && std::abs(c.texture[1] - (1 - c.at.y)) < 1e-4F);
            const Vec3 along{c.along[0], c.along[1], c.along[2]}, down = cross(c.normal, along) * c.along[3];
            CHECK(size(along - Vec3{1, 0, 0}) < 1e-4F && size(down - Vec3{0, -1, 0}) < 1e-4F);
        }
    }
}

// Rolled round a pipe it is one: the finer, the rounder, and light meets it as it would the true thing.
void test_rolled() {
    const Sheet flat = sheet(8);
    std::vector<Vec3> bent;
    for (const Vec3 p : flat.points) {
        bent.push_back({std::sin(p.x * 2), p.y, std::cos(p.x * 2)});
    }
    float before = 1;
    for (const int finer : {0, 1, 2}) {
        SoftLook look(flat.skin, flat.points, {.thick = 0.001F, .finer = finer, .texture = {}});
        look.follow(bent);
        // How round it is: how much the way to the axis differs between corners and the middles between them. And how far a corner's light is off.
        float least = 2, most = 0, light = 0;
        const Shape& shape = look.shape();
        for (std::size_t i = 0; i < shape.triangles.size() / 2; ++i) {
            const ShapeCorner &a = shape.corners[shape.triangles[i]], &b = shape.corners[shape.triangles[i - i % 3 + (i + 1) % 3]];
            const auto far = [](Vec3 v) { return std::hypot(v.x, v.z); };
            const float round = std::atan2(a.at.x, a.at.z);
            if (dot(a.normal, a.at) > 0.5F && round > 0.5F && round < 1.5F && std::abs(a.at.y - 0.5F) < 0.3F) {
                const Vec3 middle = (a.at + b.at) * 0.5F;
                least = std::min({least, far(a.at), far(middle)}), most = std::max({most, far(a.at), far(middle)});
                light = std::max(light, size(a.normal - unit(Vec3{a.at.x, 0, a.at.z})));
            }
        }
        const float worst = most - least;
        std::println("rolled, {} times finer: {:.2f} mm from round, its light is off by {:.4f} at most", finer, worst * 1000, light);
        CHECK(worst < before && light < 0.02F);
        before = worst;
    }
}

void test_solid() {
    // Eight corners of a cube: it becomes round and stays closed. A point inside belongs to no skin and changes nothing.
    const std::vector<Vec3> points{{0, 0, 0}, {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}};
    const std::vector<std::uint32_t> skin{1, 3, 2, 1, 4, 3, 5, 6, 7, 5, 7, 8, 1, 2, 6, 1, 6, 5, 4, 8, 7, 4, 7, 3, 1, 5, 8, 1, 8, 4, 2, 3, 7, 2, 7, 6};
    SoftLook look(skin, points, {.skin = 0.05F, .finer = 2, .texture = {}});
    CHECK(closed(look.shape()) && inside(look.shape()) > 2 && inside(look.shape()) < 8 && look.shape().triangles.size() == skin.size() * 16);
    for (const ShapeCorner& c : look.shape().corners) {
        CHECK(dot(c.normal, c.at) > 0 && std::abs(size(c.normal) - 1) < 1e-4F);
    }
    std::vector<Vec3> moved = points;
    for (Vec3& p : moved) {
        p = p + Vec3{3, 0, 0};
    }
    const Shape before = look.shape();
    look.follow(moved);
    for (std::size_t i = 0; i < before.corners.size(); ++i) {
        CHECK(size(look.shape().corners[i].at - before.corners[i].at - Vec3{3, 0, 0}) < 1e-5F);
    }
    // Crushed to nothing it still has numbers.
    look.follow(std::vector<Vec3>(points.size()));
    must_fit(look.shape());
    CHECK(throws<std::invalid_argument>([&] { SoftLook(std::vector<std::uint32_t>{0, 1, 9}, points, {.texture = {}}); }) && throws<std::invalid_argument>([&] { SoftLook({}, points, {.texture = {}}); }));
    CHECK(throws<std::invalid_argument>([&] { SoftLook(skin, points, {.texture = {{0, 0}}}); }));
}

}  // namespace

int main() {
    test_flat();
    test_rolled();
    test_solid();
    std::println("soft_look_test: all good");
}
