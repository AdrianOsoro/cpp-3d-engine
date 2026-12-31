#include "engine/tools/lab/car_looks.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "engine/base/rotation.hpp"
#include "engine/view/shape.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
// All in metres from the body's middle, which looks to -z. The axles are those of rigid::small_car().
constexpr float kBelow = 16;  // how square the lower half of a slice is, see squarer()
constexpr float kNose = -2.08F, kTail = 2.12F, kFrontAxle = -1.2F, kRearAxle = 1.3F, kHub = -0.25F, kWheel = 0.32F, kArch = 0.4F, kTyreWide = 0.2F;

float smooth(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}
// Of a circle, but squarer: 2 is round, 6 almost a box.
float squarer(float x, float power) { return std::copysign(std::pow(std::abs(x), 2 / power), x); }

struct Slice {  // across the car at one z
    float half = 0, low = 0, high = 0;
    float leans = 0;  // how much narrower it is above, as a part
    float square = 5;
};

Slice body_at(float z) {
    const float to_end = std::clamp(std::min(z - kNose, kTail - z) / 0.42F, 0.0F, 1.0F), round = std::pow(1 - std::pow(1 - to_end, 2.6F), 1 / 2.6F);
    const float hood = 0.12F + 0.15F * smooth(kNose, -0.75F, z) + 0.05F * smooth(0.6F, 1.5F, z) - 0.05F * smooth(1.7F, kTail, z);
    float low = -0.36F + 0.05F * smooth(1.5F, kTail, z);
    for (const float axle : {kFrontAxle, kRearAxle}) {  // cut out over the wheels
        const float along = std::abs(z - axle) / kArch;
        low = along < 1 ? std::max(low, kHub + kArch * std::pow(1 - std::pow(along, 2.4F), 1 / 2.4F)) : low;
    }
    const float middle = -0.08F, waist = 0.885F - 0.05F * smooth(-1.0F, kNose, z) - 0.04F * smooth(1.3F, kTail, z);
    return {.half = waist * (0.72F + 0.28F * round), .low = middle + (low - middle) * round, .high = middle + (hood - middle) * round, .leans = 0.1F, .square = 5.5F};
}

constexpr std::array<float, 3> kSeams{-0.68F, 0.16F, 0.84F};  // of the doors
constexpr float kScreen = -0.95F, kBack = 1.72F;  // where the cabin begins and ends
Slice cabin_at(float z) {
    const float front = smooth(kScreen, 0.05F, z), rear = smooth(kBack, 0.75F, z), roof = 0.83F - 0.05F * std::pow((z - 0.35F) / 0.9F, 2.0F);
    const float up = std::sin(std::min(front, rear) * kPi / 2);
    return {.half = 0.77F, .low = 0.1F, .high = 0.12F + (std::max(roof, 0.5F) - 0.12F) * up, .leans = 0.27F, .square = 7};
}

// The point of a slice at `angle`: 0 is right, a quarter turn is above. `out` metres farther out than the slice says.
Vec3 point_of(const Slice& s, float z, float angle, float out, float part = 1) {
    const float up = std::sin(angle), low = s.low - out, high = s.high + out;
    // Below it is almost a corner, or the edges of the wheels' cut-outs would melt away.
    const float height = 0.5F + 0.5F * squarer(up, up < 0 ? kBelow : s.square) * part;
    return {(s.half + out) * (1 - s.leans * height) * squarer(std::cos(angle), up < 0 ? kBelow : s.square) * part, std::lerp(low, high, height), z};
}

// A skin over the slices from the tail to the nose, close together at the ends; there they shrink to a point.
template <typename SliceAt>
Shape skin(SliceAt at, float nose, float tail, float out, int along) {
    return bent(96, along, [=](float round, float down) {
        const float z = std::lerp(tail, nose, 0.5F - 0.5F * std::cos(down * kPi)), closes = std::min({1.0F, down * static_cast<float>(along) / 2, (1 - down) * static_cast<float>(along) / 2});
        return point_of(at(z), z, round * 2 * kPi, out, closes);
    });
}
// A piece of it, from one angle to another: a pane.
template <typename SliceAt>
Shape pane(SliceAt at, float nose, float tail, float from, float to, float out) {
    return bent(20, 36, [=](float round, float down) {
        const float z = std::lerp(tail, nose, down);
        return point_of(at(z), z, std::lerp(from, to, round), out);
    });
}

