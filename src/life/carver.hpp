// Carves figures out of a few dozen stretched blocks: people as tall as life or taller, with clothes, hands and faces.
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "life/orders.hpp"

namespace carving {

struct V3 {
    double x = 0, y = 0, z = 0;
    friend V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
};

// Everything is given in the measures of a person of 1.8 who looks to +z with the left hand at +x; `scale`, `turn`
// (degrees, to their left) and `at` then put it into the model.
class Carver {
public:
    Carver(std::vector<ModelPart>& parts, V3 at, double scale, double turn = 0) : parts_(parts), at_(at), scale_(scale), turn_(turn) {}
    // A bar from a to b, `width` across and `depth` thick; the thick side looks to `front`.
    void limb(std::string_view block, V3 a, V3 b, double width, double depth, V3 front = {0, 0, 1}) const;
    // Upright, but turned by so many degrees.
    void box(std::string_view block, V3 middle, V3 size, double turn = 0) const;

private:
    V3 turned(V3 v) const;
    std::vector<ModelPart>& parts_;
    V3 at_;
    double scale_, turn_;
};

// Three shades of one metal make folds and faces readable.
struct Metal {
    std::string_view dark, plain, light;
};

// Where the joints are; [0] is the left side. As it stands: someone at ease, the arms hanging.
struct Joints {
    V3 hip{0, 0.95, 0}, waist{0, 1.10, 0}, neck{0, 1.50, -0.01}, head{0, 1.665, 0.02};
    std::array<V3, 2> shoulder{{{0.20, 1.44, 0}, {-0.20, 1.44, 0}}};
    std::array<V3, 2> elbow{{{0.27, 1.15, -0.03}, {-0.27, 1.15, -0.03}}};
    std::array<V3, 2> hand{{{0.27, 0.90, 0.06}, {-0.27, 0.90, 0.06}}};
    std::array<V3, 2> knee{{{0.11, 0.51, 0.02}, {-0.11, 0.51, 0.02}}};
    std::array<V3, 2> ankle{{{0.13, 0.09, 0}, {-0.13, 0.09, 0}}};
    std::array<double, 2> toes{{15, -15}};  // degrees outward
    double looks = 0;                       // the head's turn, degrees to the left
};

struct Dress {
    bool beard = false;
    double coat = 0;      // how far down the skirts of a coat reach, 0 for none
    bool epaulettes = false;
    bool rolled_sleeves = false;
    bool boots = false;
};

void person(const Carver& c, const Joints& j, const Dress& d, const Metal& m);

}  // namespace carving
