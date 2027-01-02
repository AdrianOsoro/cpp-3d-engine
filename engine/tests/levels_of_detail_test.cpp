// Simpler levels of a model: made, kept in its file, and chosen, so that nothing goes to and fro between two of them.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/render/cache_order.hpp"
#include "engine/render/levels_of_detail.hpp"
#include "engine/render/simpler.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/made_car.hpp"

using namespace engine;

namespace {

ShapeModel model_of(const made_car::Car& car) {
    ShapeModel out;
    for (const made_car::Part& part : car.parts) {
        out.materials.push_back({.name = "", .colour = {part.surface.red, part.surface.green, part.surface.blue}, .metal = part.surface.metal, .rough = part.surface.rough, .clear = part.surface.clear, .varnish = part.surface.varnish});
        out.parts.push_back({.shape = part.shape, .material = static_cast<std::uint32_t>(out.parts.size())});
    }
    return out;
}

// How much of a closed shape stays closed: glass that opens from one level to the next would change its tint.
void test_closed_levels(const ShapeModel& car, Jobs& jobs) {
    Shape walls = ball(48);
    const auto many = static_cast<std::uint32_t>(walls.corners.size());
    for (std::uint32_t i = 0; i < many; ++i) {
        ShapeCorner inner = walls.corners[i];
        inner.at = inner.at * 0.95F, inner.normal = inner.normal * -1;
        walls.corners.push_back(inner);
    }
    for (std::size_t i = 0, all = walls.triangles.size(); i < all; i += 3) {
        walls.triangles.insert(walls.triangles.end(), {many + walls.triangles[i], many + walls.triangles[i + 2], many + walls.triangles[i + 1]});
    }
    std::vector<std::pair<std::string, Shape>> shapes{{"a ball", ball(64)}, {"a round box", rounded_box({1, 0.5F, 2}, 0.2F, 12)}, {"a slab", rounded_box({1, 1, 0.01F}, 0.004F, 12)}, {"a ring", ring(1, 0.2F, 96, 32)}, {"a ball with two walls", walls}, {"a capsule", capsule(0.3F, 1, 48)}};
    for (std::size_t i = 0; i < car.parts.size(); ++i) {
        shapes.emplace_back("part " + std::to_string(i) + " of the car", car.parts[i].shape);
    }
    std::size_t levels = 0, open = 0;
    for (const auto& [name, shape] : shapes) {
        if (!is_closed(shape.corners, shape.triangles)) {
            std::println("{} is open", name);
            CHECK(name.ends_with("car"));
            continue;
        }
        Shape torn = shape;
        torn.triangles.resize(torn.triangles.size() - 3);
        CHECK(!is_closed(torn.corners, torn.triangles) || is_closed(shape.corners, std::span(shape.triangles).last(3)));
        const PartOfThing part{.shape = &shape, .shine = 1.5F, .keeps_order = true};
        const ShapeLevels made = levels_of({&part, 1}, &jobs)[0];
        std::size_t here = 0;
        for (const ShapeLevel& level : made.levels) {
            here += level.count > 0 && !is_closed(shape.corners, std::span(made.triangles).subspan(level.first, level.count)) ? 1U : 0U;
        }
        std::println("{}, closed: {} of its {} levels are open", name, here, made.levels.size());
        levels += made.levels.size(), open += here;
    }
    std::println("{} levels of closed shapes, {} of them open", levels, open);
    CHECK(levels > 20 && open == 0);
}

void test_shine() {
    const float paint = shine_of({.name = "", .rough = 0.5F, .varnish = 1}), chrome = shine_of({.name = "", .metal = 1, .rough = 0.1F}), tyre = shine_of({.name = "", .rough = 0.9F}), cloth = shine_of({.name = "", .rough = 1});
    std::println("shine: paint {:.2f}, chrome {:.2f}, tyre {:.2f}", paint, chrome, tyre);
    CHECK(paint > 1.3F && paint <= 1.5F && chrome > 1.2F && tyre < 0.02F && cloth == 0);
    CHECK(shine_of({.name = "", .rough = 1, .varnish = 1, .varnish_rough = 1}) == 0);
}

void test_made(const ShapeModel& model) {
    std::size_t before = 0;
    for (const ShapePart& part : model.parts) {
        before += part.shape.triangles.size();
        CHECK(part.levels.levels.size() == model.parts[0].levels.levels.size() && part.levels.middle == model.parts[0].levels.middle && part.levels.half == model.parts[0].levels.half);
        for (const ShapeCorner& corner : part.shape.corners) {
            const Vec3 way = corner.at - part.levels.middle;
            CHECK(std::abs(way.x) <= part.levels.half.x + 1e-5F && std::abs(way.y) <= part.levels.half.y + 1e-5F && std::abs(way.z) <= part.levels.half.z + 1e-5F);
        }
    }
    std::println("a car of {} triangles:", before / 3);
    const std::size_t many = model.parts[0].levels.levels.size();
    CHECK(many >= 5);
    for (std::size_t i = 0; i < many; ++i) {
        std::size_t count = 0;
        const ShapeLevel& first = model.parts[0].levels.levels[i];
        for (const ShapePart& part : model.parts) {
            const ShapeLevel& one = part.levels.levels[i];
            CHECK(one.error == first.error && one.seen == first.seen && one.seen >= one.error);
            count += one.count;
        }
        std::println("  {}, off by {:.2f} mm, and {:.2f} for the eye", count / 3, static_cast<double>(first.error) * 1000, static_cast<double>(first.seen) * 1000);
        CHECK(static_cast<double>(count) <= 0.75 * static_cast<double>(before));
        before = count;
    }
}

// Each shape has its own: paint keeps more of its triangles than the same as a tyre would.
void test_each_its_own() {
    const made_car::Car car = made_car::car(0.25F);
    const std::array<const Shape*, 2> both{&car.parts[0].shape, &car.parts[2].shape};
    const auto of_first = [&](std::array<float, 2> shines) { return simpler(both, {.triangles = 3000, .shines = shines}).shapes[0].shape.triangles.size(); };
    std::println("triangles of a body: {} if it shines and the tyres do not, {} the other way round", of_first({1.5F, 0}) / 3, of_first({0, 1.5F}) / 3);
    CHECK(of_first({1.5F, 0}) > of_first({0, 1.5F}));
    const SimplerThing alike = simpler(both, {.triangles = 3000, .shine = 0.7F}), listed = simpler(both, {.triangles = 3000, .shines = std::array{0.7F, 0.7F}});
    CHECK(alike.shapes[0].from == listed.shapes[0].from && alike.shapes[1].from == listed.shapes[1].from && alike.seen == listed.seen && alike.seen >= alike.error);
    for (const std::vector<float>& wrong : {std::vector<float>{1}, {1, 1, 1}, {1, -1}, {std::numeric_limits<float>::infinity(), 0}}) {
        CHECK(throws<std::invalid_argument>([&] { simpler(both, {.triangles = 3000, .shines = wrong}); }));
    }
}

void test_file(const ShapeModel& model) {
    const ShapeModel again = unpacked(packed(model));
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        CHECK(again.parts[i].levels == model.parts[i].levels);
    }
    const auto refused = [&](const std::function<void(ShapeLevels&)>& spoil) {
        ShapeModel wrong = model;
        spoil(wrong.parts[1].levels);
        return throws<std::invalid_argument>([&] { packed(wrong); });
    };
    CHECK(!refused([](ShapeLevels&) {}) && !refused([](ShapeLevels& one) { one = {}; }));
    CHECK(refused([](ShapeLevels& one) { one.triangles[4] = 1'000'000; }) && refused([](ShapeLevels& one) { one.triangles.pop_back(); }) && refused([](ShapeLevels& one) { one.levels[1].first += 3; }));
    CHECK(refused([](ShapeLevels& one) { one.levels[0].count -= 1; }) && refused([](ShapeLevels& one) { one.levels.pop_back(); }) && refused([](ShapeLevels& one) { one.levels[1].error = one.levels[0].error / 2; }));
    CHECK(refused([](ShapeLevels& one) { one.levels[0].seen = std::nanf(""); }) && refused([](ShapeLevels& one) { one.half.x = -1; }) && refused([](ShapeLevels& one) { one.middle.y = std::numeric_limits<float>::infinity(); }));
}

