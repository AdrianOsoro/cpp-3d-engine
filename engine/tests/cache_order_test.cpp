// The order of triangles and corners for the card: the same triangles, and fewer corners worked out twice.
#include "engine/render/cache_order.hpp"

#include <print>
#include <stdexcept>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/shape_checks.hpp"

using namespace engine;

namespace {

using Three = std::array<std::uint32_t, 3>;
std::vector<Three> sorted(const std::vector<std::uint32_t>& triangles, const std::vector<std::uint32_t>* from) {
    std::vector<Three> out;
    for (std::size_t i = 0; i < triangles.size(); i += 3) {
        Three one{triangles[i], triangles[i + 1], triangles[i + 2]};
        if (from != nullptr) {
            std::ranges::for_each(one, [&](std::uint32_t& corner) { corner = (*from)[corner]; });
        }
        std::ranges::rotate(one, std::ranges::min_element(one));
        out.push_back(one);
    }
    std::ranges::sort(out);
    return out;
}

double slow_misses(const std::vector<std::uint32_t>& triangles, std::size_t keeps) {  // a row of corners, as one would write it down
    std::vector<std::uint32_t> row;
    std::size_t misses = 0;
    for (const std::uint32_t one : triangles) {
        if (!std::ranges::contains(row, one)) {
            row.push_back(one), ++misses;
            if (row.size() > keeps) {
                row.erase(row.begin());
            }
        }
    }
    return triangles.empty() ? 0 : static_cast<double>(misses) / static_cast<double>(triangles.size() / 3);
}

Shape shuffled(Shape shape) {
    Dice dice;
    for (std::size_t i = shape.triangles.size() / 3; i > 1; --i) {
        const std::size_t other = dice.next(static_cast<std::uint32_t>(i));
        for (std::size_t k = 0; k < 3; ++k) {
            std::swap(shape.triangles[3 * (i - 1) + k], shape.triangles[3 * other + k]);
        }
    }
    return shape;
}

}  // namespace

int main() {
    std::vector<std::pair<std::string, Shape>> shapes = strange_shapes();
    shapes.emplace_back("a net, shuffled", shuffled(hills(60)));
    shapes.emplace_back("a ball", ball(64));
    for (const auto& [name, shape] : shapes) {
        const OrderedShape made = in_cache_order(shape);
        must_fit(made.shape);
        CHECK(sorted(made.shape.triangles, &made.from) == sorted(shape.triangles, nullptr));
        CHECK(made.shape.skin.empty() == (shape.skin.empty() || made.from.empty()));
        CHECK(made.shape.extra.empty() == (shape.extra.empty() || made.from.empty()));
        for (std::size_t i = 0; i < made.from.size(); ++i) {
            CHECK((shape.skin.empty() || made.shape.skin[i] == shape.skin[made.from[i]]) && (shape.extra.empty() || made.shape.extra[i] == shape.extra[made.from[i]]));
        }
        std::uint32_t next = 0;
        for (const std::uint32_t one : made.shape.triangles) {  // corners lie in the order of their first use
            CHECK(one <= next);
            next = std::max(next, one + 1);
        }
        CHECK(next == made.from.size());
        const double before = misses_for_each(shape.triangles), after = misses_for_each(made.shape.triangles);
        CHECK(std::abs(before - slow_misses(shape.triangles, kCardKeeps)) < 1e-12 && std::abs(after - slow_misses(made.shape.triangles, kCardKeeps)) < 1e-12);
        std::println("{}: {:.3f} -> {:.3f} corners for each triangle", name, before, after);
    }
    CHECK(misses_for_each(shapes[shapes.size() - 2].second.triangles) > 2.5 && misses_for_each(in_cache_order(shapes[shapes.size() - 2].second).shape.triangles) < 0.75);
    CHECK(misses_for_each(in_cache_order(ball(64)).shape.triangles) < 0.75);
    Shape wrong = square(2);
    wrong.triangles.pop_back();
    CHECK(throws<std::invalid_argument>([&] { in_cache_order(wrong); }));
    const Shape large = shuffled(hills(kWatched ? 100 : 708));
    const Stopwatch watch;
    const OrderedShape made = in_cache_order(large);
    std::println("{} triangles in {:.0f} ms: {:.3f}", large.triangles.size() / 3, watch.milliseconds(), misses_for_each(made.shape.triangles));
}
