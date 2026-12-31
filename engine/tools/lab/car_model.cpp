#include "engine/tools/lab/car_model.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/base/rotation.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kFar = 30;     // metres: from there on the lighter copy is enough
constexpr float kCabin = 0.12F;  // of the weight: glass and tin

}  // namespace

CarFacts read_car_facts(const std::string& text) {
    CarFacts out;
    std::istringstream in(text);
    std::string word;
    std::size_t wheels = 0;
    bool boxed = false;
    while (in >> word) {
        if (word == "box") {
            in >> out.low.x >> out.low.y >> out.low.z >> out.high.x >> out.high.y >> out.high.z;
            boxed = true;
        } else if (word == "wheel" && wheels < 4) {
            rigid::WheelPlan& wheel = out.wheels[wheels++];
            in >> wheel.at.x >> wheel.at.y >> wheel.at.z >> wheel.radius >> wheel.wide;
        } else if (word == "mass") {
            in >> out.mass;
        } else {
            throw std::runtime_error("a car says '" + word + "', which nobody understands");
        }
        if (!in) {
            throw std::runtime_error("a car says '" + word + "' and then no number");
        }
    }
    const Vec3 size = out.high - out.low;
    if (!boxed || wheels != 4 || !(out.mass > 100) || !(std::min({size.x, size.y, size.z}) > 0.3F) || !(std::max({size.x, size.y, size.z}) < 40) || std::ranges::any_of(out.wheels, [](const rigid::WheelPlan& w) { return !(w.radius > 0.1F && w.radius < 2 && w.wide > 0.05F); })) {
        throw std::runtime_error("a car needs a box, four wheels and a mass that can be");
    }
    return out;
}

CarModel::CarModel(Painter& painter, const std::filesystem::path& folder) {
    const InputFile file(folder / "car.txt");
    const Bytes text = file.read(0, std::min<std::uint64_t>(file.size(), 4096));
    facts_ = read_car_facts({text.begin(), text.end()});
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        const std::string name = i == 0 ? "body" : std::format("wheel_{}", i - 1);
        parts_[i].looks = {std::make_unique<ShownModel>(painter, load_shape_model(folder / (name + ".shape"))), std::make_unique<ShownModel>(painter, load_shape_model(folder / (name + "_far.shape")))};
    }
}

// The mirrors stand out of the box, so the wheels say how wide the body is.
std::array<rigid::Setup, 2> CarModel::solids() const {
    const Vec3 low = facts_.low, high = facts_.high;
    const float half = std::abs(facts_.wheels[0].at.x) + facts_.wheels[0].wide / 2, belt = std::lerp(low.y, high.y, 0.52F), length = high.z - low.z, round = 0.06F;
    std::array<rigid::Setup, 2> out;
    out[0].solid.half = {half, (belt - low.y) / 2, length / 2 - round};
    out[0].where.at = {0, (belt + low.y) / 2, (low.z + high.z) / 2};
    out[1].solid.half = {half * 0.8F, (high.y - belt) / 2, length * 0.25F};
    out[1].where.at = {0, (belt + high.y) / 2, low.z + length * 0.55F};
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 h = out[i].solid.half;
        out[i].density = facts_.mass * (i == 0 ? 1 - kCabin : kCabin) / (8 * h.x * h.y * h.z);
        out[i].friction = 0.35F;
    }
    return out;
}

Vec3 CarModel::weight_at() const {
    const auto both = solids();
    return (both[0].where.at - Place{}) * (1 - kCabin) + (both[1].where.at - Place{}) * kCabin;
}

rigid::Car CarModel::put(rigid::World& world, const Transform& at) const {
    auto both = solids();
    for (rigid::Setup& one : both) {
        one.where = {at.at + turned(at.turn, one.where.at - Place{}), at.turn};
    }
    const Vec3 middle = weight_at();
    const float heavier = facts_.mass / 1200;  // than rigid::small_car(), which all other numbers are of
    rigid::CarPlan plan = rigid::small_car();
    for (std::size_t i = 0; i < 4; ++i) {
        rigid::WheelPlan& wheel = plan.wheels[i];
        const rigid::WheelPlan& own = facts_.wheels[i];
        const bool front = i < 2;
        const float larger = own.radius / 0.32F;
        wheel = {.at = own.at - middle, .radius = own.radius, .wide = own.wide, .grip = front ? 1.55F : 1.8F, .brakes = (front ? 1900.0F : 1100.0F) * heavier * larger, .steers = front, .driven = !front, .parks = !front};
    }
    plan.motor.turning *= heavier * facts_.wheels[2].radius / 0.32F;
    plan.drag *= heavier;
    const rigid::BodyId body = world.add_whole(both);
    plan.lies = back(world.where(body).turn) * at.turn;
    return {world, body, plan};
}

Transform CarModel::on_road(const Transform& stands) const { return {stands.at + turned(stands.turn, weight_at() * -1), stands.turn}; }

void CarModel::begin() {
    for (Part& part : parts_) {
        for (std::size_t far = 0; far < 2; ++far) {
            part.places[far].clear(), part.who[far].clear();
        }
    }
}

void CarModel::add(const Camera& camera, const Transform& stands, std::span<const Transform> hubs, std::uint64_t who) {
    const Vec3 way = stands.at - camera.eye;
    const std::size_t far = dot(way, way) > kFar * kFar ? 1 : 0;
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        parts_[i].places[far].push_back(placement(i == 0 ? on_road(stands) : hubs[i - 1], camera.eye));
        parts_[i].who[far].push_back(who + i);
    }
}

void CarModel::show(std::vector<ShapeGroup>& out) {
    for (Part& part : parts_) {
        for (std::size_t far = 0; far < 2; ++far) {
            if (!part.places[far].empty()) {
                part.looks[far]->show(part.places[far], out, part.who[far]);
            }
        }
    }
}

}  // namespace lab