void test_choice() {
    const std::vector<ShapeLevel> levels{{.error = 0.001F, .seen = 0.002F}, {.error = 0.003F, .seen = 0.004F}, {.error = 0.01F, .seen = 0.01F}};
    CHECK(level_for(levels, 0) == 0 && level_for(levels, 0.0021F) == 0 && level_for(levels, 0.0026F) == 1 && level_for(levels, 0.0051F) == 2 && level_for(levels, 1) == 3);
    CHECK(level_for(levels, 0.0021F, 1) == 1 && level_for(levels, 0.0019F, 1) == 0 && level_for(levels, 0.0041F, 3) == 2 && level_for(levels, 0.0001F, 3) == 0);
    CHECK(level_for(levels, 0.0041F, 200) == 2 && level_for({}, 1, 2) == 0);  // it had another shape before, with more levels
    CHECK(level_for_shadow(levels, 0.0031F) == 2 && level_for_shadow(levels, 0.0009F) == 0 && level_for_shadow(levels, 0.01F) == 3);
    std::uint32_t level = 0;
    int changes = 0;
    for (int i = 0; i < 1000; ++i) {  // it stands where two levels meet, and the eye goes up and down a little
        const std::uint32_t next = level_for(levels, 0.005F * (1 + 0.08F * std::sin(static_cast<float>(i))), level);
        changes += next != level ? 1 : 0, level = next;
    }
    CHECK(changes <= 2);
}