void add(Shape& to, const Shape& what, const Local& at) {
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    for (ShapeCorner c : what.corners) {
        const Vec3 along = turned(at.turn, {c.along[0], c.along[1], c.along[2]});
        c.at = at.put(c.at), c.normal = turned(at.turn, c.normal), c.along = {along.x, along.y, along.z, c.along[3]};
        to.corners.push_back(c);
    }
    for (const std::uint32_t corner : what.triangles) {
        to.triangles.push_back(first + corner);
    }
}
void add_box(Shape& to, Vec3 at, Vec3 half, float round, Quat turn = {}) { add(to, rounded_box(half, round, 16), {at, turn}); }

// Turned on a lathe about x: round the ring of radius `middle`, `thick` to each side of it and `wide` along the axle.
Shape turned_ring(float middle, float thick, float half_wide, float square) {
    return bent(64, 28, [=](float round, float down) {
        const float a = round * 2 * kPi, b = down * 2 * kPi, radius = middle + thick * squarer(std::sin(b), square);
        return Vec3{half_wide * squarer(std::cos(b), square), radius * std::cos(a), -radius * std::sin(a)};
    });
}

Shape make_rim() {
    Shape rim = turned_ring(kWheel * 0.64F, 0.02F, kTyreWide * 0.46F, 4);
    for (int i = 0; i < 5; ++i) {
        const float angle = static_cast<float>(i) * 2 * kPi / 5;
        for (const float side : {-1.0F, 1.0F}) {  // the same on both sides, for the wheel does not know on which it is
            for (const float apart : {-0.09F, 0.09F}) {
                const Quat turn = turn_about({1, 0, 0}, angle + apart);
                add_box(rim, turned(turn, {side * 0.062F, kWheel * 0.35F, 0}), {0.014F, kWheel * 0.29F, 0.013F}, 0.009F, turn);
            }
        }
    }
    add_box(rim, {}, {0.08F, 0.045F, 0.045F}, 0.02F);
    return rim;
}

Shape make_dark() {  // what lies in the shade: the floor, the grille, the seams of the doors
    Shape dark;
    add_box(dark, {0, -0.2F, 0.05F}, {0.62F, 0.12F, 1.85F}, 0.05F);
    add_box(dark, {0, -0.17F, kNose + 0.075F}, {0.5F, 0.085F, 0.09F}, 0.04F);
    add_box(dark, {0, -0.24F, kTail - 0.085F}, {0.6F, 0.07F, 0.1F}, 0.04F);
    for (const float axle : {kFrontAxle, kRearAxle}) {  // so that no light comes through over the wheels
        add_box(dark, {0, 0, axle}, {0.6F, 0.1F, 0.42F}, 0.05F);
    }
    for (const float z : kSeams) {
        add(dark, skin(body_at, z - 0.004F, z + 0.004F, 0.0015F, 4), {});
    }
    for (const float side : {-1.0F, 1.0F}) {  // round the rear lamps
        add_box(dark, {side * 0.6F, 0.1F, kTail - 0.105F}, {0.205F, 0.07F, 0.07F}, 0.03F, turn_about({0, 1, 0}, side * 0.25F));
    }
    add_box(dark, {0, 0.06F, kTail - 0.012F}, {0.26F, 0.06F, 0.02F}, 0.012F);  // under the number plate
    for (const float side : {-1.0F, 1.0F}) {  // wipers
        add_box(dark, {side * 0.3F - 0.12F, 0.325F, -0.76F}, {0.24F, 0.008F, 0.009F}, 0.006F, turn_about({0, 1, 0}, 0.12F));
    }
    return dark;
}

Shape make_glass() {
    constexpr float kOut = 0.004F, kDegree = kPi / 180;
    Shape glass;
    for (const float side : {1.0F, -1.0F}) {  // two at each side, with a post between them
        for (const auto& [front, rear] : {std::pair{-0.72F, kSeams[1] - 0.04F}, {kSeams[1] + 0.04F, 1.42F}}) {
            const float low = -35 * kDegree, high = 33 * kDegree;
            add(glass, side > 0 ? pane(cabin_at, front, rear, low, high, kOut) : pane(cabin_at, front, rear, kPi - high, kPi - low, kOut), {});
        }
    }
    add(glass, pane(cabin_at, kScreen + 0.03F, -0.16F, 50 * kDegree, 130 * kDegree, kOut), {});
    add(glass, pane(cabin_at, 0.98F, kBack - 0.03F, 50 * kDegree, 130 * kDegree, kOut), {});
    return glass;
}

