#include "life/street_models.hpp"

#include <cmath>
#include <string>
#include <utility>

namespace {

class Build {
public:
    explicit Build(std::string_view name) { model_.name = name; }
    // From one corner to the other; x to the left, z ahead.
    Build& box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1) {
        model_.parts.push_back({std::string(block), f(x0), f(y0), f(z0), f(x1 - x0), f(y1 - y0), f(z1 - z0)});
        return *this;
    }
    // A square bar between two places.
    Build& bar(std::string_view block, const Spot& a, const Spot& b, double thick) {
        const double x = b.x - a.x, y = b.y - a.y, z = b.z - a.z, length = std::hypot(x, y, z);
        const double turned = std::atan2(x, z) / 2, tipped = -std::asin(y / length) / 2;
        const double sy = std::sin(turned), cy = std::cos(turned), sx = std::sin(tipped), cx = std::cos(tipped);
        model_.parts.push_back({std::string(block), f(a.x), f(a.y), f(a.z), f(thick), f(thick), f(length), f(cy * sx), f(sy * cx), f(-sy * sx), f(cy * cx)});
        return *this;
    }
    Model done(double seat = 0) {
        for (ModelPart& part : model_.parts) {
            part.y -= f(seat);
        }
        return std::move(model_);
    }

private:
    static float f(double v) { return static_cast<float>(v); }
    Model model_;
};

// Open towards +z, with a counter outside and a flap above it.
Model van(std::string_view name, std::string_view paint, std::string_view trim, std::string_view goods, std::string_view more) {
    Build b(name);
    b.box("gray_concrete", -2.1, 2.1, 0.32, 0.45, -1, 1);
    b.box(paint, -2.2, 2.2, 0.4, 1.12, 0.97, 1.05).box(paint, -2.2, 2.2, 0.4, 2.3, -1.05, -0.97);
    b.box(paint, 2.12, 2.2, 0.4, 2.3, -0.97, 0.97).box(paint, -2.2, -2.12, 0.4, 2.3, -0.97, 0.97);
    b.box(paint, 1.4, 2.2, 1.12, 2.3, 0.97, 1.05).box(paint, -2.2, -1.4, 1.12, 2.3, 0.97, 1.05);
    b.box(trim, -2.24, 2.24, 2.3, 2.42, -1.09, 1.09);
    b.box("smooth_quartz", -1.4, 1.4, 1.1, 1.17, 0.95, 1.38);
    b.bar(trim, {-1.4, 2.28, 1.05}, {-1.4, 2.5, 1.85}, 0.05).box(trim, -1.4, 1.4, 2.36, 2.42, 1.05, 1.85);
    b.box(trim, -2.21, 2.21, 0.72, 0.82, 1.04, 1.07);
    for (const double x : {-1.45, 1.0}) {
        b.box("coal_block", x, x + 0.45, 0, 0.45, 0.8, 1.02).box("coal_block", x, x + 0.45, 0, 0.45, -1.02, -0.8);
    }
    b.box(goods, 0.55, 1.15, 1.17, 1.52, 0.98, 1.24).box(more, -1.2, -0.75, 1.17, 1.4, 1, 1.28);
    b.box("sea_lantern", -0.5, 0.5, 2.24, 2.3, 0.1, 0.4);
    return b.done();
}

Model stall(std::string_view name, std::string_view cloth, std::array<std::string_view, 4> goods) {
    Build b(name);
    b.box("spruce_planks", -1.3, 1.3, 0.05, 0.86, 0.12, 0.8).box("oak_planks", -1.38, 1.38, 0.86, 0.93, 0.05, 0.88);
    for (const double x : {-1.35, 1.29}) {
        b.box("oak_planks", x, x + 0.06, 0, 2.2, 0.82, 0.88).box("oak_planks", x, x + 0.06, 0, 2.5, -0.9, -0.84);
    }
    for (int i = 0; i < 6; ++i) {
        const double x = -1.4 + i * 2.8 / 6;
        b.box(i % 2 == 0 ? cloth : "white_wool", x, x + 2.8 / 6, 2.2, 2.27, -0.92, 1.0).box(i % 2 == 0 ? cloth : "white_wool", x, x + 2.8 / 6, 1.98, 2.2, 0.96, 1.0);
    }
    for (int i = 0; i < 4; ++i) {
        const double x = -1.25 + i * 0.64;
        b.box("birch_planks", x, x + 0.56, 0.93, 1.02, 0.15, 0.78).box(goods[static_cast<std::size_t>(i)], x + 0.04, x + 0.52, 1.02, 1.1 + 0.05 * (i % 2), 0.2, 0.73);
    }
    return b.done();
}

}  // namespace

