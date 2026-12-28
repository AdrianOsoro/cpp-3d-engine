// The part of Life that tells the atmosphere what there is to hear and see.
#include <algorithm>
#include <cmath>

#include "life/life.hpp"
#include "life/places.hpp"

void Scene::sound(std::string_view name, const Spot& at, double volume, double pitch, ThingId from) {
    life_.noises_.push_back({std::string(name), at, volume, pitch, from});
}

double Life::hour() const { return atmosphere_.knows_the_time() ? atmosphere_.hour() : answered_hour_; }

bool Life::is_raining() const {
    if (!atmosphere_.knows_the_time() || viewers_.empty()) {
        return answered_rain_;
    }
    const sense::Weather weather = atmosphere_.weather_at(viewers_.front().at.x, viewers_.front().at.z);
    return weather.wet() && !weather.snow;
}

void Life::run_atmosphere(const Answers& answers) {
    sense::Scene scene;
    scene.noises = std::move(noises_);
    noises_.clear();
    scene.is_built = [this](double x, double z) { return is_built(x, z); };
    for (const Watcher& w : watchers_) {
        scene.viewers.push_back(w.viewer);
    }
    for (const Vehicle& v : traffic_.vehicles()) {
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v.kind)];
        const Body b = traffic_.bodies(v).vehicle;
        const Way way = network_.lanes()[static_cast<std::size_t>(v.lanes.back())].way;
        const sense::Engine engine = sense::engine_of(kind.name, kind.whole_length());
        const bool farm = engine == sense::Engine::tractor;
        // Whoever has no model of its own is a horse, two ids further on; see order_vehicle.
        const ThingId id = kind.looks.empty() ? v.id + 2 : v.id;
        scene.movers.push_back({id, b.middle, b.along_x, b.along_z, v.speed, engine, way == Way::dirt || farm, v.urgent});
        if (!kind.looks.empty()) {
            scene.lamps_at_dusk.push_back(v.id);
        }
        if (!kind.trailer_looks.empty()) {
            scene.lamps_at_dusk.push_back(v.id + 1);
        }
    }
    for (const Ship& s : shipping_.ships()) {
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(s.kind)];
        const Body b = shipping_.body(s);
        scene.movers.push_back({s.id, b.middle, b.along_x, b.along_z, s.speed, sense::engine_of(kind.name, kind.length)});
        scene.lamps_at_dusk.push_back(s.id);
    }
    for (const auto& [junction, shown] : signals_) {
        const Junction& j = network_.junctions()[static_cast<std::size_t>(junction)];
        const int phase = j.phase(time_);
        constexpr double kStillTime = 4;  // seconds needed to get across
        const bool green = lamp_for(phase, true) == Lamp::green || lamp_for(phase, false) == Lamp::green;
        scene.crossings.push_back({j.at, green && j.left_in_phase(time_) > kStillTime});
        if (shown.second != 0) {
            scene.always_lit.push_back(shown.second);
        }
    }
    for (const Passerby& w : walkers_) {
        scene.people.push_back(w.pose.at);
    }
    for (const Idler& i : idlers_) {
        scene.people.push_back(i.at);
    }
    for (const Roamer& r : roamers_) {
        if (r.people) {
            scene.people.push_back(r.at);
        }
    }
    orders_.senses = atmosphere_.step(scene, answers.senses, kStepSeconds);
}
