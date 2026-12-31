#include "engine/tools/lab/car_model.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/base/rotation.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kMiddleFrom = 10, kFarFrom = 30;  // metres, to an eye that sees 70 degrees: from there on a simpler model is enough
const float kUsual = std::tan(35 * std::numbers::pi_v<float> / 180);
constexpr float kCabin = 0.12F;  // of the weight: glass and tin

}  // namespace

CarModel::CarModel(Painter& painter, const std::filesystem::path& folder) {
    const InputFile file(folder / "car.txt");
    const Bytes text = file.read(0, std::min<std::uint64_t>(file.size(), 4096));
    facts_ = read_car_facts({text.begin(), text.end()});
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        const std::string name = i == 0 ? "body" : std::format("wheel_{}", i - 1);
        const ShapeModel far = load_shape_model(folder / (name + "_far.shape"));
        std::optional<ShapeModel> middle;
        parts_[i].looks[kNear] = std::make_unique<ShownModel>(painter, load_shape_model(folder / (name + ".shape")));
        if (const auto path = folder / (name + "_middle.shape"); std::filesystem::exists(path)) {  // cars that were made ready before have none
            middle = load_shape_model(path);
            parts_[i].looks[kMiddle] = std::make_unique<ShownModel>(painter, *middle);
        }
        parts_[i].looks[kFromAfar] = std::make_unique<ShownModel>(painter, far);
        parts_[i].shadow = std::make_unique<ShownModel>(painter, middle ? *middle : far);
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
        for (Drawn& drawn : part.drawn) {
            drawn.places.clear(), drawn.who.clear(), drawn.paints.clear();
        }
    }
}

void CarModel::add(const Camera& camera, const Transform& stands, std::span<const Transform> hubs, std::uint64_t who, const std::optional<Surface>& paint) {
    const Vec3 way = stands.at - camera.eye;
    const float away = std::sqrt(dot(way, way)) * camera.half_width / kUsual;  // through a long lens it is as large as when it is near
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        const Look look = away > kFarFrom ? kFromAfar : away > kMiddleFrom && parts_[i].looks[kMiddle] ? kMiddle : kNear;
        Drawn& drawn = parts_[i].drawn[look];
        drawn.places.push_back(placement(i == 0 ? on_road(stands) : hubs[i - 1], camera.eye));
        drawn.who.push_back(who + i);
        drawn.paints.push_back(paint);
    }
}

void CarModel::show(std::vector<ShapeGroup>& out) {
    for (Part& part : parts_) {
        for (const Look look : {kNear, kMiddle, kFromAfar}) {
            const Drawn& drawn = part.drawn[look];
            if (!drawn.places.empty()) {
                part.looks[look]->show(drawn.places, out, drawn.who, {}, look == kFromAfar ? Throws::shadow : Throws::nothing);
                part.looks[look]->dress("paint", drawn.paints);  // so our own cars name it, see scripts/cars/studio.py
            }
        }
        // On the road nobody sees how fine the car is that throws the shadow. But on itself: where the one from afar stands out of the fine one by a few
        // millimetres, its paint would be dark in spots.
        part.shaded = part.drawn[kNear].places;
        part.shaded.insert(part.shaded.end(), part.drawn[kMiddle].places.begin(), part.drawn[kMiddle].places.end());
        if (!part.shaded.empty()) {
            part.shadow->show(part.shaded, out, {}, {}, Throws::only_shadow);
        }
    }
}

}  // namespace lab
