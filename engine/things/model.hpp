// Models made of boxes: a walking person, a tram with wheels and doors. A model is a small text file:
//
//   # Lengths are metres. The model stands on y = 0, looks north (-z), and east (+x) is its right hand.
//   model person
//   drives metres                                    # numbers that the game gives each thing, at most four (see Drives)
//   colour skin #c89070 #7a4a2a #f0c8a8              # several: each thing has one of them, by its variant
//   colour lamp #ffffd0 glows
//   colour window #203040 clear 0.4                  # 0 cannot be seen, 1 is solid
//   part body
//     box skin  -0.2 0.8 -0.1  0.2 1.4 0.1           # colour, lowest corner, highest corner
//     box skin  -0.1 1.4 -0.1  0.1 1.7 0.1  front lamp top hair    # some sides in other colours
//   part leg on body                                 # moves along with the body
//     pivot 0.1 0.8 0                                # what it turns about
//     swing x 30 by metres every 1.4                 # to and fro, 30 degrees each way, once in 1.4
//
// The ways to move, each about or along the axis x, y or z, one after another:
//   swing AXIS DEGREES by DRIVE [every N]            # DEGREES * sin(whole turn * DRIVE / N)
//   turn AXIS DEGREES by DRIVE [every N]             # DEGREES * DRIVE / N, as a wheel or a hinged door does
//   slide AXIS METRES by DRIVE [every N]             # METRES * DRIVE / N, as a sliding door does
//   lean AXIS DEGREES                                # always, for slanting boxes
// Turning follows the right hand: about x, what is in front goes up. So the wheel of a car going ahead turns about x by less
// than 0. N is 1 if it is not given. A colour is as on a screen, two digits each for red, green and blue.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/things/motion.hpp"
#include "engine/voxel/looks.hpp"

namespace engine {

// Turns and shifts: x' = row[0] * x + row[1] * y + row[2] * z + row[3], then y' and z' with the next rows. So a graphics
// card wants it too. Shifts count from the eye.
struct Placement {
    std::array<float, 12> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Vec3 turned(Vec3 v) const { return {m[0] * v.x + m[1] * v.y + m[2] * v.z, m[4] * v.x + m[5] * v.y + m[6] * v.z, m[8] * v.x + m[9] * v.y + m[10] * v.z}; }
    Vec3 put(Vec3 v) const { return turned(v) + Vec3{m[3], m[7], m[11]}; }
    friend bool operator==(const Placement&, const Placement&) = default;
};
static_assert(sizeof(Placement) == 48);
Placement operator*(const Placement& outer, const Placement& inner);  // first the inner one

struct ModelBox {
    Vec3 low, high;
    std::uint16_t part = 0;
    std::array<std::uint16_t, 6> colour{};  // by Side
};

struct ModelMotion {
    enum class How : std::uint8_t { swing, turn, slide, lean };
    How how = How::lean;
    std::uint8_t axis = 0, drive = 0;
    float amount = 0;  // radians or metres
    float every = 1;
};

struct ModelPart {
    std::string name;
    int on = -1;  // an earlier part, or none
    Vec3 pivot;
    std::vector<ModelMotion> motions;
};

struct BoxModel {
    std::string name;
    std::vector<std::string> drives;
    std::vector<ModelPart> parts;
    std::vector<ModelBox> boxes;
    // Row after row, one for each variant: palette[variant * colours + colour].
    std::vector<Material> palette;
    std::size_t colours = 0, variants = 1;
    float reach = 0;  // nothing of it is ever farther from the thing's place, as long as slides are driven from -1 to 1
};

// Both throw std::runtime_error with file, line and what is wrong: "tram.model:12: there is no colour `gren`".
BoxModel read_model(std::string_view text, const std::string& file);
BoxModel load_model(const std::filesystem::path& path);

// Where all parts are, one for each of model.parts, counted from the eye.
void place_parts(const BoxModel& model, const Pose& pose, const Drives& drives, Place eye, std::span<Placement> parts);

// Data of a thing that is to be seen. `model` is the number that MovingModels::add gave (view/moving.hpp).
struct Shown {
    std::uint16_t model = 0;
    std::uint16_t variant = 0;  // any number; it is taken modulo the model's variants
};

}  // namespace engine
