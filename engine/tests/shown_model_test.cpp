// One model in many places, each in a colour of its own.
#include "engine/view/shown_model.hpp"

#include <array>
#include <optional>
#include <vector>

#include "engine/app/blind_stage.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

ShapeModel car() {  // of two boxes, its paint and its tyres
    ShapeModel model;
    model.materials.resize(2);
    model.materials[0].name = "paint", model.materials[0].colour = {0.8F, 0.8F, 0.8F};
    model.materials[1].name = "tyre", model.materials[1].colour = {0.1F, 0.1F, 0.1F};
    model.parts.push_back({.shape = rounded_box({1, 1, 2}, 0.1F, 8), .material = 0});
    model.parts.push_back({.shape = rounded_box({0.2F, 0.2F, 0.2F}, 0.1F, 8), .material = 1});
    return model;
}

void test_each_wears_its_own() {
    BlindPainter painter;
    ShownModel shown(painter, car());
    const std::array<Placement, 3> places{};
    const std::array<std::optional<Surface>, 3> wear{std::nullopt, Surface{.red = 0.5F, .varnish = 1}, std::nullopt};
    std::vector<ShapeGroup> out;
    shown.show(places, out);
    shown.dress("paint", wear);
    CHECK(out.size() == 2 && out[0].things.size() == 3);
    CHECK(out[0].things[0].surface.red == 0.8F && out[0].things[1].surface.red == 0.5F && out[0].things[2].surface.red == 0.8F);
    CHECK(out[0].things[1].surface.varnish == 1);
    for (const ShapeThing& tyre : out[1].things) {
        CHECK(tyre.surface.red == 0.1F);
    }
    shown.dress("no such thing", wear);
    shown.dress("paint", std::span(wear).first(1));  // for fewer than there are places: the others stay as they are
    CHECK(out[0].things[1].surface.red == 0.5F);
    out.clear();
    shown.show(places, out);  // and it does not last
    CHECK(out[0].things[1].surface.red == 0.8F);
}

}  // namespace

int main() { test_each_wears_its_own(); }
