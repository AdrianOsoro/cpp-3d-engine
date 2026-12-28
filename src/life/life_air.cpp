// The part of Life that tells the atmosphere what there is to hear and see.
#include <algorithm>
#include <cmath>

#include "life/life.hpp"
#include "life/places.hpp"

void Life::run_atmosphere(const Answers& answers) {
    Scene scene;
    scene.is_built = [this](double x, double z) { return is_built(x, z); };
    for (const Watcher& w : watchers_) {
        scene.viewers.push_back(w.viewer);
    }
    for (const Vehicle& v : traffic_.vehicles()) {
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v.kind)];
        const Body b = traffic_.bodies(v).vehicle;
        const Way way = network_.lanes()[static_cast<std::size_t>(v.lanes.back())].way;
        const Engine engine = engine_of(kind.name, kind.whole_length());
        const bool farm = engine == Engine::tractor;
        // Whoever has no model of its own is a horse, two ids further on; see order_vehicle.
        const ThingId id = kind.looks.empty() ? v.id + 2 : v.id;
        scene.movers.push_back({id, b.middle, b.along_x, b.along_z, v.speed, engine, way == Way::dirt || farm, sirens_.contains(v.id)});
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
        scene.movers.push_back({s.id, b.middle, b.along_x, b.along_z, s.speed, engine_of(kind.name, kind.length)});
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
    for (const Walker& w : walkers_) {
        scene.people.push_back(w.pose.at);
    }
    for (const Roamer& r : roamers_) {
        if (r.people) {
            scene.people.push_back(r.at);
        }
    }
    orders_.senses = atmosphere_.step(scene, answers.senses, kStepSeconds);
}
