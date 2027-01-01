// Clusters: every triangle in just one, none too large, all corners in the ball, and none told to be turned away of which a triangle could be seen.
#include "engine/render/clusters.hpp"

#include <print>
#include <stdexcept>

#include "engine/base/timing.hpp"
#include "engine/render/cache_order.hpp"
#include "engine/render/exact.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/shape_checks.hpp"

using namespace engine;

namespace {

using Three = std::array<std::uint32_t, 3>;
Three turned(Three one) {
    std::ranges::rotate(one, std::ranges::min_element(one));
    return one;
}

// How many of its triangles were left out as turned away, for eyes all round.
double must_be_whole(const Shape& shape, const Clusters& made) {
    std::vector<Three> old, all;
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        old.push_back(turned({shape.triangles[i], shape.triangles[i + 1], shape.triangles[i + 2]}));
    }
    std::uint32_t corner = 0, triangle = 0;
    float size = 0;
    std::ranges::for_each(shape.corners, [&](const ShapeCorner& one) { size = std::max({size, std::abs(one.at.x), std::abs(one.at.y), std::abs(one.at.z)}); });
    Dice dice;
    std::size_t left_out = 0;
    constexpr int kEyes = 12;
    for (const Cluster& one : made.clusters) {
        CHECK(one.first_corner == corner && one.first_triangle == triangle);
        CHECK(one.corners <= kClusterCorners && one.triangles <= kClusterTriangles && one.triangles > 0);
        corner += one.corners, triangle += one.triangles;
        CHECK(corner <= made.corners.size() && triangle <= made.triangles.size());
        for (std::uint32_t i = one.first_corner; i < corner; ++i) {
            CHECK(length(exact(shape.corners[made.corners[i]].at) - exact(one.middle)) <= static_cast<double>(one.radius));
        }
        for (std::uint32_t i = one.first_triangle; i < triangle; ++i) {
            Three own{};
            for (std::size_t k = 0; k < 3; ++k) {
                CHECK(made.triangles[i][k] < one.corners);
                own[k] = made.corners[one.first_corner + made.triangles[i][k]];
            }
            all.push_back(turned(own));
        }
        for (int eye = 0; eye < kEyes; ++eye) {
            const auto way = [&] { return (static_cast<float>(dice.next(2001)) / 1000 - 1) * (eye % 2 == 0 ? std::min(size, 1e37F) * 3 : one.radius); };
            const Vec3 from = (eye % 2 == 0 ? Vec3{} : one.middle) + Vec3{way(), way(), way()};
            if (!std::isfinite(length(from)) || !is_turned_away(one, from)) {
                continue;
            }
            left_out += one.triangles;
            for (std::uint32_t i = one.first_triangle; i < triangle; ++i) {
                const Exact3 a = exact(shape.corners[all[i][0]].at), b = exact(shape.corners[all[i][1]].at), c = exact(shape.corners[all[i][2]].at);
                CHECK(dot(cross(b - a, c - a), a - exact(from)) >= 0);
            }
        }
    }
    CHECK(corner == made.corners.size() && triangle == made.triangles.size());
    std::ranges::sort(old), std::ranges::sort(all);
    CHECK(old == all);
    return old.empty() ? 0 : static_cast<double>(left_out) / static_cast<double>(old.size() * kEyes);
}

// All triangles at one corner: whoever goes through the whole list of it for every cluster is at it for ever.
void a_fan_of_a_million() {
    constexpr std::uint32_t kBlades = kWatched ? 100'000 : 1'000'000;
    Shape fan{.corners = {corner_at({0, 0, 0})}, .triangles = {}};
    for (std::uint32_t i = 0; i <= kBlades; ++i) {
        const float t = static_cast<float>(i) / kBlades * 8 - 4;
        fan.corners.push_back(corner_at({(1 - t * t) / (1 + t * t), 2 * t / (1 + t * t), 0}));
        if (i > 0) {
            fan.triangles.insert(fan.triangles.end(), {0, i, i + 1});
        }
    }
    std::uint64_t looks = 0;
    const Clusters made = clusters_of(fan, &looks);
    std::println("a fan of {}: {} clusters, {} looks", kBlades, made.clusters.size(), looks);
    CHECK(made.triangles.size() == kBlades && looks < 20 * std::uint64_t{kBlades});
}

}  // namespace

int main() {
    a_fan_of_a_million();
    for (const auto& [name, shape] : strange_shapes()) {
        const Stopwatch watch;
        const Clusters made = clusters_of(shape);
        must_be_whole(shape, made);
        std::println("{}: {} clusters, {:.0f} ms", name, made.clusters.size(), watch.milliseconds());
    }
    for (const auto& [name, shape] : {std::pair("a ball", ball(128)), std::pair("hills", hills(128)), std::pair("a cube", cube(24))}) {
        const Shape ordered = in_cache_order(shape).shape;
        const Clusters made = clusters_of(ordered);
        const double left_out = must_be_whole(ordered, made);
        const double filled = static_cast<double>(made.triangles.size()) / static_cast<double>(made.clusters.size());
        std::println("{}: {} triangles in {} clusters of {:.0f}, {:.0f} % of the triangles left out as turned away", name, made.triangles.size(), made.clusters.size(), filled, left_out * 100);
        CHECK(filled > 75);
    }
    CHECK(must_be_whole(ball(128), clusters_of(ball(128))) > 0.25);  // from outside one sees less than half of a ball
    Shape wrong = square(2);
    wrong.triangles[1] = 1000;
    CHECK(throws<std::invalid_argument>([&] { clusters_of(wrong); }));
    const Shape large = hills(kWatched ? 100 : 708);
    const Stopwatch watch;
    const Clusters made = clusters_of(large);
    std::println("{} triangles in {} clusters, {:.0f} ms", made.triangles.size(), made.clusters.size(), watch.milliseconds());
}