std::vector<Model> street_models() {
    std::vector<Model> out;
    out.push_back(van("coffee van", "white_concrete", "brown_concrete", "iron_block", "brown_terracotta"));
    out.push_back(stall("fruit stall", "green_wool", {"red_concrete", "orange_concrete", "lime_concrete", "yellow_concrete"}));
    out.push_back(van("dumpling van", "red_concrete", "yellow_concrete", "birch_planks", "white_concrete"));
    out.push_back(stall("flower stall", "pink_wool", {"pink_wool", "yellow_wool", "white_wool", "purple_wool"}));
    out.push_back(stall("sausage stall", "red_wool", {"brown_terracotta", "coal_block", "hay_block", "red_terracotta"}));
    out.push_back(van("ice cream van", "light_blue_concrete", "pink_concrete", "white_wool", "pink_wool"));

    // Nothing of it is seen: it only holds whoever sits on a chair or bench that was built.
    out.push_back(Build("seat").box("oak_planks", -0.01, 0.01, -0.12, -0.1, -0.01, 0.01).done());
    for (const auto& [name, block] : {std::pair{"chair", "spruce_planks"}, {"light chair", "light_gray_concrete"}}) {
        Build chair(name);
        chair.box(block, -0.22, 0.22, 0.41, kChairSeat, -0.22, 0.22).box(block, -0.22, 0.22, 0.62, 0.9, -0.26, -0.22);
        for (const double x : {-0.21, 0.17}) {
            chair.box("gray_concrete", x, x + 0.04, 0, 0.41, 0.17, 0.21).box("gray_concrete", x, x + 0.04, 0, 0.9, -0.25, -0.21);
        }
        out.push_back(chair.done(kChairSeat));
    }
    const auto table = [](std::string_view name) {
        Build b(name);
        b.box("smooth_quartz", -0.36, 0.36, 0.72, 0.76, -0.36, 0.36).box("gray_concrete", -0.03, 0.03, 0.03, 0.72, -0.03, 0.03).box("gray_concrete", -0.2, 0.2, 0, 0.03, -0.2, 0.2);
        b.box("white_concrete", -0.06, 0.03, 0.76, 0.85, 0.17, 0.26).box("white_concrete", 0.05, 0.14, 0.76, 0.85, -0.27, -0.18);
        return b;
    };
    out.push_back(table("table").done());
    for (const auto& [name, cloth] : {std::pair{"red parasol table", "red_wool"}, {"green parasol table", "green_wool"}, {"white parasol table", "white_wool"}}) {
        out.push_back(table(name).box("spruce_planks", -0.025, 0.025, 0.76, 2.55, -0.025, 0.025).box(cloth, -0.95, 0.95, 2.2, 2.28, -0.95, 0.95).box(cloth, -0.6, 0.6, 2.28, 2.38, -0.6, 0.6).done());
    }
    out.push_back(Build("music things")
                      .box("black_concrete", 0.5, 0.88, 0, 0.42, -0.35, -0.05).box("gray_wool", 0.53, 0.85, 0.04, 0.38, -0.05, -0.03)
                      .box("gray_concrete", -0.02, 0.02, 0, 1.42, 0.42, 0.46).box("black_concrete", -0.04, 0.04, 1.4, 1.5, 0.34, 0.46).box("gray_concrete", -0.16, 0.16, 0, 0.02, 0.3, 0.58)
                      .box("black_concrete", -0.88, -0.42, 0, 0.1, 0.05, 0.6).box("red_wool", -0.85, -0.45, 0.1, 0.11, 0.08, 0.57).box("gold_block", -0.7, -0.64, 0.11, 0.13, 0.2, 0.26).box("gold_block", -0.6, -0.55, 0.11, 0.13, 0.38, 0.43)
                      .done());
    out.push_back(Build("lead").bar("red_concrete", {-0.36, 0.78, 0.12}, {0, 0.62, kDogAhead - 0.05}, 0.025).done());
    out.push_back(Build("gull").box("white_concrete", -0.09, 0.09, 0.12, 0.27, -0.16, 0.14).box("light_gray_concrete", -0.11, 0.11, 0.2, 0.28, -0.24, 0.06).box("white_concrete", -0.055, 0.055, 0.25, 0.38, 0.1, 0.21).box("orange_concrete", -0.02, 0.02, 0.29, 0.32, 0.21, 0.28).box("orange_concrete", -0.05, 0.05, 0, 0.12, -0.01, 0.01).done());
    out.push_back(Build("magpie").box("black_concrete", -0.08, 0.08, 0.12, 0.25, -0.14, 0.12).box("white_concrete", -0.085, 0.085, 0.22, 0.27, -0.12, 0.06).box("black_concrete", -0.04, 0.04, 0.16, 0.21, -0.3, -0.12).box("black_concrete", -0.05, 0.05, 0.24, 0.35, 0.08, 0.18).box("light_gray_concrete", -0.015, 0.015, 0.28, 0.31, 0.18, 0.27).box("black_concrete", -0.04, 0.04, 0, 0.12, -0.01, 0.01).done());
    out.push_back(Build("possum").box("light_gray_wool", -0.11, 0.11, 0.06, 0.27, -0.24, 0.16).box("light_gray_wool", -0.08, 0.08, 0.14, 0.29, 0.14, 0.32).box("pink_concrete", -0.02, 0.02, 0.18, 0.21, 0.32, 0.34).box("gray_wool", -0.1, -0.04, 0.29, 0.38, 0.17, 0.2).box("gray_wool", 0.04, 0.1, 0.29, 0.38, 0.17, 0.2).box("gray_wool", -0.04, 0.04, 0.05, 0.13, -0.56, -0.22).box("gray_wool", -0.1, 0.1, 0, 0.06, -0.18, 0.12).done());
    out.push_back(Build("blue light").box("sea_lantern", -0.18, 0.18, -0.02, 0.16, -0.16, 0.16).box("light_blue_stained_glass", -0.24, 0.24, -0.05, 0.2, -0.2, 0.2).done());
    return out;
}

