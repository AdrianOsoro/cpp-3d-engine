#include "engine/tools/smooth_street/shown.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/render/levels_of_detail.hpp"
#include "engine/tools/smooth_street/palette.hpp"
#include "engine/view/daylight.hpp"

namespace street {

using engine::Place;

Vec3 sun_at(double hour) {
    constexpr double kLatitude = 37.8 * std::numbers::pi / 180;
    const double turned = (hour - 12) * std::numbers::pi / 12;
    return {static_cast<float>(-std::sin(turned)), static_cast<float>(std::cos(kLatitude) * std::cos(turned)), static_cast<float>(-std::sin(kLatitude) * std::cos(turned))};
}

namespace {

// Simpler shapes for far away, of what has enough triangles that it pays.
std::map<Stuff, engine::ShapeLevels> found_levels(const Solid& solid, engine::Jobs& jobs) {
    constexpr std::size_t kLeast = 120;
    std::map<Stuff, engine::ShapeLevels> out;
    if (solid.triangles() < kLeast) {
        return out;
    }
    std::vector<engine::PartOfThing> parts;
    std::vector<Stuff> stuffs;
    for (std::size_t i = 0; i < kStuffs; ++i) {
        if (!solid.shapes[i].triangles.empty()) {
            const auto stuff = static_cast<Stuff>(i);
            stuffs.push_back(stuff), parts.push_back({.shape = &solid.shapes[i], .shine = look_of(stuff).rough < 0.3F ? 1.0F : 0.0F, .keeps_order = look_of(stuff).clear > 0});
        }
    }
    std::vector<engine::ShapeLevels> found = engine::levels_of(parts, &jobs);
    for (std::size_t i = 0; i < found.size(); ++i) {
        if (!found[i].empty()) {
            out.emplace(stuffs[i], std::move(found[i]));
        }
    }
    return out;
}

}  // namespace

StreetShow::StreetShow(engine::Renderer& renderer, const Town& town, const Scans& scans, const std::filesystem::path& people, const std::filesystem::path& cars)
    : renderer_(renderer), lamps_(town.lamps), river_(town.river), looks_(renderer, {}, scans, town.ground), cars_(renderer, cars, town.parked) {
    if (std::filesystem::exists(people)) {
        folk_.emplace(renderer, people, town.people);
        counts_.people = folk_->count(), counts_.triangles_shown += folk_->triangles();
    }
    counts_.triangles_shown += cars_.triangles();
    keep_joined(town);
    engine::Jobs jobs;
    for (const Stamp& stamp : town.stamps) {
        if (!stamp.stands.empty()) {
            stands_.push_back(std::make_unique<std::vector<Stand>>(stamp.stands));
            // One call draws those that come one after another as long as all of them are seen. So they go round the crossing like the hands of a clock, for from near it one sees a part of the round.
            std::ranges::stable_sort(*stands_.back(), {}, [](const Stand& one) { return std::atan2(one.at.x, -one.at.z); });
            const Solid solid = stamp.levels.empty() ? with_palette(stamp.solid) : stamp.solid;
            keep(solid, stamp.casts, -1, stands_.back().get(), stamp.levels.empty() ? found_levels(solid, jobs) : stamp.levels);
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

// What is small and stands beside others is joined with them, for each piece costs a call for each of its stuffs. But not across the whole city: what nobody sees should be left out.
void StreetShow::keep_joined(const Town& town) {
    constexpr float kNearTile = 90, kFarTile = 500;  // metres
    std::map<std::tuple<bool, bool, int, int>, Solid> joined;
    for (const Built& built : town.built) {
        const bool far = built.name.starts_with("far "), ground = built.tile >= 0 && !is_painted(built.tile);
        if (!far && !ground && !built.name.starts_with("house")) {
            keep(with_palette(built.solid), built.casts, built.tile, nullptr);
            continue;
        }
        const auto some = std::ranges::find_if(built.solid.shapes, [](const engine::Shape& shape) { return !shape.corners.empty(); });
        if (some == built.solid.shapes.end()) {
            continue;
        }
        const Vec3 at = some->corners.front().at;
        const float wide = far ? kFarTile : kNearTile;
        joined[{far, built.casts, static_cast<int>(std::floor(at.x / wide)), static_cast<int>(std::floor(at.z / wide))}].add(built.solid);
    }
    for (const auto& [place, solid] : joined) {
        keep(with_palette(solid), std::get<1>(place), -1, nullptr);
    }
}

void StreetShow::keep(const Solid& solid, bool casts, int tile, const std::vector<Stand>* stands, const std::map<Stuff, engine::ShapeLevels>& levels) {
    const std::size_t times = stands == nullptr ? 1 : stands->size();
    for (std::size_t i = 0; i < kStuffs; ++i) {
        const engine::Shape& shape = solid.shapes[i];
        if (shape.triangles.empty()) {
            continue;
        }
        kept_.push_back({.mesh = levels.contains(static_cast<Stuff>(i)) ? renderer_.keep(shape, levels.at(static_cast<Stuff>(i))) : renderer_.keep(shape), .stuff = static_cast<Stuff>(i), .first_id = next_id_, .casts = casts, .tile = tile, .stands = stands});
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

void StreetShow::fill(engine::Snapshot& into, engine::Place eye, double seconds, Only only) {
    const auto wants = [&](Only what) { return only == Only::all || only == what; };
    into.day = day_;
    for (const Kept& kept : kept_) {
        if (!wants(kept.stands == nullptr ? Only::built : Only::stamps)) {
            continue;
        }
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
    if (wants(Only::cars)) {
        cars_.fill(into, eye, kCars);
    }
    if (folk_ && wants(Only::people)) {
        folk_->fill(into, seconds, kPeople, eye);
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
