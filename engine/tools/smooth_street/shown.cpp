#include "engine/tools/smooth_street/shown.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "engine/view/daylight.hpp"

namespace street {

using engine::Place;

Vec3 sun_at(double hour) {
    constexpr double kLatitude = 37.8 * std::numbers::pi / 180;
    const double turned = (hour - 12) * std::numbers::pi / 12;
    return {static_cast<float>(-std::sin(turned)), static_cast<float>(std::cos(kLatitude) * std::cos(turned)), static_cast<float>(-std::sin(kLatitude) * std::cos(turned))};
}

StreetShow::StreetShow(engine::Renderer& renderer, const Town& town, const Scans& scans, const std::filesystem::path& people, const std::filesystem::path& cars)
    : renderer_(renderer), lamps_(town.lamps), river_(town.river), looks_(renderer, {}, scans, town.ground), cars_(renderer, cars, town.parked) {
    if (std::filesystem::exists(people)) {
        folk_.emplace(renderer, people, town.people);
        counts_.people = folk_->count(), counts_.triangles_shown += folk_->triangles();
    }
    counts_.triangles_shown += cars_.triangles();
    for (const Built& built : town.built) {
        keep(built.solid, built.casts, built.tile, nullptr);
    }
    for (const Stamp& stamp : town.stamps) {
        if (!stamp.stands.empty()) {
            stands_.push_back(std::make_unique<std::vector<Stand>>(stamp.stands));
            keep(stamp.solid, stamp.casts, -1, stands_.back().get());
        }
    }
    counts_.lamps = lamps_.size();
    // Brown with clay, and one sees no more than an arm's length into it.
    const std::array yarra{engine::Water{.red = 0.050F, .green = 0.040F, .blue = 0.024F, .sees = 1.0F, .rough = 0.07F}};
    renderer_.use_waters(yarra);
    constexpr double kAfternoon = 15;
    set(kAfternoon, false);
}
StreetShow::~StreetShow() {
    for (const Kept& kept : kept_) {
        renderer_.forget(kept.mesh);
    }
}

void StreetShow::keep(const Solid& solid, bool casts, int tile, const std::vector<Stand>* stands) {
    const std::size_t times = stands == nullptr ? 1 : stands->size();
    for (std::size_t i = 0; i < kStuffs; ++i) {
        const engine::Shape& shape = solid.shapes[i];
        if (shape.triangles.empty()) {
            continue;
        }
        kept_.push_back({.mesh = renderer_.keep(shape), .stuff = static_cast<Stuff>(i), .first_id = next_id_, .casts = casts, .tile = tile, .stands = stands});
        next_id_ += times;
        ++counts_.meshes;
        counts_.instances += times, counts_.triangles_kept += shape.triangles.size() / 3, counts_.triangles_shown += shape.triangles.size() / 3 * times;
    }
}

void StreetShow::set(double hour, bool wet) {
    const Vec3 sun = sun_at(hour);
    engine::Daylight day = engine::daylight_at(sun);
    day.haze_metres = kHaze;
    soften(day);
    day_ = std::make_shared<const engine::Daylight>(std::move(day));
    // Lamps come on as the sun goes down, and not all at once.
    constexpr float kOn = 0.10F, kFull = -0.02F;
    const float evening = std::clamp((kOn - sun.y) / (kOn - kFull), 0.0F, 1.0F);
    looks_.set({.wet = wet, .evening = evening});
    lit_ = evening > 0;
}

void StreetShow::fill(engine::Snapshot& into, double seconds) {
    into.day = day_;
    for (const Kept& kept : kept_) {
        engine::Instance one{.at = {}, .mesh = kept.mesh, .material = looks_.material(kept.stuff, kept.tile), .no_shadow = !kept.casts, .stays = 1};
        if (kept.stands == nullptr) {
            one.surrounds = true;
            one.id = engine::InstanceId{kept.first_id};
            into.add(one);
            continue;
        }
        for (std::size_t i = 0; i < kept.stands->size(); ++i) {
            const Stand& stand = (*kept.stands)[i];
            one.at = Place{} + stand.at;
            one.turn = engine::turn_about({0, 1, 0}, stand.turn);
            one.size = {stand.size, stand.size, stand.size};
            one.id = engine::InstanceId{kept.first_id + i};
            into.add(one);
        }
    }
    constexpr std::uint64_t kCars = 1ULL << 30, kPeople = 1ULL << 31;  // their numbers begin far above the others
    cars_.fill(into, kCars);
    if (folk_) {
        folk_->fill(into, seconds, kPeople);
    }
    for (const engine::WaterSurface& water : river_) {
        into.add(water);
    }
    if (lit_) {
        for (const engine::Lamp& lamp : lamps_) {
            into.add(lamp);
        }
    }
}

}  // namespace street