// The order in which panes of glass lie is seen, so it stays in the levels too; all else goes in the order that suits the card.
void test_order_of_levels(const ShapeModel& model, Jobs& jobs) {
    std::vector<const Shape*> shapes;
    std::vector<float> shines;
    for (const ShapePart& part : model.parts) {
        shapes.push_back(&part.shape), shines.push_back(shine_of(model.materials[part.material]));
    }
    const SimplerThing first = simpler_levels(shapes, {.shines = shines}, &jobs).at(0);
    int panes = 0;
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        std::vector<std::uint32_t> as_made;
        std::ranges::transform(first.shapes[i].shape.triangles, std::back_inserter(as_made), [&](std::uint32_t corner) { return first.shapes[i].from[corner]; });
        const ShapeLevels& levels = model.parts[i].levels;
        const bool same = std::ranges::equal(std::span(levels.triangles).first(levels.levels[0].count), as_made), glass = model.materials[i].clear > 0;
        CHECK(same == glass);
        panes += glass ? 1 : 0;
    }
    CHECK(panes > 0);
}

// The same triangles in another order, each piece with its own; glass is not touched.
void test_order(const ShapeModel& model) {
    ShapeModel pieces = model;
    const Shape& body = model.parts[0].shape;
    Shape twice = body;  // the second half lies beside the first, and is a thing of its own
    for (ShapeCorner corner : body.corners) {
        corner.at.x += 5;
        twice.corners.push_back(corner);
    }
    const auto corners = static_cast<std::uint32_t>(body.corners.size()), triangles = static_cast<std::uint32_t>(body.triangles.size());
    std::ranges::transform(body.triangles, std::back_inserter(twice.triangles), [&](std::uint32_t corner) { return corner + corners; });
    pieces.parts[0] = {.shape = twice, .material = 0};
    pieces.meshes = {{.name = "a", .pieces = {{0, 0, corners, 0, triangles}}}, {.name = "b", .pieces = {{0, corners, corners, triangles, triangles}}}};
    ShapeModel after = pieces;
    order_triangles(after);
    const auto sorted = [](std::span<const std::uint32_t> all) {  // each begins with its least corner, turned as it was
        std::vector<std::array<std::uint32_t, 3>> out;
        for (std::size_t i = 0; i < all.size(); i += 3) {
            std::array<std::uint32_t, 3> one{all[i], all[i + 1], all[i + 2]};
            std::ranges::rotate(one, std::ranges::min_element(one));
            out.push_back(one);
        }
        std::ranges::sort(out);
        return out;
    };
    for (std::size_t i = 0; i < model.parts.size(); ++i) {
        const Shape &was = pieces.parts[i].shape, &is = after.parts[i].shape;
        const std::size_t half = i == 0 ? triangles : was.triangles.size();
        CHECK(sorted(std::span(is.triangles).first(half)) == sorted(std::span(was.triangles).first(half)) && sorted(std::span(is.triangles).subspan(half)) == sorted(std::span(was.triangles).subspan(half)));
        CHECK(misses_for_each(is.triangles) <= misses_for_each(was.triangles) + 0.01);
        CHECK((is.triangles == was.triangles) == (model.materials[i].clear > 0));
    }
    std::println("corners to work out for a triangle of a body: {:.2f}, and in order {:.2f}", misses_for_each(twice.triangles), misses_for_each(after.parts[0].shape.triangles));
    CHECK(misses_for_each(after.parts[0].shape.triangles) < 0.8 * misses_for_each(twice.triangles));
}

}  // namespace

int main() {
    Jobs jobs;
    ShapeModel model = model_of(made_car::car(0.5F));
    add_levels(model, jobs);
    test_shine();
    test_made(model);
    test_each_its_own();
    test_file(model);
    test_choice();
    test_order(model);
    test_order_of_levels(model, jobs);
    test_closed_levels(model, jobs);
    std::println("levels of detail: all good");
}
