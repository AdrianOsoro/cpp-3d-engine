// Simpler levels of a model: made, kept in its file, and chosen, so that nothing goes to and fro between two of them.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/jobs.hpp"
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
        CHECK(part.levels.levels.size() == model.parts[0].levels.levels.size() && part.levels.middle == model.parts[0].levels.middle && part.levels.radius == model.parts[0].levels.radius);
        for (const ShapeCorner& corner : part.shape.corners) {
            const Vec3 way = corner.at - part.levels.middle;
            CHECK(std::sqrt(dot(way, way)) <= part.levels.radius * 1.0001F);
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
    CHECK(refused([](ShapeLevels& one) { one.levels[0].seen = std::nanf(""); }) && refused([](ShapeLevels& one) { one.radius = -1; }) && refused([](ShapeLevels& one) { one.middle.y = std::numeric_limits<float>::infinity(); }));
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
    std::println("levels of detail: all good");
}
