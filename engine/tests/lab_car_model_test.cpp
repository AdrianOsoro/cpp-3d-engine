// Which version of a car is seen, and which one throws its shadow. The simplest one's panels stand out of the finest one's by some millimetres here and
// there, and wherever they do the paint would lie in a shadow of its own.
#include <unistd.h>

#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <vector>

#include "engine/app/blind_stage.hpp"
#include "engine/tests/check.hpp"
#include "engine/tools/lab/car_model.hpp"

using namespace engine;

namespace {

constexpr int kFine = 12, kMiddle = 8, kFar = 4;  // steps round each edge of the box that stands for a car

class KnowsShapes final : public BlindPainter {  // by how many corners they have
public:
    ShapeHandle keep_shape(const Shape& shape) override { return ShapeHandle{static_cast<std::uint32_t>(shape.corners.size())}; }
};

ShapeModel box(int steps) {
    ShapeModel model;
    model.materials.resize(1);
    model.materials[0].name = "paint";
    model.parts.push_back({.shape = rounded_box({1, 1, 2}, 0.1F, steps), .material = 0});
    return model;
}
ShapeHandle of(int steps) { return ShapeHandle{static_cast<std::uint32_t>(box(steps).parts[0].shape.corners.size())}; }

std::filesystem::path made(const char* name, bool with_middle) {
    const auto folder = std::filesystem::temp_directory_path() / std::format("{}_{}", name, getpid());  // two builds may test at once
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "car.txt") << "box -1 0.25 -2.5 1 2 3.25\nwheel -0.75 0.375 -1.5 0.375 0.25\nwheel 0.75 0.375 -1.5 0.375 0.25\n"
                                         "wheel -0.75 0.375 1.5 0.375 0.25\nwheel 0.75 0.375 1.5 0.375 0.25\nmass 2300\n";
    for (const std::string part : {"body", "wheel_0", "wheel_1", "wheel_2", "wheel_3"}) {
        save_shape_model(folder / (part + ".shape"), box(kFine));
        save_shape_model(folder / (part + "_far.shape"), box(kFar));
        if (with_middle) {
            save_shape_model(folder / (part + "_middle.shape"), box(kMiddle));
        }
    }
    return folder;
}

struct Seen {
    ShapeHandle looks, shades;
};
Seen from(const std::filesystem::path& folder, double metres) {
    KnowsShapes painter;
    lab::CarModel car(painter, folder);
    const std::vector<Transform> hubs(4);
    std::vector<ShapeGroup> out;
    car.begin();
    car.add(Camera::looking({0, 1, metres}, {0, 1, 0}, 70, 160, 90), {}, hubs, 1);
    car.show(out);
    Seen seen;
    for (const ShapeGroup& group : out) {
        if (!group.only_shadow) {
            seen.looks = group.shape;
        }
        if (!group.no_shadow) {
            seen.shades = group.shape;
        }
    }
    return seen;
}

void test_with_all_three() {
    const auto folder = made("engine_lab_car_model_test_three", true);
    const Seen near = from(folder, 4), middle = from(folder, 20), far = from(folder, 60);
    CHECK(near.looks == of(kFine) && near.shades == of(kMiddle));
    CHECK(middle.looks == of(kMiddle) && middle.shades == of(kMiddle));
    CHECK(far.looks == of(kFar) && far.shades == of(kFar));
    std::filesystem::remove_all(folder);
}

void test_an_older_car() {  // that was made ready before there was one in the middle
    const auto folder = made("engine_lab_car_model_test_two", false);
    const Seen near = from(folder, 4), middle = from(folder, 20);
    CHECK(near.looks == of(kFine) && near.shades == of(kFar));
    CHECK(middle.looks == of(kFine) && middle.shades == of(kFar));
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    test_with_all_three();
    test_an_older_car();
}
