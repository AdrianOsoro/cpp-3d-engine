// Pictures of bumps, roughness and metal as glTF has them, and what becomes of them; and which way a picture lies on triangles that do not say it.
#include "engine/tools/convert/bumps.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;
using namespace convert;

namespace {

// As a modelling program would write the picture of bumps for these heights: where the surface looks, to the right, up and outwards.
void test_bumps() {
    constexpr int kEdge = 32;
    const auto high = [](int x, int y) { return 0.05F * std::sin(2 * std::numbers::pi_v<float> * static_cast<float>(x) / kEdge) + 0.03F * std::cos(2 * std::numbers::pi_v<float> * static_cast<float>(2 * y) / kEdge); };
    std::vector<float> heights;
    Image bumps{kEdge, kEdge, {}};
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            heights.push_back(high(x, y));
            const float right = (high(x + 1, y) - high(x - 1, y)) * kEdge / 2, down = (high(x, y + 1) - high(x, y - 1)) * kEdge / 2;
            const Vec3 looks = unit({-right, down, 1});  // up is where the picture's rows get fewer
            for (const float n : {looks.x, looks.y, looks.z}) {
                bumps.rgba.push_back(static_cast<std::uint8_t>(std::lround((n + 1) / 2 * 255)));
            }
            bumps.rgba.push_back(255);
        }
    }
    const Relief ours = make_relief(kEdge, kEdge, heights, {}, 1), theirs = relief_of(&bumps, 1, nullptr);
    int most = 0;
    for (std::size_t i = 0; i < ours.points.size(); ++i) {
        most = std::max(most, std::abs(ours.points[i] - theirs.points[i]));
    }
    std::println("a relief by way of a picture of bumps: {} of 127 off at most", most);
    CHECK(theirs.width == kEdge && theirs.points.size() == ours.points.size() && most <= 2);
    // Half as strong is half as steep; what is level stays exactly level.
    const Relief half = relief_of(&bumps, 0.5F, nullptr);
    for (std::size_t i = 0; i < half.points.size(); i += 4) {
        CHECK(std::abs((half.points[i] - 128) * 2 - (theirs.points[i] - 128)) <= 2);
    }
    const Image level{1, 1, {128, 128, 255, 255}}, wrong{1, 1, {128, 128, 0, 255}};
    CHECK(relief_of(&level, 1, nullptr).points == (std::vector<std::uint8_t>{128, 128, 0, 255}));
    CHECK(relief_of(&wrong, 1, nullptr).points.size() == 4);  // it looks into the surface: no crash, whatever it shows
}

void test_rough_and_metal() {
    const Image level{4, 4, [] {
                          std::vector<std::uint8_t> out;
                          for (int i = 0; i < 16; ++i) {
                              out.insert(out.end(), {128, 128, 255, 255});
                          }
                          return out;
                      }()};
    const Image rough{2, 1, {9, 0, 255, 255, 9, 200, 0, 255}};  // green: how rough, blue: metal
    const Relief alone = relief_of(nullptr, 1, &rough);
    CHECK(alone.width == 2 && alone.height == 1 && alone.points == (std::vector<std::uint8_t>{128, 128, 0, 0, 128, 128, 0, 200}));
    // Of two sizes: as large as the larger, and the smaller one lies in the same place on it.
    const Relief both = relief_of(&level, 1, &rough);
    CHECK(both.width == 4 && both.height == 4 && both.points[3] == 50 && both.points[7] == 50 && both.points[11] == 150 && both.points[15] == 150);
    const Metal metal = metal_of(rough);
    CHECK(std::abs(metal.mean - 0.5F) < 1e-5F && metal.mixed && !metal_of(level).mixed && metal_of(level).mean == 1);
}

void test_directions() {
    // A square that looks to +z; its picture turned by a quarter, and once more seen from behind.
    const auto square = [](std::array<std::array<float, 2>, 4> places) {
        std::vector<ShapeCorner> out;
        constexpr std::array<Vec3, 4> kAt{{{0, 0, 0}, {2, 0, 0}, {2, 1, 0}, {0, 1, 0}}};
        for (std::size_t i = 0; i < 4; ++i) {
            out.push_back({.at = kAt[i], .normal = {0, 0, 1}, .texture = places[i], .along = {0, 0, 0, 0}});
        }
        return out;
    };
    const std::array<std::uint32_t, 6> triangles{0, 1, 2, 0, 2, 3};
    const auto along = [&](std::vector<ShapeCorner> corners) {
        lay_pictures(corners, triangles);
        for (const ShapeCorner& corner : corners) {
            CHECK(corner.along == corners[0].along);
        }
        return corners[0].along;
    };
    using Four = std::array<float, 4>;
    CHECK((along(square({{{0, 1}, {1, 1}, {1, 0}, {0, 0}}})) == Four{1, 0, 0, -1}));  // upright: down is -y, and cross(z, x) is +y
    CHECK((along(square({{{0, 0}, {0, 1}, {1, 1}, {1, 0}}})) == Four{0, 1, 0, -1}));
    CHECK((along(square({{{1, 1}, {0, 1}, {0, 0}, {1, 0}}})) == Four{-1, 0, 0, 1}));  // mirrored
    CHECK((along(square({{{0, 0}, {0, 0}, {0, 0}, {0, 0}}})) == Four{0, 0, 0, 0}));   // nothing to tell it by
}

}  // namespace

int main() {
    test_bumps();
    test_rough_and_metal();
    test_directions();
}
