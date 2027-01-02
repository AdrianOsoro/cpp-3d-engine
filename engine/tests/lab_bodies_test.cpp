// What the lab's Bodies hand to the painter: one cube for all boxes, each with its own size, colour and number.
#include "engine/tools/lab/bodies.hpp"

#include <array>
#include <print>
#include <vector>

#include "engine/app/blind_stage.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

class Listening final : public BlindPainter {
public:
    void place_shapes(std::span<const ShapeGroup> groups) override { groups_.assign(groups.begin(), groups.end()); }
    const ShapeGroup& boxes() const { return groups_.at(0); }

private:
    std::vector<ShapeGroup> groups_;
};

void test_boxes() {
    Listening painter;
    lab::Bodies bodies(painter);
    Picture picture;
    const rigid::Solid large{.half = {1, 2, 3}}, small{.half = {0.5F, 0.25F, 0.125F}};
    const Colour red{200, 30, 30}, blue{30, 30, 200};
    for (int again = 0; again < 2; ++again) {  // each picture begins anew, with the same shades
        bodies.begin();
        for (std::uint64_t who = 1; who <= 4; ++who) {
            bodies.draw(picture, large, {}, red, false, who);
        }
        bodies.draw(picture, small, {}, red, false, 5);
        bodies.draw(picture, large, {}, blue, false, 6);
        bodies.draw(picture, large, {}, blue, true, 7);
        bodies.end();
        const ShapeGroup& boxes = painter.boxes();
        CHECK(boxes.things.size() == 7 && boxes.who.size() == 7 && boxes.who[4] == 5);
        CHECK(boxes.things[0].at == sized(Placement{}, large.half) && boxes.things[4].at == sized(Placement{}, small.half));
        const auto light = [&](std::size_t i) { return boxes.things[i].surface.red; };
        CHECK(light(0) > light(2) && light(2) > light(1) && light(3) == light(0));  // three shades in turn
        CHECK(light(4) == light(0));                                                // and each size begins with the first
        const Surface &awake = boxes.things[5].surface, &asleep = boxes.things[6].surface;
        CHECK(awake.blue > awake.red && asleep.blue < awake.blue * 0.5F && asleep.blue > 0);
    }
}

void test_numbers() {
    std::vector<std::uint64_t> spare;
    const auto differ = [&](std::vector<std::uint64_t> who) { return lab::all_differ(who, spare); };
    CHECK(differ({}) && differ({1, 2, 9}) && differ({0, 0, 1, 2}) && differ({5, 0, 3, 0, 4}) && differ({9, 2, 5}));
    CHECK(!differ({1, 1}) && !differ({1, 2, 1}) && !differ({7, 0, 7}) && !differ({3, 9, 5, 9}));
}

}  // namespace

int main() {
    test_boxes();
    test_numbers();
    std::println("the lab's bodies: all good");
}