namespace {

void wheels(Build& b, double half, std::initializer_list<double> axles, double size) {
    for (const double z : axles) {
        b.box("coal_block", half - 0.3, half + 0.01, 0, size, z - size / 2, z + size / 2).box("coal_block", -half - 0.01, -half + 0.3, 0, size, z - size / 2, z + size / 2);
    }
}
void lamps(Build& b, double half, double y, double front, double rear) {
    for (const double x : {-half + 0.12, half - 0.42}) {
        b.box("sea_lantern", x, x + 0.3, y, y + 0.16, front, front + 0.02).box("redstone_block", x, x + 0.3, y, y + 0.16, rear - 0.02, rear);
    }
}

}  // namespace

// The driver in front, the press behind, and an arm for the bins on the kerb side, which is the left.
Model rubbish_truck() {
    Build b("rubbish truck");
    b.box("gray_concrete", -1.1, 1.1, 0.45, 0.7, -3.45, 3.45);
    b.box("white_concrete", -1.2, 1.2, 0.6, 1.5, 1.9, 3.48).box("gray_stained_glass", -1.16, 1.16, 1.5, 2.35, 1.95, 3.42).box("white_concrete", -1.2, 1.2, 2.35, 2.5, 1.9, 3.48);
    b.box("green_concrete", -1.22, 1.22, 0.7, 2.9, -2.6, 1.8).box("green_terracotta", -1.24, 1.24, 1.7, 1.85, -2.6, 1.8).box("green_terracotta", -1.15, 1.15, 0.6, 2.6, -3.48, -2.6);
    b.box("yellow_concrete", 1.2, 1.25, 0.8, 1.6, 1.2, 1.5).box("gray_concrete", -0.5, 0.5, 2.9, 3.05, -1.5, 0.5);
    b.box("orange_stained_glass", -0.15, 0.15, 2.5, 2.7, 2.4, 2.7);
    wheels(b, 1.2, {2.6, -1.2, -2.3}, 0.95);
    lamps(b, 1.2, 0.75, 3.48, -3.48);
    return b.done();
}

Model parcel_van() {
    Build b("parcel van");
    b.box("red_concrete", -1.05, 1.05, 0.4, 2.3, -2.6, 1.2).box("red_concrete", -1.05, 1.05, 0.4, 1.2, 1.2, 2.58);
    b.box("gray_stained_glass", -0.99, 0.99, 1.2, 2.05, 1.2, 1.95).box("red_concrete", -1.02, 1.02, 2.05, 2.15, 1.2, 1.8);
    b.box("white_concrete", -1.07, 1.07, 1.05, 1.3, -2.61, 1.1).box("light_gray_concrete", -0.02, 0.02, 0.6, 2.2, -2.63, -2.6);
    wheels(b, 1.05, {1.75, -1.65}, 0.74);
    lamps(b, 1.05, 0.72, 2.58, -2.6);
    return b.done();
}

// Brushes under it on both sides, and a tank.
Model street_sweeper() {
    Build b("street sweeper");
    b.box("orange_concrete", -1, 1, 0.55, 1.1, -2.25, 2.25).box("gray_stained_glass", -0.95, 0.95, 1.1, 2.15, 0.9, 2.2).box("orange_concrete", -0.98, 0.98, 2.15, 2.3, 0.85, 2.22);
    b.box("white_concrete", -0.98, 0.98, 1.1, 2.2, -2.25, 0.75).box("orange_stained_glass", -0.12, 0.12, 2.3, 2.5, 1.4, 1.65);
    b.box("yellow_wool", 0.55, 1.03, 0.02, 0.3, 0.1, 0.7).box("yellow_wool", -1.03, -0.55, 0.02, 0.3, 0.1, 0.7).box("yellow_wool", -0.6, 0.6, 0.02, 0.35, -0.6, -0.2);
    wheels(b, 0.98, {1.4, -1.4}, 0.7);
    lamps(b, 1, 0.7, 2.25, -2.25);
    return b.done();
}