Surface surface(Colour colour, float rough, float metal = 0) {
    const auto linear = [](std::uint8_t c) { return std::pow(static_cast<float>(c) / 255, 2.2F); };
    return {.red = linear(colour.red), .green = linear(colour.green), .blue = linear(colour.blue), .rough = rough, .metal = metal};
}

}  // namespace

CarLooks::CarLooks(Painter& painter) : painter_(painter) {
    std::array<Shape, kParts> made;
    made[kPaint] = skin(body_at, kNose, kTail, 0, 150);
    add(made[kPaint], skin(cabin_at, kScreen, kBack, 0, 90), {});
    made[kGlass] = make_glass();
    made[kDark] = make_dark();
    made[kTyre] = turned_ring(kWheel * 0.82F, kWheel * 0.18F, kTyreWide / 2, 3.2F);
    made[kRim] = make_rim();
    for (const float side : {-1.0F, 1.0F}) {
        add_box(made[kPaint], {side * 0.93F, 0.36F, -0.62F}, {0.085F, 0.06F, 0.045F}, 0.035F);  // mirrors
        add_box(made[kChrome], {side * 0.865F, 0.13F, 0.04F}, {0.012F, 0.012F, 0.085F}, 0.008F), add_box(made[kChrome], {side * 0.862F, 0.135F, 0.72F}, {0.012F, 0.012F, 0.08F}, 0.008F);  // handles
        add_box(made[kFrontLamps], {side * 0.58F, 0.035F, kNose + 0.13F}, {0.15F, 0.042F, 0.08F}, 0.03F, turn_about({0, 1, 0}, -side * 0.32F));
        add_box(made[kRearLamps], {side * 0.6F, 0.1F, kTail - 0.09F}, {0.18F, 0.045F, 0.065F}, 0.025F, turn_about({0, 1, 0}, side * 0.25F));
    }
    add_box(made[kChrome], {0, -0.05F, kNose + 0.02F}, {0.3F, 0.012F, 0.02F}, 0.008F);
    add_box(made[kChrome], {0.45F, -0.3F, kTail - 0.02F}, {0.035F, 0.025F, 0.07F}, 0.02F);  // the exhaust
    for (std::size_t i = 0; i < kParts; ++i) {
        parts_[i].shape = painter_.keep_shape(made[i]);
    }
}

CarLooks::~CarLooks() {
    painter_.place_shapes({});
    for (const Kept& part : parts_) {
        painter_.forget_shape(part.shape);
    }
}

void CarLooks::begin() {
    for (Kept& part : parts_) {
        part.things.clear(), part.who.clear();
    }
}

void CarLooks::draw(const Camera& camera, const Transform& body, std::span<const Transform> wheels, Colour paint, bool brakes, std::uint64_t who) {
    Surface front = surface({240, 240, 235}, 0.1F), rear = surface({120, 6, 6}, 0.12F);
    front.shines = {0.5F, 0.5F, 0.46F};
    rear.shines = brakes ? std::array{2.4F, 0.06F, 0.04F} : std::array{0.3F, 0.006F, 0.004F};
    const std::array<Surface, kParts> looks{surface(paint, 0.22F), surface({22, 26, 30}, 0.04F), surface({22, 22, 24}, 0.7F), surface({200, 200, 205}, 0.15F, 1), front, rear, surface({26, 26, 28}, 0.85F), surface({178, 180, 186}, 0.28F, 1)};
    for (std::size_t i = 0; i < kParts; ++i) {
        if (i != kTyre && i != kRim) {
            parts_[i].things.push_back({placement(body, camera.eye), looks[i]}), parts_[i].who.push_back(who + i);
        }
    }
    for (const Transform& wheel : wheels) {
        for (const Part part : {kTyre, kRim}) {
            parts_[part].things.push_back({placement(wheel, camera.eye), looks[part]});
            parts_[part].who.push_back(who + kParts + static_cast<std::uint64_t>(&wheel - wheels.data()));
        }
    }
}

std::vector<ShapeGroup> CarLooks::groups() const {
    std::vector<ShapeGroup> all;
    all.reserve(parts_.size());
    for (const Kept& part : parts_) {
        all.push_back({.shape = part.shape, .things = part.things, .who = part.who});
    }
    return all;
}

}  // namespace lab
