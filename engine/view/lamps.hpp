// Lamps that light what is round them, and which of them reach which part of the view. A thousand of them could not each be asked at every
// pixel; so the view is cut into boxes, and each has a list of the lamps that reach into it (Olsson, Billeter and Assarsson, "Clustered
// Deferred and Forward Shading", 2012). shaders/lamps.glsl finds the box of a pixel in the same way.
//
// Their light goes through walls, but for the few that ask for shadows (Lamp::shadows).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/material.hpp"

namespace engine {

struct Lamp {
    Place at;
    Vec3 light;       // on a white, dull face that looks straight at it from one metre away, in the measure of Daylight::sun_light
    float reach = 8;  // metres: it fades towards there and ends. The shorter, the less it costs
    // Its light stops at what stands in the way. The card draws all that is near from the lamp's place, in six directions, whenever something
    // there changes; so it is for the few lamps that matter. The nearest kShadowedLamps to the eye get it, if the sun has shadows as well.
    bool shadows = false;
    float body = 0.1F;  // metres to each side: what lies nearer is the lamp itself, and throws no shadow
};

constexpr std::size_t kShadowedLamps = 8;

// How much of its light is left after so many metres. As the square of the way, as in nature, but gently down to nothing at `reach`.
float lamp_left(float metres, float reach);
// What this lamp makes a point send to the eye. `at`: the lamp, counted from the eye, as `from_eye` is.
Vec3 lit_by(const Lamp& lamp, Vec3 at, const Material& material, Vec3 normal, Vec3 from_eye);

class LampGrid {
public:
    static constexpr int kAcross = 16, kHigh = 9, kDeep = 24, kBoxes = kAcross * kHigh * kDeep;
    // The first layer goes from the eye to kFirst metres; each after it is deeper than the last by the same factor; the last has no end.
    static constexpr float kFirst = 1, kLast = 400;

    struct List {
        std::uint32_t from = 0, count = 0;  // in lists()
    };
    void fill(const Camera& camera, std::span<const Lamp> lamps);
    const std::array<List, kBoxes>& boxes() const { return boxes_; }
    std::span<const std::uint32_t> lists() const { return lists_; }  // numbers of lamps, as they were given
    // Of a point in view, counted from the eye.
    static int box_of(const Camera& camera, Vec3 from_eye);

private:
    std::array<List, kBoxes> boxes_{};
    std::vector<std::uint32_t> lists_;
};

}  // namespace engine
